#include "hublinks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <algorithm>
#include <cerrno>
#include <utility>

#include "hubcomputers.h"
#include "hubowner.h"
#include "hubsession.h"
#include "person.h"
#include "remote.h"
#include "sshkey.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QStringList usualSsh() {
    // Never a password prompt nobody can see, and no wait on a hub that is off.
    return {u"ssh"_s, u"-o"_s, u"BatchMode=yes"_s, u"-o"_s, u"ConnectTimeout=10"_s};
}

[[nodiscard]] QByteArray compact(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

// What ssh or the far side said last, for a failure's words.
[[nodiscard]] QString lastSaid(const Remote::Result &result) {
    const QString said = result.error.section('\n', -1).trimmed();
    return said.isEmpty() ? QString::number(result.code) : said;
}

// Never over a connection the person's ssh keeps open (ControlMaster): the hub
// would be reached as whoever opened it, whatever the key.
[[nodiscard]] QStringList ownConnection() { return {u"-o"_s, u"ControlPath=none"_s}; }

// Whether the computer at `host` lets ssh in with no key and no password at
// all, as Tailscale SSH does: authorized_keys isn't read then, and the command
// on a key's line never applies (#252). sshd turns this away.
[[nodiscard]] bool letsInWithoutKey(const QString &host, const QStringList &ssh) {
    const Remote unproven(host, ssh + ownConnection() + QStringList{u"-o"_s, u"PreferredAuthentications=none"_s});
    return unproven.run(u"true"_s).code == 0;
}

[[nodiscard]] std::expected<SshKey::Public, Failure> keyOf(const QString &file, const QString &computer) {
    if (QFile::exists(file))
        return SshKey::publicOf(file);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()))
        return std::unexpected(Failure(Failure::Code::HubKeyUnmade, {file, qt_error_string(errno)}));
    return SshKey::generate(file, u"omabook hub key of "_s + computer);
}

} // namespace

HubLinks::HubLinks(QString folder, QStringList ssh, const QString &person)
    : m_folder(std::move(folder)), m_ssh(ssh.isEmpty() ? usualSsh() : std::move(ssh)),
      m_person(person.isEmpty() ? Person::userKeyFile() : person) {}

QString HubLinks::usualFolder() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/omabook/hubs"_s; }

QString HubLinks::thisComputer() {
    static const QRegularExpression notInAWord(u"[^A-Za-z0-9._-]+"_s);
    const QString name = QSysInfo::machineHostName().section('.', 0, 0).replace(notInAWord, u"-"_s).left(63);
    return HubComputers::isName(name) ? name : u"computer"_s;
}

QString HubLinks::keyFile() const { return QDir(m_folder).filePath(u"key"_s); }

QList<HubLinks::Hub> HubLinks::hubs() const {
    QFile file(QDir(m_folder).filePath(u"hubs.json"_s));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QList<Hub> hubs;
    for (const auto &value : QJsonDocument::fromJson(file.readAll()).array()) {
        const QJsonObject hub = value.toObject();
        hubs << Hub{.host = hub.value("host"_L1).toString(),
                    .computer = hub.value("computer"_L1).toString(),
                    .fingerprint = hub.value("fingerprint"_L1).toString(),
                    .linked = QDateTime::fromString(hub.value("linked"_L1).toString(), Qt::ISODate)};
    }
    return hubs;
}

std::expected<void, Failure> HubLinks::keep(const QList<Hub> &hubs) const {
    QJsonArray kept;
    for (const Hub &hub : hubs)
        kept.append(QJsonObject{{"host", hub.host},
                                {"computer", hub.computer},
                                {"fingerprint", hub.fingerprint},
                                {"linked", hub.linked.toString(Qt::ISODate)}});
    QSaveFile file(QDir(m_folder).filePath(u"hubs.json"_s));
    if (!QDir().mkpath(m_folder) || !file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(kept).toJson()) < 0 || !file.commit())
        return std::unexpected(Failure(Failure::Code::HubKeyUnmade, {file.fileName(), file.errorString()}));
    return {};
}

bool HubLinks::isLinked(const QString &host) const {
    return std::ranges::any_of(hubs(), [&host](const Hub &hub) { return hub.host == host; });
}

HubLinks::Session::Session(std::unique_ptr<QProcess> ssh) : m_ssh(std::move(ssh)) {}

HubLinks::Session::~Session() {
    m_ssh->closeWriteChannel();
    if (!m_ssh->waitForFinished(5000)) {
        m_ssh->kill();
        m_ssh->waitForFinished(2000);
    }
}

QByteArray HubLinks::Session::ask(const QByteArray &line) {
    if (m_ssh->state() != QProcess::Running)
        return {};
    m_ssh->write(line + '\n');
    // A step may take a while (a large change log taken in); an hour is a hung link.
    while (!m_ssh->canReadLine())
        if (!m_ssh->waitForReadyRead(3600 * 1000))
            return m_ssh->canReadLine() ? m_ssh->readLine().trimmed() : QByteArray();
    return m_ssh->readLine().trimmed();
}

