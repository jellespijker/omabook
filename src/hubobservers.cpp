#include "hubobservers.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <algorithm>
#include <cerrno>
#include <utility>

#include "hubcomputers.h"
#include "hubkeyfile.h"
#include "sshkey.h"

using namespace Qt::StringLiterals;

namespace {

constexpr auto observing = "observe"_L1;

[[nodiscard]] QString base64Of(const QString &key) { return key.section(u' ', 1, 1); }

// Whether `line` is one this hub writes for the observer with this key, and
// nothing else that holds the same words: `restrict`, the observe command and
// the key's type and Base64 alone.
[[nodiscard]] bool observerLine(const QString &line, const QString &fingerprint, const QString &key) {
    return line.startsWith(u"restrict,command=\""_s) && line.endsWith(HubKeyFile::mark(observing, fingerprint) + u' ' + key)
           && line.count(u'"') == 2;
}

[[nodiscard]] QJsonObject toJson(const HubObservers::Observer &observer) {
    return {{"fingerprint", observer.fingerprint},
            {"key", observer.key},
            {"library", observer.library},
            {"titles", observer.titles},
            {"added", observer.added.toString(Qt::ISODate)},
            {"added_by", observer.addedBy}};
}

[[nodiscard]] HubObservers::Observer fromJson(const QJsonObject &object) {
    return {.fingerprint = object.value("fingerprint"_L1).toString(),
            .key = object.value("key"_L1).toString(),
            .library = object.value("library"_L1).toString(),
            .titles = object.value("titles"_L1).toBool(),
            .added = QDateTime::fromString(object.value("added"_L1).toString(), Qt::ISODate),
            .addedBy = object.value("added_by"_L1).toString()};
}

} // namespace

QString HubObservers::home() const {
    // authorized_keys is ~/.ssh/authorized_keys.
    return QFileInfo(QFileInfo(m_authorizedKeys).absolutePath()).absolutePath();
}

std::expected<HubObservers::Observer, Failure> HubObservers::add(const Asked &asked) {
    // Exactly a type and its Base64: no options, comment, further space or
    // line, whatever a parser of public lines would read past.
    const auto key = SshKey::parse(asked.key);
    if (!key || SshKey::line(*key) != asked.key)
        return std::unexpected(Failure(Failure::Code::HubBadObserverKey));
    Observer observer{.fingerprint = SshKey::fingerprint(*key),
                      .key = asked.key,
                      .library = asked.library,
                      .titles = asked.titles,
                      .added = QDateTime::currentDateTimeUtc(),
                      .addedBy = asked.by};
    const auto held = HubKeyFile::hold(m_state);
    if (!held)
        return std::unexpected(held.error());
    if (const auto spare = unclaimed(observer.key, observer.fingerprint); !spare)
        return std::unexpected(spare.error());
    auto listed = kept();
    if (!listed)
        return std::unexpected(listed.error());
    QList<Observer> &now = *listed;
    now.removeIf([&observer](const Observer &other) { return other.fingerprint == observer.fingerprint; });
    if (now.size() >= most)
        return std::unexpected(Failure(Failure::Code::HubTooManyObservers, {QString::number(most)}));
    now << observer;
    const auto line = HubKeyFile::forced(
        m_authorizedKeys, {.program = m_program, .what = observing, .fingerprint = observer.fingerprint, .key = observer.key});
    if (!line)
        return std::unexpected(line.error());
    // The record first: a line without one opens nothing.
    if (const auto stored = keep(now); !stored)
        return std::unexpected(stored.error());
    const auto own = [&observer](const QString &each) { return observerLine(each, observer.fingerprint, observer.key); };
    if (const auto written = HubKeyFile::rewrite(m_authorizedKeys, own, *line); !written)
        return std::unexpected(written.error());
    return observer;
}

std::expected<void, Failure> HubObservers::unclaimed(const QString &key, const QString &fingerprint) const {
    const Failure taken(Failure::Code::HubKeyHasRole);
    const HubComputers computers(m_state, m_authorizedKeys, m_program);
    if (std::ranges::any_of(computers.computers(), [&](const HubComputers::Computer &computer) {
            return computer.fingerprint == fingerprint || computer.key == key;
        }))
        return std::unexpected(taken);
    // Every file the hub's sshd may take a key from, and those the container's
    // next start takes the owner's keys from (/keys, linked at ~/ssh/given), as
    // a key put there since it started is theirs already.
    QStringList files{m_authorizedKeys, m_authorizedKeys + u"2"_s, QDir(home()).filePath(u"ssh/admit_keys"_s)};
    const QFileInfo given(QDir(home()).filePath(u"ssh/given"_s));
    if (given.exists()) {
        if (!given.isReadable() || !given.isExecutable())
            return std::unexpected(Failure(Failure::Code::HubKeysUnwritable, {given.filePath(), qt_error_string(EACCES)}));
        const QDir folder(given.filePath());
        for (const QString &name : folder.entryList({u"*.pub"_s}, QDir::Files))
            files << folder.filePath(name);
        files << folder.filePath(u"authorized_keys"_s);
    }
    const QString blob = base64Of(key);
    for (const QString &file : files) {
        const auto lines = HubKeyFile::lines(file);
        if (!lines)
            return std::unexpected(lines.error());
        if (std::ranges::any_of(*lines, [&](const QString &line) {
                return line.contains(blob) && !(file == m_authorizedKeys && observerLine(line, fingerprint, key));
            }))
            return std::unexpected(taken);
    }
    return {};
}

