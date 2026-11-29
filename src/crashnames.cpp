#include "crashnames.h"

#include <QRegularExpression>
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <memory>

#include "crashhandler.h"

using namespace Qt::StringLiterals;

namespace {

// The longest name a report takes (ReportScrub::codeName).
constexpr qsizetype longest = 200;

// `name` without the parameter list it ends in, and what follows that (const,
// [clone .cold]).
[[nodiscard]] QString withoutParameters(const QString &name) {
    const qsizetype last = name.lastIndexOf(u')');
    int open = 0;
    for (qsizetype at = last; at >= 0; --at) {
        if (name.at(at) == u')')
            ++open;
        else if (name.at(at) == u'(' && --open == 0)
            // What ends in "operator()" has no list after it to take off.
            return name.first(at).endsWith("operator"_L1) ? name : name.first(at);
    }
    return name;
}

// `name` with nothing between the outermost angle brackets, for a name too long
// to be said with them. An operator's own brackets come with no partner, and
// leave the name as it was.
[[nodiscard]] QString withoutArguments(const QString &name) {
    QString result;
    int depth = 0;
    for (const QChar letter : name) {
        if (letter == u'>')
            --depth;
        if (depth == 0)
            result.append(letter);
        if (letter == u'<')
            ++depth;
    }
    return depth == 0 ? result : name;
}

// The exported function whose code holds `address`, in the program mapped at
// `program`; empty for any other address.
[[nodiscard]] QString functionAt(quint64 address, quint64 program) {
    Dl_info info{};
    void *entry = nullptr;
    const auto *where = std::bit_cast<const void *>(static_cast<std::uintptr_t>(address));
    if (::dladdr1(where, &info, &entry, RTLD_DL_SYMENT) == 0 || !info.dli_sname || !entry
        || std::bit_cast<std::uintptr_t>(info.dli_fbase) != program)
        return {};
    // dladdr answers with the nearest symbol below: only one that reaches this
    // far is this function.
    const auto *symbol = static_cast<const ElfW(Sym) *>(entry);
    if (address - std::bit_cast<std::uintptr_t>(info.dli_saddr) >= symbol->st_size)
        return {};
    return CrashNames::readable(info.dli_sname);
}

} // namespace

QString CrashNames::readable(const QByteArray &symbol) {
    int status = -1;
    const std::unique_ptr<char, decltype(&std::free)> demangled(abi::__cxa_demangle(symbol.constData(), nullptr, nullptr, &status),
                                                                &std::free);
    // A name that isn't mangled is C's, or main's.
    if (status != 0 || !symbol.startsWith("_Z"))
        return symbol.startsWith("_Z") ? QString() : QString::fromLatin1(symbol);
    static const QRegularExpression lambda(u"\\{lambda\\([^{}]*\\)#[0-9]+\\}"_s);
    const QString name = withoutParameters(QString::fromLatin1(demangled.get()).replace(lambda, u"{lambda}"_s));
    return name.size() > longest ? withoutArguments(name) : name;
}

void CrashNames::add(Reports::Event &event) {
    const auto own = std::ranges::find(event.images, u"omabook"_s, &Reports::Image::name);
    if (own == event.images.end() || own->buildId.isEmpty())
        return;
    const CrashHandler::Part running = CrashHandler::partHolding(std::bit_cast<std::uintptr_t>(&CrashNames::add));
    if (running.start == 0 || QString::fromLatin1(running.buildId) != own->buildId)
        return;
    for (Reports::Frame &frame : event.frames) {
        if (frame.address < own->start || frame.address >= own->end)
            continue;
        // Every address but where it struck is the one a call returns to, which
        // may be past the end of a function whose last instruction is that call.
        const quint64 back = &frame == &event.frames.first() ? 0 : 1;
        frame.function = functionAt(running.start + (frame.address - own->start - back), running.start);
    }
}
