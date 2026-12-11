#include "hubsession.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

#include "hubobserverrequests.h"
#include "hubobservers.h"
#include "hubrequests.h"
#include "hubstore.h"
#include "log.h"

using namespace Qt::StringLiterals;

namespace {

// Requests the session answers itself, beside the ones it hands on.
const QStringList &ownRequests() {
    static const QStringList own{u"computers"_s, u"forget"_s, u"hello"_s, u"unlink"_s};
    return own;
}

[[nodiscard]] QByteArray compact(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

// The requests that set the hub up or send from it (#329, ADR 0023): its owner's computers alone, asked at each.
const QStringList &forTheOwner() {
    static const QStringList owner{
        u"ai"_s,           u"ai-set"_s,           u"ai-test"_s, u"backup-diff"_s,     u"backup-hour"_s,        u"backup-restore"_s,
        u"backup-setup"_s, u"backup-snapshots"_s, u"backups"_s, u"destination-add"_s, u"destination-remove"_s, u"libraries"_s,
        u"library-keep"_s, u"library-make"_s,     u"phone"_s,   u"phone-set"_s,       u"work-retry"_s,         u"work-set"_s};
    return owner;
}

// The longest piece of what a client sent that the log keeps.
constexpr qsizetype longestShown = 120;

[[nodiscard]] QJsonObject succeeded(QJsonObject answer) {
    answer.insert("ok"_L1, true);
    return answer;
}

} // namespace

QString HubSession::shown(QStringView said) {
    QString kept = said.left(longestShown).toString();
    // One line of the log for each thing that happened, whatever was sent.
    for (QChar &c : kept)
        if (c.category() == QChar::Other_Control)
            c = u' ';
    return said.size() > longestShown ? kept + u"..."_s : kept;
}

QJsonObject HubSession::hello() { return {{"request", "hello"}, {"protocol", protocol}}; }

const QStringList &HubSession::relayed() {
    static const QStringList relayed = [] {
        QStringList relayed{u"devices"_s, u"devices-set"_s, u"snapshots"_s, u"snapshots-forget"_s,
                            u"status"_s,  u"sync"_s,        u"work"_s,      u"work-cancel"_s};
        relayed << forTheOwner();
        relayed.sort();
        return relayed;
    }();
    return relayed;
}

bool HubSession::asksForSession(QStringView command) {
    static const QRegularExpression session(u"^\\s*((\\S*/)?omabook\\s+hub\\s+session)?\\s*$"_s);
    return session.matchView(command).hasMatch();
}

QByteArray HubSession::answer(const QByteArray &line) {
    if (m_over)
        return compact(HubRequests::refusal(Failure(Failure::Code::HubProtocol, {QString::number(protocol)})));
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(line, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        qCWarning(lcHub).noquote() << "A session for the key"
                                   << m_fingerprint
                                   // Never the line itself, which may hold a key (#329).
                                   << u"sent a line that is no JSON object ("_s + QString::number(line.size())
                                          + (m_computer ? u" bytes): refused."_s : u" bytes): refused, and the session ended."_s);
        const QJsonObject refused = HubRequests::refusal(Failure(Failure::Code::HubBadRequest));
        return compact(m_computer ? refused : ending(refused));
    }
    return compact(m_computer ? answerTo(document.object()) : greet(document.object()));
}

QJsonObject HubSession::ending(QJsonObject answer) {
    m_over = true;
    answer.insert("protocol"_L1, protocol);
    return answer;
}

QJsonObject HubSession::greet(const QJsonObject &asked) {
    if (asked.value("request"_L1).toString() != u"hello"_s || asked.value("protocol"_L1).toInt() != protocol) {
        qCWarning(lcHub).noquote() << "A session for the key" << m_fingerprint << "began with something other than a hello in protocol"
                                   << protocol
                                   // The request's name alone: what it carries may hold a key (#329).
                                   << u"("_s + shown(asked.value("request"_L1).toString()) + u"): refused, and the session ended."_s;
        return ending(HubRequests::refusal(Failure(Failure::Code::HubProtocol, {QString::number(protocol)})));
    }
    const auto computer = m_computers.byFingerprint(m_fingerprint);
    if (!computer || !m_computers.isOwner(computer->identity)) {
        qCWarning(lcHub).noquote() << "A session for the key" << m_fingerprint
                                   << (computer ? "of a computer not the hub owner's" : "that isn't linked to this hub")
                                   << "said hello: refused.";
        QJsonObject refused = HubRequests::refusal(Failure(computer ? Failure::Code::HubNotOwner : Failure::Code::HubNotAComputer));
        refused.insert("linked"_L1, false);
        return ending(refused);
    }
    m_computer = computer;
    noteClaim(asked, computer->name);
    noteOwner(asked, *computer);
    qCInfo(lcHub).noquote() << "A session began for" << computer->name << u"("_s + m_fingerprint + u")."_s;
    QStringList requests = ownRequests() + relayed() + HubObserverRequests::names();
    if (!m_stores.isEmpty())
        requests << u"store"_s << HubStore::ownerRequests().keys();
    requests.sort();
    return succeeded({{"protocol", protocol},
                      {"computer", computer->name},
                      {"version", QString::fromLatin1(OMABOOK_VERSION)},
                      {"requests", QJsonArray::fromStringList(requests)}});
}

QJsonObject HubSession::answerTo(const QJsonObject &asked) {
    // Unlinked meanwhile, from another session or on the hub itself: no more.
    const auto still = m_computers.byFingerprint(m_fingerprint);
    if (!still) {
        QJsonObject refused = HubRequests::refusal(Failure(Failure::Code::HubNotAComputer));
        refused.insert("linked"_L1, false);
        return ending(refused);
    }
    const QString name = asked.value("request"_L1).toString();
    noteClaim(asked, still->name);
    if (name == u"hello"_s)
        return greet(asked);
    if (name == u"computers"_s)
        return computers();
    if (name == u"forget"_s)
        return forget(asked.value("name"_L1).toString(), *still);
    if (name == u"unlink"_s) {
        const auto gone = m_computers.unlink(m_fingerprint);
        if (!gone)
            return HubRequests::refusal(gone.error());
        qCInfo(lcHub).noquote() << gone->name << "unlinked itself: its key is gone.";
        return ending(succeeded({{"computer", gone->name}}));
    }
    if (const auto beside = answeredBeside(name, asked, *still))
        return *beside;
    if (!relayed().contains(name)) {
        qCWarning(lcHub).noquote() << still->name << "asked for" << (name.isEmpty() ? u"no request"_s : u"the request "_s + shown(name))
                                   << "which the hub doesn't take: refused.";
        return HubRequests::refusal(name.isEmpty() ? Failure(Failure::Code::HubBadRequest)
                                                   : Failure(Failure::Code::HubUnknownRequest, {name}));
    }
    if (forTheOwner().contains(name) && !m_computers.isOwner(still->identity)) {
        qCWarning(lcHub).noquote() << still->name << "isn't the hub owner's: its request" << name << "was refused.";
        return HubRequests::refusal(Failure(Failure::Code::HubNotOwner));
    }
    // Who asks is the key's computer, never what the line says.
    QJsonObject handed = asked;
    handed.insert("computer"_L1, still->name);
    const QByteArray answered = m_relay(compact(handed));
    const QJsonDocument document = QJsonDocument::fromJson(answered);
    return document.isObject() ? document.object() : HubRequests::refusal(Failure(Failure::Code::HubBadRequest));
}

// The observers (#335), another computer's or hub's snapshots kept here
// (#196), and the stores of them (#439): answered here, beside the daemon.
std::optional<QJsonObject> HubSession::answeredBeside(const QString &name, const QJsonObject &asked,
                                                      const HubComputers::Computer &computer) {
    if (HubObserverRequests::names().contains(name)) {
        // Only the owner's computers add, list and remove observers.
        if (!m_computers.isOwner(computer.identity))
            return HubRequests::refusal(Failure(Failure::Code::HubNotOwner));
        return HubObserverRequests::answer(asked, m_computers.observers(), m_relay, computer.name);
    }
    const HubStore::OwnerRequest owners = HubStore::ownerRequests().value(name);
    if (m_stores.isEmpty() || (name != u"store"_s && !owners))
        return std::nullopt;
    // The stores the hub keeps (#439): seen and removed by the owner's computers alone.
    if (owners) {
        if (!m_computers.isOwner(computer.identity))
            return HubRequests::refusal(Failure(Failure::Code::HubNotOwner));
        const HubStore stores(m_stores);
        const auto answered = (stores.*owners)(asked, computer.name);
        return answered ? succeeded(*answered) : HubRequests::refusal(answered.error());
    }
    const auto stored = HubStore(m_stores).answer(asked, computer.name);
    return stored ? succeeded(*stored) : HubRequests::refusal(stored.error());
}

QJsonObject HubSession::computers() const {
    QJsonArray computers;
    for (const HubComputers::Computer &computer : m_computers.computers())
        computers.append(QJsonObject{{"name", computer.name},
                                     {"fingerprint", computer.fingerprint},
                                     {"linked", computer.linked.toString(Qt::ISODate)},
                                     {"this", computer.fingerprint == m_fingerprint}});
    return succeeded({{"computers", computers}});
}

QJsonObject HubSession::forget(const QString &named, const HubComputers::Computer &asking) {
    // By its name alone: a fingerprint is no name, and a computer is forgotten as the person sees it listed.
    if (!HubComputers::isName(named))
        return HubRequests::refusal(Failure(Failure::Code::HubBadComputerName, {shown(named)}));
    const auto gone = m_computers.unlink(named);
    if (!gone)
        return HubRequests::refusal(gone.error());
    qCInfo(lcHub).noquote() << asking.name << "took the key of" << gone->name << u"("_s + gone->fingerprint + u") away."_s;
    // The observers it added stay, and are named, so the person can see to them (#335).
    const QStringList observers = m_computers.observers().addedBy(gone->name);
    if (!observers.isEmpty())
        qCInfo(lcHub).noquote() << gone->name << "had added these observers, which stay:" << observers.join(u", "_s);
    // Its own key gone, nothing more is answered: as unlink.
    const QJsonObject answer = succeeded({{"computer", gone->name}, {"observers", QJsonArray::fromStringList(observers)}});
    return gone->fingerprint == m_fingerprint ? ending(answer) : answer;
}

// An owner's computer that gave up a person says who it is now (#283), at its
// hello and again once a sync of this session made it someone else: its next
// link, or another of the person's computers', is taken under that id.
void HubSession::noteOwner(const QJsonObject &asked, const HubComputers::Computer &computer) {
    if (!asked.contains("former"_L1))
        return;
    const auto recognized = m_computers.recognize({.fingerprint = m_fingerprint,
                                                   .identity = asked.value("identity"_L1).toString(),
                                                   .signature = asked.value("signature"_L1).toString(),
                                                   .former = asked.value("former"_L1).toString()});
    if (!recognized)
        qCWarning(lcHub).noquote() << computer.name << u"said who it is now, and the hub did not take it:"_s << recognized.error().text();
}

void HubSession::noteClaim(const QJsonObject &asked, const QString &name) const {
    if (const QString claimed = asked.value("computer"_L1).toString(); asked.contains("computer"_L1) && claimed != name)
        qCWarning(lcHub).noquote() << "The key of" << name << u"("_s + m_fingerprint + u") said it was"_s << shown(claimed)
                                   << "in its request: it is answered as" << name + u"."_s;
}
