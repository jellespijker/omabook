// Forgetting the hub's own snapshots from the owner's computer (#438, ADR
// 0025, ADR 0013): asked over the hub session as `snapshots-forget`, a dry
// run unless it says otherwise, and carried out by the hub's daemon, its one
// writer; only the owner's linked computers may ask; a second disk not there
// keeps what was to go there as an unfinished forget, said in the hub report
// until the hub's nightly run finishes it.
//
// Everything is in temporary folders: a hub's keeper of one library, its
// snapshots with the real restic, a second disk (a folder, moved away to be
// absent), its computers' keys and an observer, the session's pipe and the
// daemon's requests in this process.

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>
#include <span>

#include "bookmeta.h"
#include "crypto.h"
#include "fixtures.h"
#include "hubcomputers.h"
#include "hubkeeper.h"
#include "hubplace.h"
#include "hubreport.h"
#include "hubrequests.h"
#include "hubsession.h"
#include "hubsnapshotforget.h"
#include "hubsnapshots.h"
#include "library.h"
#include "oldsnapshots.h"
#include "person.h"
#include "restic.h"
#include "snapshotdestinations.h"
#include "snapshothealth.h"
#include "snapshots.h"
#include "spaces.h"
#include "sshkey.h"

using Fixtures::whyNot;
using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QByteArray compact(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

[[nodiscard]] std::expected<QJsonObject, Failure> addOne(Library &library) {
    BookMeta meta;
    meta.title = u"Synced in"_s;
    return QJsonObject{{u"id"_s, library.addEntry(meta, true).id}};
}

// A hub keeping the library "home", its snapshots set up, and the laptop, the owner's, linked.
struct Hub {
    QTemporaryDir dir;
    HubPlace place{{.state = dir.filePath(u"state/omabook-hub"_s), .runtime = dir.filePath(u"runtime"_s), .credentials = {}}};
    SnapshotContents contents{.settingsFile = dir.filePath(u"config.json"_s), .pluginsFolder = dir.filePath(u"plugins"_s)};
    Snapshots snapshots{SnapshotPlace::ofHub(place), contents};
    HubKeeper keeper{dir.filePath(u"libraries"_s)};
    HubRequests requests = HubRequests::usual();
    HubComputers computers{dir.filePath(u"state"_s), dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s}};
    QString laptop;
    int relayed = 0;

    [[nodiscard]] QString start() {
        {
            Library home(dir.filePath(u"libraries/home"_s));
            BookMeta meta;
            meta.title = u"Kept at home"_s;
            if (!home.open() || home.addEntry(meta, true).id <= 0)
                return u"no library made"_s;
        }
        Snapshots made{SnapshotPlace::ofHub(place), contents};
        if (const auto key = made.setUp(dir.filePath(u"repository"_s)); !key)
            return whyNot(key);
        snapshots = Snapshots(SnapshotPlace::ofHub(place), contents);
        keeper.before(HubSnapshots::before(snapshots));
        HubSnapshotForget::addTo(requests, snapshots);
        if (const auto opened = keeper.open(); !opened)
            return whyNot(opened);
        return link();
    }

    [[nodiscard]] QString link() {
        const auto person = Person::generate();
        if (!person)
            return person.error();
        const auto key = SshKey::generate(dir.filePath(u"keys/laptop"_s), u"laptop"_s);
        if (!key)
            return whyNot(key);
        const QString line = SshKey::line(*key);
        const Person::Signature signature = person->sign(Crypto::bytes(HubComputers::linkMessage(u"laptop"_s, line)));
        const auto linked = computers.link({.name = u"laptop"_s,
                                            .key = line,
                                            .identity = person->id(),
                                            .signature = QString::fromLatin1(Crypto::toByteArray(signature).toBase64(
                                                QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))});
        if (!linked)
            return whyNot(linked);
        laptop = linked->fingerprint;
        return {};
    }

    // A moment snapshot of "home" before a sync writes a book more, and its id.
    [[nodiscard]] QString snapshot() {
        const QStringList before = kept();
        if (!keeper.write(u"home"_s, HubKeeper::Moment::Sync, addOne))
            return {};
        const QStringList after = kept();
        return after.size() == before.size() + 1 ? after.last() : QString();
    }

    // The ids of the snapshots the hub keeps, oldest first.
    [[nodiscard]] QStringList kept() const {
        QStringList ids;
        for (const Restic::Snapshot &snapshot : Restic::snapshots(snapshots.place().repository, {}).value_or(QList<Restic::Snapshot>{}))
            ids << snapshot.id;
        return ids;
    }

    [[nodiscard]] SnapshotDestinations destinations() const { return SnapshotDestinations(SnapshotPlace::ofHub(place)); }

    // The number of snapshots the destination `name` keeps; -1 when it can't be read.
    [[nodiscard]] qsizetype keptAt(const QString &name) const {
        const auto repository = destinations().reach(name);
        if (!repository)
            return -1;
        return Restic::snapshots(*repository, {}).transform([](const QList<Restic::Snapshot> &held) { return held.size(); }).value_or(-1);
    }

    // What the session of the key `fingerprint` is answered, as the daemon answers it.
    [[nodiscard]] QJsonObject askAs(const QString &fingerprint, const QJsonObject &request) {
        HubSession session(computers, fingerprint, [this](const QByteArray &line) {
            ++relayed;
            return requests.answerLine(line, keeper).trimmed();
        });
        const QJsonObject greeted = QJsonDocument::fromJson(session.answer(compact(HubSession::hello()))).object();
        if (session.over())
            return greeted;
        return QJsonDocument::fromJson(session.answer(compact(request))).object();
    }
    [[nodiscard]] QJsonObject ask(const QJsonObject &request) { return askAs(laptop, request); }
};

