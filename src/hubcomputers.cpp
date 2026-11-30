#include "hubcomputers.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <utility>

#include "hubkeyfile.h"
#include "hubobservers.h"
#include "hubowner.h"
#include "hubplace.h"
#include "sshkey.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject toJson(const HubComputers::Computer &computer) {
    return {{"name", computer.name},
            {"fingerprint", computer.fingerprint},
            {"key", computer.key},
            {"identity", computer.identity},
            {"linked", computer.linked.toString(Qt::ISODate)}};
}

[[nodiscard]] HubComputers::Computer fromJson(const QJsonObject &object) {
    return {.name = object.value("name"_L1).toString(),
            .fingerprint = object.value("fingerprint"_L1).toString(),
            .key = object.value("key"_L1).toString(),
            .identity = object.value("identity"_L1).toString(),
            .linked = QDateTime::fromString(object.value("linked"_L1).toString(), Qt::ISODate)};
}

} // namespace

HubComputers HubComputers::usual(const HubPlace &place) {
    return {place.state(), QDir::home().filePath(u".ssh/authorized_keys"_s), {QCoreApplication::applicationFilePath()}};
}

HubObservers HubComputers::observers() const { return {m_state, m_authorizedKeys, m_session}; }

QByteArray HubComputers::linkMessage(QStringView name, QStringView key) {
    return "omabook hub link 1\n" + name.toUtf8() + '\n' + key.toUtf8() + '\n';
}

bool HubComputers::isName(QStringView name) {
    static const QRegularExpression word(u"^[A-Za-z0-9][A-Za-z0-9._-]{0,62}$"_s);
    return word.matchView(name).hasMatch();
}

std::expected<HubComputers::Computer, Failure> HubComputers::link(const Asked &asked) {
    if (!isName(asked.name))
        return std::unexpected(Failure(Failure::Code::HubBadComputerName, {asked.name}));
    const auto key = SshKey::parse(asked.key);
    if (!key)
        return std::unexpected(key.error());
    Computer computer{.name = asked.name,
                      .fingerprint = SshKey::fingerprint(*key),
                      .key = SshKey::line(*key),
                      .identity = asked.identity,
                      .linked = QDateTime::currentDateTimeUtc()};
    if (!HubOwner::signedBy(asked.identity, linkMessage(computer.name, computer.key), asked.signature))
        return std::unexpected(Failure(Failure::Code::HubBadSignature));
    const auto held = holdFor(computer.key);
    if (!held)
        return std::unexpected(held.error());
    Kept now = kept();
    if (!now.owner.isEmpty() && !now.isOwner(asked.identity)) {
        // Not an id the hub knows: the owner's only when one it knows says so.
        QStringList owners = now.since;
        owners << now.owner;
        if (!HubOwner::vouched(owners, asked.identity, computer.key, asked.former))
            return std::unexpected(Failure(Failure::Code::HubNotOwner));
        now.since << asked.identity;
    }
    // Linked again, it replaces what was there under its name or with its key.
    const auto replaced = [&computer](const Computer &other) {
        return other.name == computer.name || other.fingerprint == computer.fingerprint;
    };
    QStringList drop{computer.fingerprint};
    for (const Computer &other : std::as_const(now.computers))
        if (replaced(other))
            drop << other.fingerprint;
    const auto line = keyLine(computer);
    if (!line)
        return std::unexpected(line.error());
    if (const auto written = rewriteKeys(drop, *line); !written)
        return std::unexpected(written.error());
    now.computers.removeIf(replaced);
    now.computers << computer;
    if (now.owner.isEmpty())
        now.owner = asked.identity;
    if (const auto stored = keep(now); !stored)
        return std::unexpected(stored.error());
    return computer;
}

// A key has one role: an observer's opens its report and nothing else (ADR 0019).
std::expected<std::unique_ptr<QLockFile>, Failure> HubComputers::holdFor(const QString &key) const {
    auto held = HubKeyFile::hold(m_state);
    if (!held)
        return held;
    const auto taken = observers().isObservers(key);
    if (!taken)
        return std::unexpected(taken.error());
    if (*taken)
        return std::unexpected(Failure(Failure::Code::HubKeyHasRole));
    return held;
}

