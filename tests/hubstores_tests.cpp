// The stores a keeping hub holds for the person's computers (#439, ADR 0025):
// each a restic repository another computer or hub sent its snapshots to
// (HubStore, #196), listed with its size and when it was last written, and
// removed whole, one at a time, by the owner from their own computers only,
// after a dry run. Nothing removes one by itself: unlinking its computer
// leaves it.
//
// The hub's session is in this process (HubSession); the command line runs
// this build's omabook against a stand-in for the hub's sshd (hubreal.h).
// Nothing here touches the person's own ~/.ssh.

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "fixtures.h"
#include "hubcomputers.h"
#include "hubobservers.h"
#include "hubreal.h"
#include "hubrequests.h"
#include "hubsession.h"
#include "hubstore.h"
#include "person.h"
#include "sshkey.h"

using namespace HubReal;
using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QJsonObject object(const QByteArray &line) { return QJsonDocument::fromJson(line).object(); }

// A hub with the owner's laptop and desktop linked, and the stores it keeps.
struct Hub {
    QTemporaryDir dir;
    QString state = dir.filePath(u"state"_s);
    QString stores = HubStore::in(state);
    HubComputers computers{state, dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s}};
    std::expected<Person, QString> person = Person::generate();
    QString laptop, desktop; // their keys' fingerprints

    [[nodiscard]] QString link(const QString &name) {
        const auto key = SshKey::generate(dir.filePath(name), name);
        if (!key || !person)
            return {};
        const auto linked = computers.link(asking(name, SshKey::line(*key), *person));
        return linked ? linked->fingerprint : QString();
    }

    [[nodiscard]] bool linkBoth() {
        laptop = link(u"laptop"_s);
        desktop = link(u"desktop"_s);
        return !laptop.isEmpty() && !desktop.isEmpty();
    }

    // A store for `computer` called `name`, as restic leaves one: its config, and a data file of `bytes`.
    [[nodiscard]] bool keep(const QString &computer, const QString &name, qsizetype bytes) const {
        const QString root = stores + u'/' + computer + u'/' + name;
        return QDir().mkpath(root + u"/data/ab"_s) && Fixtures::write(root + u"/config"_s, QByteArray(10, 'c'))
               && Fixtures::write(root + u"/data/ab/ab"_s + QString(62, u'0'), QByteArray(bytes, 'd'));
    }

    [[nodiscard]] bool has(const QString &computer, const QString &name) const {
        return QFileInfo::exists(stores + u'/' + computer + u'/' + name);
    }
};

// A session of the computer whose key is `fingerprint`, its hello said.
struct Session {
    HubSession session;
    QJsonObject greeted;

    Session(const Hub &hub, const QString &fingerprint)
        : session(
              hub.computers, fingerprint, [](const QByteArray &) { return QByteArray(); }, hub.stores),
          greeted(object(session.answer(hello.trimmed()))) {}

    [[nodiscard]] QJsonObject ask(const QJsonObject &request) {
        return object(session.answer(QJsonDocument(request).toJson(QJsonDocument::Compact)));
    }
};

[[nodiscard]] QJsonObject storeOf(const QJsonArray &stores, const QString &computer, const QString &name) {
    for (const auto &store : stores)
        if (store["computer"_L1].toString() == computer && store["name"_L1].toString() == name)
            return store.toObject();
    return {};
}

} // namespace

class HubStoresTests : public QObject {
    Q_OBJECT

private slots:
    void theOwnersSessionListsEachStoreWithItsSizeAndLastWrite() {
        Hub hub;
        QVERIFY(hub.linkBoth());
        QVERIFY(hub.keep(u"laptop"_s, u"home"_s, 1000));
        QVERIFY(hub.keep(u"desktop"_s, u"home"_s, 50));
        QVERIFY(hub.keep(u"desktop"_s, u"work"_s, 5));
        Session laptop(hub, hub.laptop);
        QVERIFY(laptop.greeted.value("ok").toBool());
        QVERIFY(laptop.greeted.value("requests").toArray().contains(u"stores"_s));
        QVERIFY(laptop.greeted.value("requests").toArray().contains(u"store-remove"_s));

        const QJsonObject listed = laptop.ask({{"request", "stores"}});
        QVERIFY2(listed.value("ok").toBool(), qPrintable(QString::fromUtf8(QJsonDocument(listed).toJson())));
        const QJsonArray stores = listed.value("stores").toArray();
        QCOMPARE(stores.size(), 3);
        const QJsonObject home = storeOf(stores, u"laptop"_s, u"home"_s);
        QCOMPARE(home.value("size").toInteger(), 1010); // its config and its data file
        QCOMPARE(storeOf(stores, u"desktop"_s, u"work"_s).value("size").toInteger(), 15);
        const QDateTime written = QDateTime::fromString(home.value("written").toString(), Qt::ISODate);
        QVERIFY(written.isValid());
        QVERIFY(qAbs(written.secsTo(QDateTime::currentDateTimeUtc())) < 60);
    }