[[nodiscard]] QJsonObject forgetting(const QStringList &ids, bool dryRun) {
    return {{"request", "snapshots-forget"}, {"snapshots", QJsonArray::fromStringList(ids)}, {"dry_run", dryRun}};
}

[[nodiscard]] QStringList placesOf(const QJsonObject &answer) {
    QStringList places;
    for (const QJsonValue &place : answer.value("places"_L1).toArray())
        places << place.toObject().value("place"_L1).toString();
    return places;
}

[[nodiscard]] QStringList idsAt(const QJsonObject &answer, const QString &place) {
    QStringList ids;
    for (const QJsonValue &at : answer.value("places"_L1).toArray())
        if (at.toObject().value("place"_L1).toString() == place)
            for (const QJsonValue &snapshot : at.toObject().value("snapshots"_L1).toArray())
                ids << snapshot.toObject().value("id"_L1).toString();
    return ids;
}

} // namespace

class HubSnapshotForgetTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(!QStandardPaths::findExecutable(u"restic"_s).isEmpty()); }

    // Shown first, nothing gone; then, asked for real, gone from the hub's repository.
    void theOwnersComputerForgetsTheHubsSnapshotAfterADryRun() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString first = hub.snapshot();
        const QString second = hub.snapshot();
        QVERIFY(!first.isEmpty() && !second.isEmpty());

        const QJsonObject dry = hub.ask(forgetting({first.left(8)}, true));
        QVERIFY2(dry.value("ok").toBool(), compact(dry).constData());
        QCOMPARE(dry.value("dry_run").toBool(), true);
        QCOMPARE(placesOf(dry), QStringList{u"here"_s});
        QCOMPARE(idsAt(dry, u"here"_s), QStringList{first});
        QCOMPARE(hub.kept(), (QStringList{first, second}));
        // Not saying is a dry run too.
        QCOMPARE(hub.ask({{"request", "snapshots-forget"}, {"snapshots", QJsonArray{first.left(8)}}}).value("dry_run").toBool(), true);
        QCOMPARE(hub.kept(), (QStringList{first, second}));

        const QJsonObject done = hub.ask(forgetting({first.left(8)}, false));
        QVERIFY2(done.value("ok").toBool(), compact(done).constData());
        QCOMPARE(done.value("dry_run").toBool(), false);
        QCOMPARE(done.value("forgotten").toArray(), QJsonArray{u"here"_s});
        QCOMPARE(done.value("not_reached").toArray(), QJsonArray());
        QCOMPARE(hub.kept(), QStringList{second});
    }

    // The library "home" is the hub's: its newest stays, and an id that names none is refused.
    void theHubsLibraryInUseKeepsItsNewest() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString only = hub.snapshot();
        QVERIFY(!only.isEmpty());
        for (const bool dryRun : {true, false}) {
            const QJsonObject newest = hub.ask(forgetting({only.left(8)}, dryRun));
            QVERIFY2(!newest.value("ok").toBool(), compact(newest).constData());
            QCOMPARE(newest.value("error").toString(), Failure(Failure::Code::SnapshotNewestInUse, {only.left(8)}).english());
        }
        const QJsonObject unknown = hub.ask(forgetting({u"0000zzzz"_s}, false));
        QCOMPARE(unknown.value("error").toString(), Failure(Failure::Code::SnapshotForgetUnknown, {u"0000zzzz"_s}).english());
        QCOMPARE(hub.kept(), QStringList{only});
    }

    // A library of one of the person's computers that the hub's library is
    // paired with is in use too, known by the device its snapshots carry (#436):
    // its newest stays, here as on the computer.
    void theNewestOfALibraryOfAComputerPairedWithTheHubStays() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString device = QUuid::createUuid().toString(QUuid::Id128);
        QVERIFY(OldSnapshots::take(hub.snapshots.place().repository, hub.dir.filePath(u"laptop library"_s),
                                   u"library:0000aaaa0000aaaa,device:"_s + device, 2, 1));
        QCOMPARE(hub.kept().size(), 2);
        const QString newest = hub.kept().last();
        const QJsonObject unpaired = hub.ask(forgetting({newest.left(8)}, true));
        QVERIFY2(unpaired.value("ok").toBool(), compact(unpaired).constData());

        const QString space = u"personal:"_s + QUuid::createUuid().toString(QUuid::Id128);
        QVERIFY(hub.keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
            Spaces::pair(*libraries.front(), space, device, u"laptop"_s);
            return {};
        }));
        const QJsonObject paired = hub.ask(forgetting({newest.left(8)}, true));
        QVERIFY2(!paired.value("ok").toBool(), compact(paired).constData());
        QCOMPARE(paired.value("error").toString(), Failure(Failure::Code::SnapshotNewestInUse, {newest.left(8)}).english());
        QCOMPARE(hub.kept().size(), 2);
    }

    // A key not linked, and an observer's: no session, so nothing reaches the daemon.
    void onlyTheOwnersLinkedComputersMayAsk() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString first = hub.snapshot();
        const QString second = hub.snapshot();
        const auto key = SshKey::generate(hub.dir.filePath(u"keys/ha"_s), u"ha"_s);
        QVERIFY2(key, qPrintable(whyNot(key)));
        const auto observer = hub.computers.observers().add({.key = SshKey::line(*key), .library = u"home"_s, .titles = false});
        QVERIFY2(observer, qPrintable(whyNot(observer)));
        for (const QString &fingerprint : {u"SHA256:nobody"_s, observer->fingerprint}) {
            const QJsonObject refused = hub.askAs(fingerprint, forgetting({first.left(8)}, false));
            QVERIFY2(!refused.value("ok").toBool(), qPrintable(fingerprint));
            QCOMPARE(refused.value("linked").toBool(true), false);
        }
        QCOMPARE(hub.relayed, 0);
        QCOMPARE(hub.kept(), (QStringList{first, second}));
    }

    // A second disk not there keeps it to do: said in the hub report, by its
    // kind of place alone, until the nightly run finds the disk back.
    void aDiskNotThereIsFinishedByTheHubsNightlyRunAndSaidInTheReportTillThen() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString usb = hub.dir.filePath(u"usb"_s);
        const auto added = hub.destinations().add({.name = u"usb"_s, .location = usb, .credentials = {}}, {});
        QVERIFY2(added, qPrintable(whyNot(added)));
        const QString first = hub.snapshot();
        const QString second = hub.snapshot();
        QVERIFY(hub.destinations().copyAll(QDateTime::currentDateTime()).failed.isEmpty());
        QCOMPARE(hub.keptAt(u"usb"_s), 2);
        QVERIFY(QDir().rename(usb, usb + u"-away"_s)); // unplugged

        const QJsonObject done = hub.ask(forgetting({first.left(8)}, false));
        QVERIFY2(done.value("ok").toBool(), compact(done).constData());
        QCOMPARE(done.value("forgotten").toArray(), QJsonArray{u"here"_s});
        QCOMPARE(done.value("not_reached").toArray().size(), 1);
        QCOMPARE(done.value("not_reached").toArray().first().toObject().value("place").toString(), u"usb"_s);
        QCOMPARE(hub.kept(), QStringList{second});

        const SnapshotHealth health(hub.snapshots);
        const auto observer = hub.computers.observers().add(
            {.key = SshKey::line(*SshKey::generate(hub.dir.filePath(u"keys/ha"_s), u"ha"_s)), .library = u"home"_s, .titles = false});
        QVERIFY2(observer, qPrintable(whyNot(observer)));
        const auto backups = [&] {
            // Made anew each time, so nothing is cached.
            HubReport report({.observers = hub.computers.observers(), .work = [] { return HubWork::Standing{}; }, .health = health});
            const auto answered = report.answer({{"observer", observer->fingerprint}}, hub.keeper);
            return answered ? answered->value("report").toObject().value("backups").toObject() : QJsonObject{};
        };
        QCOMPARE(backups().value("unfinished_forgets").toArray(), (QJsonArray{QJsonObject{{"medium", "disk"}, {"snapshots", 1}}}));
        QVERIFY(!compact(backups()).contains("usb"));
        // The owner's computers see them by place, as `hub status` says them (#438): the hub's `snapshots` answer.
        const QJsonArray unfinished = health.json({}).value("unfinished_forgets").toArray();
        QCOMPARE(unfinished.size(), 1);
        QCOMPARE(unfinished.first().toObject().value("place").toString(), u"usb"_s);
        QCOMPARE(unfinished.first().toObject().value("snapshots").toArray().size(), 1);

        QVERIFY(QDir().rename(usb + u"-away"_s, usb)); // back
        const auto night = HubSnapshots::nightly(hub.snapshots)(hub.keeper);
        QVERIFY2(night, qPrintable(whyNot(night)));
        QCOMPARE(hub.keptAt(u"usb"_s), 1);
        QCOMPARE(backups().value("unfinished_forgets").toArray(), QJsonArray());
    }
};

QTEST_GUILESS_MAIN(HubSnapshotForgetTests)
#include "hubsnapshotforget_tests.moc"
