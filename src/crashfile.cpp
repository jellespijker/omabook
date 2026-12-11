#include "crashfile.h"

#include <QHash>
#include <algorithm>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {

constexpr auto magic = "omabook-crash 1";

// One line, whatever was in the text.
[[nodiscard]] QByteArray line(const char *word, const QString &text) {
    QString one = text;
    one.replace(u'\n', u' ').replace(u'\r', u' ');
    return QByteArray(word) + ' ' + one.toUtf8() + '\n';
}

[[nodiscard]] QString signalName(int number) {
    static const QHash<int, QString> names{
        {SIGSEGV, u"SIGSEGV"_s}, {SIGBUS, u"SIGBUS"_s}, {SIGILL, u"SIGILL"_s}, {SIGFPE, u"SIGFPE"_s}, {SIGABRT, u"SIGABRT"_s}};
    return names.value(number);
}

// "crumb <msec> <level> <category> <plugin or -> <message>"
[[nodiscard]] std::optional<Reports::Crumb> readCrumb(const QString &rest) {
    const QStringList words = rest.split(u' ');
    if (words.size() < 4)
        return std::nullopt;
    bool number = false;
    const qint64 at = words.at(0).toLongLong(&number);
    if (!number)
        return std::nullopt;
    return Reports::Crumb{.when = QDateTime::fromMSecsSinceEpoch(at),
                          .level = words.at(1),
                          .category = words.at(2),
                          .plugin = words.at(3) == "-"_L1 ? QString() : words.at(3),
                          .message = words.mid(4).join(u' ')};
}

// "frame <address> <start> <end> <build id or -> <name or ->"
void readFrame(const QString &rest, Reports::Event &event) {
    const QStringList words = rest.split(u' ');
    if (words.size() != 5)
        return;
    const quint64 address = words.at(0).toULongLong(nullptr, 16);
    const quint64 start = words.at(1).toULongLong(nullptr, 16);
    if (address == 0)
        return;
    event.frames.append({.address = address, .file = {}, .line = 0, .function = {}});
    if (start == 0 || std::ranges::contains(event.images, start, &Reports::Image::start))
        return;
    const auto said = [](const QString &word) { return word == "-"_L1 ? QString() : word; };
    event.images.append(
        {.start = start, .end = words.at(2).toULongLong(nullptr, 16), .buildId = said(words.at(3)), .name = said(words.at(4))});
}

void readLine(const QString &word, const QString &rest, CrashFile::Read &into) {
    Reports::Event &event = into.event;
    static const QHash<QString, QString Reports::System::*> system{{u"release"_s, &Reports::System::release},
                                                                   {u"environment"_s, &Reports::System::environment},
                                                                   {u"program"_s, &Reports::System::program},
                                                                   {u"os"_s, &Reports::System::os},
                                                                   {u"os_version"_s, &Reports::System::osVersion},
                                                                   {u"kernel"_s, &Reports::System::kernel},
                                                                   {u"arch"_s, &Reports::System::arch},
                                                                   {u"qt"_s, &Reports::System::qt}};
    if (const auto field = system.constFind(word); field != system.constEnd()) {
        event.system.*field.value() = rest;
    } else if (word == "time"_L1) {
        event.when = QDateTime::fromSecsSinceEpoch(rest.toLongLong());
    } else if (word == "signal"_L1) {
        event.signal = signalName(rest.toInt());
    } else if (word == "sent"_L1) {
        event.sent = true;
    } else if (word == "exception"_L1) {
        event.exception = rest;
    } else if (word == "fatal"_L1) {
        event.message = rest;
    } else if (word == "crumb"_L1) {
        if (const auto crumb = readCrumb(rest))
            event.crumbs.append(*crumb);
    } else if (word == "frame"_L1) {
        readFrame(rest, event);
    } else if (word == "end"_L1) {
        into.whole = true;
    }
}

} // namespace

QByteArray CrashFile::header(const Reports::System &system) {
    return QByteArray(magic) + '\n' + line("release", system.release) + line("environment", system.environment)
           + line("program", system.program) + line("os", system.os) + line("os_version", system.osVersion) + line("kernel", system.kernel)
           + line("arch", system.arch) + line("qt", system.qt);
}

QByteArray CrashFile::crumb(const Reports::Crumb &crumb) {
    return line("crumb", u"%1 %2 %3 %4 %5"_s.arg(QString::number(crumb.when.toMSecsSinceEpoch()), crumb.level, crumb.category,
                                                 crumb.plugin.isEmpty() ? u"-"_s : crumb.plugin, crumb.message));
}

QByteArray CrashFile::fatal(const QString &message) { return line("fatal", message); }

QByteArray CrashFile::exception(const QString &type) { return line("exception", type); }

std::optional<CrashFile::Read> CrashFile::read(const QByteArray &contents) {
    const QList<QByteArray> lines = contents.split('\n');
    if (lines.value(0) != magic)
        return std::nullopt;
    Read result;
    result.event.id = Reports::newEventId();
    result.event.level = u"fatal"_s;
    result.event.category = u"app"_s;
    for (const QByteArray &bytes : lines.mid(1)) {
        const QString text = QString::fromUtf8(bytes);
        readLine(text.section(u' ', 0, 0), text.section(u' ', 1), result);
    }
    if (result.event.signal.isEmpty() || !result.event.when.isValid())
        return std::nullopt;
    return result;
}
