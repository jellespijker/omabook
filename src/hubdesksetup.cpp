// The window's setting up of a hub from a linked computer (#329, ADR 0023):
// HubDesk's part for the Hubs panel's pages of the hub's libraries, its
// background work and its backups. Each is a typed request over the hub's
// session (HubSetup); a credential typed for a destination goes straight into
// it, and a recovery key the hub makes is shown once and kept nowhere here.

#include <QJsonArray>
#include <QJsonObject>

#include "hubclient.h"
#include "hubdesk.h"
#include "hubstanding.h"

using namespace Qt::StringLiterals;

void HubDesk::askSetup(const QString &doing, const QString &host, const QJsonObject &request, const QString &done,
                       std::function<void(const QJsonObject &answer, QVariantMap &state)> keep) {
    work(doing, host, [this, hubs = m_hubs.get(), host, request, done, keep = std::move(keep)] {
        const auto answer = HubClient::asked(host, [hubs, host](const QJsonObject &asked) { return hubs->ask(host, asked); }, request);
        // A change that waits for a yes went through no more than a refusal did.
        const bool waits = answer && answer->contains("applied"_L1) && !answer->value("applied"_L1).toBool();
        QString said = waits ? QString() : done;
        if (!answer)
            said = answer.error().text();
        Outcome outcome{.said = said, .failed = !answer, .states = {}, .synced = {}, .unpaired = {}, .automatic = {}, .byHand = {}};
        QVariantMap state = HubStanding::of(*hubs, host);
        if (answer && keep)
            keep(*answer, state);
        if (const QString key = answer ? answer->value("recovery_key"_L1).toString() : QString(); !key.isEmpty())
            QMetaObject::invokeMethod(this, [this, host, key, name = request.value("name"_L1).toString()] {
                m_recoveryKey = {{u"host"_s, host}, {u"for"_s, name}, {u"key"_s, key}};
                emit changed();
            });
        outcome.states.insert(host, state);
        return outcome;
    });
}

void HubDesk::makeLibrary(const QString &host, const QString &name) {
    askSetup(u"libraries"_s, host, {{"request", "library-make"}, {"name", name.trimmed()}},
             tr("The hub at %1 keeps the new library %2. Sync a library of this computer with it to fill it.").arg(host, name.trimmed()));
}

void HubDesk::keepLibrary(const QString &host, const QString &name, bool keep) {
    askSetup(u"libraries"_s, host, {{"request", "library-keep"}, {"name", name}, {"keep", keep}},
             keep ? tr("The hub at %1 keeps the library %2 again.").arg(host, name)
                  : tr("The hub at %1 keeps the library %2 no more; its folder is there as it was.").arg(host, name));
}

void HubDesk::setWork(const QString &host, const QVariantMap &change) {
    QJsonObject request = QJsonObject::fromVariantMap(change);
    request.insert("request"_L1, u"work-set"_s);
    askSetup(u"worksetup"_s, host, request, tr("The hub at %1 works as chosen now.").arg(host),
             [](const QJsonObject &answer, QVariantMap &state) {
                 if (answer.contains("applied"_L1) && !answer.value("applied"_L1).toBool())
                     state.insert(u"workConfirm"_s, answer.value("confirm"_L1).toObject().toVariantMap());
             });
}

void HubDesk::leaveWorkConfirm(const QString &host) {
    if (m_states[host].remove(u"workConfirm"_s))
        emit changed();
}

void HubDesk::setUpBackups(const QString &host) {
    askSetup(u"backups"_s, host, {{"request", "backup-setup"}},
             tr("The hub at %1 takes a snapshot of its libraries every night.").arg(host));
}

void HubDesk::addDestination(const QString &host, const QString &name, const QString &location, const QVariantMap &credentials) {
    askSetup(u"backups"_s, host,
             {{"request", "destination-add"},
              {"name", name.trimmed()},
              {"location", location.trimmed()},
              {"credentials", QJsonObject::fromVariantMap(credentials)}},
             tr("The hub at %1 copies its snapshots to %2 every night.").arg(host, name.trimmed()));
}

void HubDesk::removeDestination(const QString &host, const QString &name) {
    askSetup(u"backups"_s, host, {{"request", "destination-remove"}, {"name", name}},
             tr("The hub at %1 copies its snapshots to %2 no more. What is kept there stays.").arg(host, name));
}

void HubDesk::setBackupHour(const QString &host, int hour) {
    askSetup(u"backups"_s, host, {{"request", "backup-hour"}, {"hour", hour}},
             tr("The hub at %1 takes its nightly snapshot at %2:00 from now on.").arg(host).arg(hour));
}

void HubDesk::forgetRecoveryKey() {
    if (m_recoveryKey.isEmpty())
        return;
    m_recoveryKey.clear();
    emit changed();
}

void HubDesk::listSnapshots(const QString &host, const QString &library) {
    askSetup(u"snapshots"_s, host, {{"request", "backup-snapshots"}, {"library", library}}, {},
             [library](const QJsonObject &answer, QVariantMap &state) {
                 state.insert(u"backupSnapshots"_s, QVariantMap{{u"library"_s, library},
                                                                {u"snapshots"_s, answer.value("snapshots"_L1).toArray().toVariantList()}});
             });
}

void HubDesk::compareSnapshot(const QString &host, const QString &library, const QString &snapshot) {
    const QVariant listed = m_states.value(host).value(u"backupSnapshots"_s);
    askSetup(u"snapshots"_s, host, {{"request", "backup-diff"}, {"library", library}, {"from", snapshot}}, {},
             [library, snapshot, listed](const QJsonObject &answer, QVariantMap &state) {
                 state.insert(u"backupSnapshots"_s, listed);
                 const QJsonObject books = answer.value("books"_L1).toObject();
                 state.insert(u"backupDiff"_s, QVariantMap{{u"library"_s, library},
                                                           {u"snapshot"_s, snapshot},
                                                           {u"books"_s, books.value("changed"_L1).toArray().toVariantList()}});
             });
}

void HubDesk::restoreBook(const QString &host, const QVariantMap &asked) {
    QJsonObject request = QJsonObject::fromVariantMap(asked);
    request.insert("request"_L1, u"backup-restore"_s);
    // Asked only once the page asked the person, and they said yes.
    request.insert("confirmed"_L1, true);
    askSetup(u"restore"_s, host, request, tr("Put back on the hub at %1. Its moment snapshot from just before undoes it.").arg(host));
}