QString HubLinks::Session::said() const { return QString::fromUtf8(m_ssh->readAllStandardError()).trimmed().section('\n', -1); }

std::expected<HubLinks::Hub, Failure> HubLinks::add(const QString &host, const QString &computer, const Person &person) {
    if (!HubComputers::isName(computer))
        return std::unexpected(Failure(Failure::Code::HubBadComputerName, {computer}));
    // Asked before anything is written there: such a hub takes no key (#252).
    if (letsInWithoutKey(host, m_ssh))
        return std::unexpected(Failure(Failure::Code::HubKeyNotHeld, {host}));
    const auto key = keyOf(keyFile(), computer);
    if (!key)
        return std::unexpected(key.error());
    const QString line = SshKey::line(*key);
    const QTemporaryDir here;
    QFile given(here.filePath(u"key.pub"_s));
    if (!here.isValid() || !given.open(QIODevice::WriteOnly) || given.write(line.toUtf8() + '\n') < 0)
        return std::unexpected(Failure(Failure::Code::HubKeyUnmade, {given.fileName(), given.errorString()}));
    given.close();
    // Over the person's own ssh, once: the hub installs the key for its session.
    const QStringList allow{
        u"hub"_s,        u"allow"_s,  u"--name"_s,      computer,
        u"--identity"_s, person.id(), u"--signature"_s, HubOwner::signature(person, HubComputers::linkMessage(computer, line))};
    const Remote hubShell(host, m_ssh);
    const Remote::Result allowed = hubShell.omabook(allow, given.fileName());
    QJsonObject answer = QJsonDocument::fromJson(allowed.output).object();
    // Refused, and this computer was someone else before (it paired, #283): asked again with the word of who it
    // was, which a hub that knew it so takes. Only then, since a hub from before takes no such word.
    if (!answer.value("ok"_L1).toBool() && answer.contains("error"_L1)) {
        PersonFile kept(m_person);
        if (const HubOwner::Claim claim = HubOwner::claim(kept, line); claim.identity == person.id()) {
            const Remote::Result again = hubShell.omabook(allow + QStringList{u"--former"_s, claim.former}, given.fileName());
            const QJsonObject taken = QJsonDocument::fromJson(again.output).object();
            if (taken.value("ok"_L1).toBool())
                answer = taken;
        }
    }
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(answer.contains("error"_L1) ? Failure::said(answer.value("error"_L1).toString())
                                                           : Failure(Failure::Code::HubUnreachable, {host, lastSaid(allowed)}));
    Hub hub{.host = host, .computer = computer, .fingerprint = SshKey::fingerprint(*key), .linked = QDateTime::currentDateTimeUtc()};
    QList<Hub> hubs = this->hubs();
    hubs.removeIf([&host](const Hub &other) { return other.host == host; });
    hubs << hub;
    if (const auto kept = keep(hubs); !kept)
        return std::unexpected(kept.error());
    // The key opens the session, and the session knows this computer by it.
    const auto greeted = exchange(host, {});
    if (!greeted)
        return std::unexpected(greeted.error());
    return hub;
}

std::expected<HubLinks::Hub, Failure> HubLinks::remove(const QString &host) {
    QList<Hub> hubs = this->hubs();
    const auto found = std::ranges::find_if(hubs, [&host](const Hub &hub) { return hub.host == host; });
    if (found == hubs.end())
        return std::unexpected(Failure(Failure::Code::HubNotLinked, {host}));
    Hub hub = *found;
    if (const auto unlinked = ask(host, {{"request", "unlink"}}); !unlinked && unlinked.error().code() != Failure::Code::HubNotLinked)
        return std::unexpected(unlinked.error());
    hubs.removeIf([&host](const Hub &other) { return other.host == host; });
    if (const auto kept = keep(hubs); !kept)
        return std::unexpected(kept.error());
    return hub;
}

std::expected<HubLinks::Forgotten, Failure> HubLinks::forget(const QString &host, const QString &computer) const {
    const auto forgotten = ask(host, {{"request", "forget"}, {"name", computer}});
    if (!forgotten)
        return std::unexpected(forgotten.error());
    return Forgotten{.computer = forgotten->value("computer"_L1).toString(),
                     .observers = forgotten->value("observers"_L1).toVariant().toStringList()};
}

std::expected<QJsonObject, Failure> HubLinks::observers(const QString &host, const QJsonObject &request) const {
    const QString name = request.value("request"_L1).toString();
    if (!isLinked(host))
        return std::unexpected(Failure(Failure::Code::HubNotLinked, {host}));
    if (name == u"observer-add"_s && letsInWithoutKey(host, m_ssh))
        return std::unexpected(Failure(Failure::Code::HubKeyNotHeld, {host}));
    return ask(host, request, Failure(Failure::Code::HubNoObservers, {host}));
}