    void aHubThatKeepsNoneListsNone() {
        Hub hub;
        QVERIFY(hub.linkBoth());
        Session laptop(hub, hub.laptop);
        const QJsonObject listed = laptop.ask({{"request", "stores"}});
        QVERIFY(listed.value("ok").toBool());
        QCOMPARE(listed.value("stores").toArray(), QJsonArray());
    }

    void oneStoreIsRemovedWholeAndTheOthersStay() {
        Hub hub;
        QVERIFY(hub.linkBoth());
        QVERIFY(hub.keep(u"desktop"_s, u"home"_s, 50));
        QVERIFY(hub.keep(u"desktop"_s, u"work"_s, 5));
        QVERIFY(hub.keep(u"laptop"_s, u"home"_s, 5));
        // Another computer's store, removed from the laptop: the owner's own.
        Session laptop(hub, hub.laptop);
        const QJsonObject removed = laptop.ask({{"request", "store-remove"}, {"computer", "desktop"}, {"name", "home"}});
        QVERIFY2(removed.value("ok").toBool(), qPrintable(QString::fromUtf8(QJsonDocument(removed).toJson())));
        QCOMPARE(removed.value("store").toObject().value("size").toInteger(), 60);
        QVERIFY(!hub.has(u"desktop"_s, u"home"_s));
        QVERIFY(hub.has(u"desktop"_s, u"work"_s));
        QVERIFY(hub.has(u"laptop"_s, u"home"_s));
        // Asked again, there is none to remove.
        QVERIFY(!laptop.ask({{"request", "store-remove"}, {"computer", "desktop"}, {"name", "home"}}).value("ok").toBool());
        QCOMPARE(laptop.ask({{"request", "stores"}}).value("stores").toArray().size(), 2);
    }

    // A store is named, never a path: nothing outside the stores is reached.
    void onlyAStoreIsRemoved_data() {
        QTest::addColumn<QString>("computer");
        QTest::addColumn<QString>("name");
        QTest::newRow("up from the name") << u"desktop"_s << u".."_s;
        QTest::newRow("up from the computer") << u".."_s << u"stores"_s;
        QTest::newRow("a path for a name") << u"desktop"_s << u"home/data"_s;
        QTest::newRow("no name") << u"desktop"_s << QString();
        QTest::newRow("no computer") << QString() << u"home"_s;
        QTest::newRow("none there") << u"desktop"_s << u"elsewhere"_s;
    }
    void onlyAStoreIsRemoved() {
        QFETCH(QString, computer);
        QFETCH(QString, name);
        Hub hub;
        QVERIFY(hub.linkBoth());
        QVERIFY(hub.keep(u"desktop"_s, u"home"_s, 5));
        Session laptop(hub, hub.laptop);
        QVERIFY(!laptop.ask({{"request", "store-remove"}, {"computer", computer}, {"name", name}}).value("ok").toBool());
        QVERIFY(hub.has(u"desktop"_s, u"home"_s));
        QVERIFY(QFileInfo::exists(hub.state + u"/computers.json"_s));
    }

    // Unlinking, or forgetting, a computer takes its key away and leaves what the hub keeps for it.
    void unlinkingAComputerLeavesItsStore() {
        Hub hub;
        QVERIFY(hub.linkBoth());
        QVERIFY(hub.keep(u"desktop"_s, u"home"_s, 5));
        QVERIFY(hub.keep(u"laptop"_s, u"home"_s, 5));
        Session laptop(hub, hub.laptop);
        QVERIFY(laptop.ask({{"request", "forget"}, {"name", "desktop"}}).value("ok").toBool());
        QVERIFY(hub.has(u"desktop"_s, u"home"_s));
        // Still listed, for the owner to remove when they choose.
        QVERIFY(!storeOf(laptop.ask({{"request", "stores"}}).value("stores").toArray(), u"desktop"_s, u"home"_s).isEmpty());
        QVERIFY(laptop.ask({{"request", "unlink"}}).value("ok").toBool());
        QVERIFY(hub.has(u"laptop"_s, u"home"_s));
    }