std::expected<HubObservers::Observer, Failure> HubObservers::remove(const QString &fingerprint) {
    const auto held = HubKeyFile::hold(m_state);
    if (!held)
        return std::unexpected(held.error());
    auto listed = kept();
    if (!listed)
        return std::unexpected(listed.error());
    QList<Observer> &now = *listed;
    const auto found = std::ranges::find(now, fingerprint, &Observer::fingerprint);
    if (fingerprint.isEmpty() || found == now.end())
        return std::unexpected(Failure(Failure::Code::HubNoSuchObserver, {fingerprint.left(64)}));
    Observer gone = *found;
    // The record first: without one the observe command answers nothing, even
    // should the key's line not come out.
    now.erase(found);
    if (const auto stored = keep(now); !stored)
        return std::unexpected(stored.error());
    const auto own = [&gone](const QString &line) { return observerLine(line, gone.fingerprint, gone.key); };
    if (const auto written = HubKeyFile::rewrite(m_authorizedKeys, own, {}); !written)
        return std::unexpected(written.error());
    return gone;
}

std::expected<QList<HubObservers::Observer>, Failure> HubObservers::kept() const {
    QFile file(QDir(m_state).filePath(u"observers.json"_s));
    if (!file.exists())
        return QList<Observer>();
    const Failure unreadable(Failure::Code::HubObserversUnread, {file.fileName()});
    if (!file.open(QIODevice::ReadOnly))
        return std::unexpected(unreadable);
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isArray())
        return std::unexpected(unreadable);
    QList<Observer> observers;
    for (const auto &each : document.array()) {
        const Observer observer = fromJson(each.toObject());
        if (observer.fingerprint.isEmpty() || observer.key.isEmpty())
            return std::unexpected(unreadable);
        observers << observer;
    }
    return observers;
}

std::optional<HubObservers::Observer> HubObservers::byFingerprint(const QString &fingerprint) const {
    for (const Observer &observer : observers())
        if (!fingerprint.isEmpty() && observer.fingerprint == fingerprint)
            return observer;
    return std::nullopt;
}

QStringList HubObservers::addedBy(const QString &name) const {
    QStringList added;
    for (const Observer &observer : observers())
        if (!name.isEmpty() && observer.addedBy == name)
            added << observer.fingerprint;
    return added;
}

std::expected<bool, Failure> HubObservers::isObservers(const QString &key) const {
    if (std::ranges::any_of(observers(), [&key](const Observer &observer) { return observer.key == key; }))
        return true;
    const auto lines = HubKeyFile::lines(m_authorizedKeys);
    if (!lines)
        return std::unexpected(lines.error());
    return std::ranges::any_of(*lines, [blob = base64Of(key), marker = u' ' + HubKeyFile::marker(observing)](const QString &line) {
        return line.contains(marker) && line.contains(blob);
    });
}

std::expected<void, Failure> HubObservers::keep(const QList<Observer> &observers) const {
    QJsonArray kept;
    for (const Observer &observer : observers)
        kept.append(toJson(observer));
    QSaveFile file(QDir(m_state).filePath(u"observers.json"_s));
    if (!QDir().mkpath(m_state) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(kept).toJson()) < 0 || !file.commit())
        return std::unexpected(Failure(Failure::Code::HubKeysUnwritable, {file.fileName(), file.errorString()}));
    return {};
}

QList<HubObservers::HostKey> HubObservers::hostKeys() const {
    const QString own = QDir(home()).filePath(u"ssh/ssh_host_ed25519_key.pub"_s);
    const QStringList files = QFile::exists(own) ? QStringList{own}
                                                 : QStringList{u"/etc/ssh/ssh_host_ed25519_key.pub"_s, u"/etc/ssh/ssh_host_ecdsa_key.pub"_s,
                                                               u"/etc/ssh/ssh_host_rsa_key.pub"_s};
    QList<HostKey> keys;
    for (const QString &name : files) {
        QFile file(name);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QList<QByteArray> words = file.read(8192).simplified().split(' ');
        const auto blob = QByteArray::fromBase64Encoding(words.value(1), QByteArray::AbortOnBase64DecodingErrors);
        if (words.size() < 2 || !blob || blob.decoded.isEmpty())
            continue;
        keys << HostKey{.type = QString::fromLatin1(words.at(0)),
                        .fingerprint = SshKey::fingerprint({.type = words.at(0), .blob = blob.decoded})};
    }
    return keys;
}