std::expected<QString, Failure> HubLinks::meant(const QString &named) const {
    if (!named.isEmpty())
        return named;
    const QList<Hub> linked = hubs();
    if (linked.size() == 1)
        return linked.first().host;
    return std::unexpected(Failure(linked.isEmpty() ? Failure::Code::HubNoneLinked : Failure::Code::HubWhichOne));
}

std::expected<QJsonObject, Failure> HubLinks::ask(const QString &host, const QJsonObject &request, const Failure &older) const {
    const auto session = open(host);
    if (!session)
        return std::unexpected(session.error());
    if (!(*session)->takes(request.value("request"_L1).toString()))
        return std::unexpected(older);
    QJsonObject answer = QJsonDocument::fromJson((*session)->ask(compact(request))).object();
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(answer.isEmpty() ? Failure(Failure::Code::HubSessionEnded, {host})
                                                : Failure::said(answer.value("error"_L1).toString()));
    return answer;
}

std::expected<QJsonObject, Failure> HubLinks::ask(const QString &host, const QJsonObject &request) const {
    const auto answers = exchange(host, {request});
    if (!answers)
        return std::unexpected(answers.error());
    QJsonObject answer = answers->value(0);
    if (!answer.value("ok"_L1).toBool())
        return std::unexpected(Failure::said(answer.value("error"_L1).toString()));
    return answer;
}

std::expected<std::unique_ptr<HubLinks::Session>, Failure> HubLinks::open(const QString &host) const {
    if (!isLinked(host))
        return std::unexpected(Failure(Failure::Code::HubNotLinked, {host}));
    auto ssh = std::make_unique<QProcess>();
    // This key alone: never another of the person's, which may open a shell there. No agent either: ssh
    // tries an agent's keys first, so one holding the key that links would answer for this one (#254).
    // "--" ends ssh's own options, so a host can never be read as one.
    ssh->start(m_ssh.first(), m_ssh.mid(1) + ownConnection()
                                  + QStringList{u"-i"_s, keyFile(), u"-o"_s, u"IdentitiesOnly=yes"_s, u"-o"_s, u"IdentityAgent=none"_s,
                                                u"--"_s, host, u"omabook hub session"_s});
    if (!ssh->waitForStarted(5000))
        return std::unexpected(Failure(Failure::Code::HubSessionEnded, {host}));
    auto session = std::make_unique<Session>(std::move(ssh));
    QJsonObject hello = HubSession::hello();
    // Who this computer is now, when it was someone else before (#283); a hub from before reads past it.
    PersonFile kept(m_person);
    if (const auto key = SshKey::publicOf(keyFile())) {
        if (const HubOwner::Claim claim = HubOwner::claim(kept, SshKey::line(*key)); !claim.former.isEmpty()) {
            hello.insert("identity"_L1, claim.identity);
            hello.insert("signature"_L1, claim.signature);
            hello.insert("former"_L1, claim.former);
        }
    }
    const QByteArray answered = session->ask(compact(hello));
    const QJsonObject greeting = QJsonDocument::fromJson(answered).object();
    if (greeting.isEmpty()) {
        const QString said = session->said();
        // sshd turned the key away: the hub has taken it off (omabook hub forget).
        if (said.contains(u"Permission denied (publickey"_s))
            return std::unexpected(Failure(Failure::Code::HubNotLinked, {host}));
        return std::unexpected(said.isEmpty() ? Failure(Failure::Code::HubSessionEnded, {host})
                                              : Failure(Failure::Code::HubUnreachable, {host, said}));
    }
    // The key's session says its protocol with every refusal of a hello. An
    // answer without it is the session of no key, which hands the hello to the
    // daemon: ssh let this computer in some other way (#252).
    if (!greeting.value("ok"_L1).toBool() && !greeting.contains("protocol"_L1))
        return std::unexpected(Failure(Failure::Code::HubKeyNotHeld, {host}));
    if (greeting.contains("linked"_L1) && !greeting.value("linked"_L1).toBool())
        return std::unexpected(Failure(Failure::Code::HubNotLinked, {host}));
    if (!greeting.value("ok"_L1).toBool())
        return std::unexpected(Failure::said(greeting.value("error"_L1).toString()));
    session->greeted(greeting.value("requests"_L1).toVariant().toStringList());
    return session;
}

std::expected<QList<QJsonObject>, Failure> HubLinks::exchange(const QString &host, const QList<QJsonObject> &requests) const {
    const auto session = open(host);
    if (!session)
        return std::unexpected(session.error());
    QList<QJsonObject> answers;
    for (const QJsonObject &request : requests)
        answers << QJsonDocument::fromJson((*session)->ask(compact(request))).object();
    return answers;
}
