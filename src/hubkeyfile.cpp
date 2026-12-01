#include "hubkeyfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <algorithm>
#include <cerrno>
#include <chrono>

using namespace Qt::StringLiterals;

namespace {

// How long another's write is waited for.
constexpr auto patience = std::chrono::seconds(10);

// A word that can stand in single quotes inside command="...": nothing that
// would end either, and nothing sshd or the shell would read as more.
[[nodiscard]] bool fitsTheLine(QStringView word) {
    return !word.isEmpty() && std::ranges::none_of(word, [](QChar c) {
        return c == u'"' || c == u'\'' || c == u'\\' || c.category() == QChar::Other_Control;
    });
}

[[nodiscard]] Failure unwritable(const QString &file, const QString &why) { return {Failure::Code::HubKeysUnwritable, {file, why}}; }

} // namespace

std::expected<std::unique_ptr<QLockFile>, Failure> HubKeyFile::hold(const QString &state) {
    QDir().mkpath(state);
    auto lock = std::make_unique<QLockFile>(QDir(state).filePath(u"computers.lock"_s));
    if (!lock->tryLock(patience))
        return std::unexpected(unwritable(lock->fileName(), qt_error_string(EWOULDBLOCK)));
    return lock;
}

std::expected<QStringList, Failure> HubKeyFile::lines(const QString &file) {
    QFile read(file);
    if (!read.exists())
        return QStringList();
    if (!read.open(QIODevice::ReadOnly))
        return std::unexpected(unwritable(file, read.errorString()));
    QStringList lines = QString::fromUtf8(read.readAll()).split('\n');
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines;
}

QString HubKeyFile::marker(const QString &what) { return u"hub %1 --key '"_s.arg(what); }

QString HubKeyFile::mark(const QString &what, const QString &fingerprint) { return marker(what) + fingerprint + u"'\""_s; }

std::expected<QString, Failure> HubKeyFile::forced(const QString &file, const Line &line) {
    QStringList command;
    for (const QString &part : line.program) {
        if (!fitsTheLine(part))
            return std::unexpected(unwritable(file, part));
        command << u"'"_s + part + u"'"_s;
    }
    return u"restrict,command=\"%1 %2 %3"_s.arg(command.join(' '), mark(line.what, line.fingerprint), line.key);
}

std::expected<void, Failure> HubKeyFile::rewrite(const QString &file, const Drop &drop, const QString &add) {
    auto kept = lines(file);
    if (!kept)
        return std::unexpected(kept.error());
    kept->removeIf(drop);
    if (!add.isEmpty())
        *kept << add;
    // ~/.ssh as sshd wants it, when it is made here: its user's alone.
    const QString folder = QFileInfo(file).absolutePath();
    if (!QFileInfo::exists(folder)
        && (!QDir().mkpath(folder) || !QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)))
        return std::unexpected(unwritable(file, qt_error_string(errno)));
    QSaveFile written(file);
    if (!written.open(QIODevice::WriteOnly) || written.write((kept->join('\n') + (kept->isEmpty() ? u""_s : u"\n"_s)).toUtf8()) < 0
        || !written.commit())
        return std::unexpected(unwritable(file, written.errorString()));
    if (!QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner))
        return std::unexpected(unwritable(file, qt_error_string(errno)));
    return {};
}