    // Only the owner's linked computers: not another person's, nor a key the hub doesn't know, nor an observer's.
    void noOneButTheOwnersComputersListsOrRemoves() {
        Hub hub;
        QVERIFY(hub.linkBoth());
        QVERIFY(hub.keep(u"desktop"_s, u"home"_s, 5));
        const auto observerKey = SshKey::generate(hub.dir.filePath(u"observer"_s), u"observer"_s);
        QVERIFY(observerKey);
        HubObservers observers = hub.computers.observers();
        QVERIFY(observers.add({.key = SshKey::line(*observerKey), .library = u"home"_s, .titles = false}));
        for (const QString &fingerprint : {u"SHA256:unknown"_s, SshKey::fingerprint(*observerKey)}) {
            Session stranger(hub, fingerprint);
            QVERIFY(!stranger.greeted.value("ok").toBool());
            QVERIFY(!stranger.ask({{"request", "stores"}}).value("ok").toBool());
            QVERIFY(!stranger.ask({{"request", "store-remove"}, {"computer", "desktop"}, {"name", "home"}}).value("ok").toBool());
            QVERIFY(hub.has(u"desktop"_s, u"home"_s));
        }
        // A session open before its computer stopped being the owner's: each request is checked again.
        Session laptop(hub, hub.laptop);
        QVERIFY(laptop.greeted.value("ok").toBool());
        QFile record(hub.state + u"/computers.json"_s);
        QVERIFY(record.open(QIODevice::ReadOnly));
        QJsonObject kept = object(record.readAll());
        record.close();
        kept.insert(u"owner"_s, u"p:someone-else"_s);
        kept.remove(u"owner_ids"_s);
        QVERIFY(Fixtures::write(hub.state + u"/computers.json"_s, QJsonDocument(kept).toJson()));
        const QJsonValue notOwner = HubRequests::refusal(Failure(Failure::Code::HubNotOwner)).value("error");
        QCOMPARE(laptop.ask({{"request", "stores"}}).value("error"), notOwner);
        QCOMPARE(laptop.ask({{"request", "store-remove"}, {"computer", "desktop"}, {"name", "home"}}).value("error"), notOwner);
        QVERIFY(hub.has(u"desktop"_s, u"home"_s));
    }

    // From a linked computer, over its key: listed, then removed after a dry run.
    void theCommandListsThenRemovesAfterADryRun() {
        const Computers computers;
        const auto [linked, why] = computers.omabook(u"here"_s, {u"hub"_s, u"add"_s, u"hub"_s, u"--name"_s, u"laptop"_s});
        QVERIFY2(linked == 0, qPrintable(why));
        const QString stores = computers.hubHome() + u"/state/omabook-hub/stores"_s;
        for (const QString &store : {u"/desktop/home"_s, u"/laptop/home"_s}) {
            QVERIFY(QDir().mkpath(stores + store + u"/keys"_s));
            QVERIFY(Fixtures::write(stores + store + u"/config"_s, QByteArray(2048, 'c')));
        }

        const auto [listed, list] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"hub"_s});
        QVERIFY2(listed == 0, qPrintable(list));
        QVERIFY2(list.contains(u"desktop/home"_s) && list.contains(u"laptop/home"_s) && list.contains(u"2.0 KiB"_s), qPrintable(list));
        // As JSON, each with its size and last write; and the one hub this computer is linked to when none is named.
        const auto [json, printed] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"--json"_s});
        QCOMPARE(json, 0);
        const QJsonArray each = QJsonDocument::fromJson(printed.toUtf8()).array();
        QCOMPARE(each.size(), 2);
        QCOMPARE(each.first().toObject().value("size").toInteger(), 2048);
        QVERIFY(QDateTime::fromString(each.first().toObject().value("written").toString(), Qt::ISODate).isValid());

        // A dry run says what would go and removes nothing.
        const auto [dry, would] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"hub"_s, u"--remove"_s, u"desktop/home"_s});
        QVERIFY2(dry == 0 && would.contains(u"--yes"_s) && would.contains(u"desktop/home"_s), qPrintable(would));
        QVERIFY(QFileInfo::exists(stores + u"/desktop/home/config"_s));
        const auto [none, nothing] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"hub"_s, u"--remove"_s, u"desktop/work"_s});
        QVERIFY2(none != 0 && nothing.contains(u"desktop/work"_s), qPrintable(nothing));
        const auto [bad, unnamed] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"--remove"_s, u"desktop"_s, u"--yes"_s});
        QVERIFY2(bad != 0, qPrintable(unnamed));
        QVERIFY(QFileInfo::exists(stores + u"/desktop/home/config"_s));

        const auto [removed, gone] =
            computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"hub"_s, u"--remove"_s, u"desktop/home"_s, u"--yes"_s});
        QVERIFY2(removed == 0 && gone.contains(u"desktop/home"_s), qPrintable(gone));
        QVERIFY(!QFileInfo::exists(stores + u"/desktop/home"_s));
        QVERIFY(QFileInfo::exists(stores + u"/laptop/home/config"_s));
        const auto [again, left] = computers.omabook(u"here"_s, {u"hub"_s, u"stores"_s, u"hub"_s});
        QVERIFY2(again == 0 && !left.contains(u"desktop/home"_s) && left.contains(u"laptop/home"_s), qPrintable(left));
    }
};

QTEST_GUILESS_MAIN(HubStoresTests)
#include "hubstores_tests.moc"