std::expected<void, Failure> HubComputers::recognize(const Claimed &claimed) {
    const auto held = HubKeyFile::hold(m_state);
    if (!held)
        return std::unexpected(held.error());
    Kept now = kept();
    const auto asking = std::ranges::find(now.computers, claimed.fingerprint, &Computer::fingerprint);
    if (claimed.fingerprint.isEmpty() || asking == now.computers.end() || !now.isOwner(asking->identity))
        return std::unexpected(Failure(Failure::Code::HubNotOwner));
    if (now.isOwner(claimed.identity))
        return {};
    if (!HubOwner::signedBy(claimed.identity, HubOwner::message(claimed.identity, asking->key), claimed.signature))
        return std::unexpected(Failure(Failure::Code::HubBadSignature));
    QStringList owners = now.since;
    owners << now.owner;
    if (!HubOwner::vouched(owners, claimed.identity, asking->key, claimed.former))
        return std::unexpected(Failure(Failure::Code::HubNotOwner));
    now.since << claimed.identity;
    return keep(now);
}

std::expected<HubComputers::Computer, Failure> HubComputers::unlink(const QString &nameOrFingerprint) {
    const auto held = HubKeyFile::hold(m_state);
    if (!held)
        return std::unexpected(held.error());
    Kept now = kept();
    const auto named = [&nameOrFingerprint](const Computer &computer) {
        return computer.name == nameOrFingerprint || computer.fingerprint == nameOrFingerprint;
    };
    const auto found = std::ranges::find_if(now.computers, named);
    if (found == now.computers.end())
        return std::unexpected(Failure(Failure::Code::HubNoSuchComputer, {nameOrFingerprint}));
    Computer gone = *found;
    // The key first: what fails after it leaves a record that opens nothing.
    if (const auto written = rewriteKeys({gone.fingerprint}, {}); !written)
        return std::unexpected(written.error());
    now.computers.removeIf(named);
    if (const auto stored = keep(now); !stored)
        return std::unexpected(stored.error());
    return gone;
}

QList<HubComputers::Computer> HubComputers::computers() const { return kept().computers; }

std::optional<HubComputers::Computer> HubComputers::byFingerprint(const QString &fingerprint) const {
    for (const Computer &computer : kept().computers)
        if (!fingerprint.isEmpty() && computer.fingerprint == fingerprint)
            return computer;
    return std::nullopt;
}

QString HubComputers::owner() const { return kept().owner; }

bool HubComputers::isOwner(const QString &identity) const { return !identity.isEmpty() && kept().isOwner(identity); }

HubComputers::Kept HubComputers::kept() const {
    QFile file(QDir(m_state).filePath(u"computers.json"_s));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    Kept kept{.owner = object.value("owner"_L1).toString(), .since = {}, .computers = {}};
    for (const auto &id : object.value("owner_ids"_L1).toArray())
        kept.since << id.toString();
    for (const auto &computer : object.value("computers"_L1).toArray())
        kept.computers << fromJson(computer.toObject());
    return kept;
}

std::expected<void, Failure> HubComputers::keep(const Kept &kept) const {
    QJsonArray computers;
    for (const Computer &computer : kept.computers)
        computers.append(toJson(computer));
    QJsonObject written{{"owner", kept.owner}, {"computers", computers}};
    if (!kept.since.isEmpty())
        written.insert("owner_ids"_L1, QJsonArray::fromStringList(kept.since));
    QSaveFile file(QDir(m_state).filePath(u"computers.json"_s));
    if (!QDir().mkpath(m_state) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(written).toJson()) < 0 || !file.commit())
        return std::unexpected(Failure(Failure::Code::HubKeysUnwritable, {file.fileName(), file.errorString()}));
    return {};
}

std::expected<QString, Failure> HubComputers::keyLine(const Computer &computer) const {
    const auto line = HubKeyFile::forced(
        m_authorizedKeys, {.program = m_session, .what = u"session"_s, .fingerprint = computer.fingerprint, .key = computer.key});
    if (!line)
        return std::unexpected(line.error());
    return *line + u" omabook-hub:"_s + computer.name;
}

std::expected<void, Failure> HubComputers::rewriteKeys(const QStringList &drop, const QString &add) const {
    return HubKeyFile::rewrite(
        m_authorizedKeys,
        [&drop](const QString &line) {
            return std::ranges::any_of(
                drop, [&line](const QString &fingerprint) { return line.contains(HubKeyFile::mark(u"session"_s, fingerprint)); });
        },
        add);
}
