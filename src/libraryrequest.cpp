#include "libraryrequest.h"

#include <QDir>
#include <algorithm>
#include <array>

#include "library.h"
#include "librarypresence.h"

using namespace Qt::StringLiterals;

namespace {

// The folder --library names, as the parsers take it: written either way, the
// last one winning, and nothing of what follows "--".
[[nodiscard]] QString named(const QStringList &options) {
    QString folder;
    for (qsizetype at = 1; at < options.size(); ++at) {
        if (options.at(at) == "--library"_L1)
            folder = options.value(++at);
        else if (options.at(at).startsWith("--library="_L1))
            folder = options.at(at).mid(10);
    }
    return folder;
}

[[nodiscard]] std::expected<void, Failure> make(const QString &folder) {
    Library library(folder);
    if (QString why; !library.createIfMissing().open(&why))
        return std::unexpected(Failure::said(why));
    return {};
}

} // namespace

std::expected<QStringList, Failure> LibraryRequest::admit(QStringList arguments) {
    const qsizetype end = arguments.indexOf(u"--"_s);
    const QStringList options = end < 0 ? arguments : arguments.first(end);
    const QString folder = named(options);
    // None named; an empty one is refused where it would be opened (#234).
    if (folder.isEmpty())
        return arguments;
    if (!options.contains(u"--create"_s)) {
        LibraryPresence::named(folder);
        return arguments;
    }
    static constexpr std::array help{"--help"_L1, "--help-all"_L1, "-h"_L1};
    const bool helping = std::ranges::any_of(help, [&options](QLatin1StringView word) { return options.contains(word); });
    if (!helping && !LibraryPresence::there(folder))
        if (const auto made = make(folder); !made)
            return std::unexpected(made.error());
    // sync takes it too: for the folder named on the other computer.
    if (arguments.value(1) != "sync"_L1)
        for (qsizetype at = options.size() - 1; at > 0; --at)
            if (arguments.at(at) == "--create"_L1)
                arguments.removeAt(at);
    return arguments;
}

std::optional<QString> LibraryRequest::folder(QString typed) {
    if (typed.trimmed().isEmpty())
        return std::nullopt;
    if (typed.startsWith("~/"_L1))
        typed = QDir::homePath() + typed.mid(1);
    return QDir(typed).absolutePath();
}
