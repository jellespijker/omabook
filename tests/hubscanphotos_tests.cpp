// The photos of a scan through a hub (#416): what a sync between two
// computers carries of a scan's photos beside the log (ScanPhotoSync, #401),
// a hub sync carries too, as it carries the plugins' files (#212): the hub
// keeps them in its library's folder, beside the scans the log brought it,
// and gives them, and takes them, only in a sync of one of its own
// computers. A scan is never removed (it is closed and kept), so neither is
// a photo of one: nothing here goes from the hub.
//
// Everything here is in temporary folders: two computers, and a hub with its
// keeper, its computers' keys and the session's pipe, all in this process
// (as in hubpluginfiles_tests).

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>
#include <expected>
#include <memory>
#include <span>
#include <vector>

#include "crypto.h"
#include "failure.h"
#include "fixtures.h"
#include "hubcomputers.h"
#include "hubkeeper.h"
#include "hubobservers.h"
#include "hubremote.h"
#include "hubrequests.h"
#include "hubsession.h"
#include "hubsync.h"
#include "hubsyncsteps.h"
#include "library.h"
#include "person.h"
#include "scanphoto.h"
#include "scans.h"
#include "spaces.h"
#include "sshkey.h"
#include "sync.h"

using Fixtures::whyNot;
using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] QByteArray compact(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

[[nodiscard]] QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A person's computer: a library of its own.
struct Computer {
    QTemporaryDir dir;
    Library library{dir.filePath(u"library"_s)};

    Computer() { QVERIFY(library.open()); }

    // A scan of two photos of nothing much, as the camera gave them.
    [[nodiscard]] Scans::Scan scan() {
        std::vector<ScanPhoto> photos;
        for (const int width : {400, 600}) {
            const QString file = dir.filePath(u"shelf-%1.png"_s.arg(width));
            if (!Fixtures::write(file, Fixtures::picture(width, 300, Qt::darkCyan)))
                return {};
            photos.push_back(*ScanPhoto::admit(file));
        }
        return Scans::start(library, photos).value_or(Scans::Scan{});
    }

    // The files of its scans' photos, each scan's in their order.
    [[nodiscard]] QStringList photos() const {
        QStringList files;
        for (const Scans::Scan &scan : Scans::all(library))
            for (const Scans::Photo &photo : scan.photos)
                files << photo.file;
        return files;
    }
};

// A hub with its keeper of one library ("home"), its requests with the sync
// among them, and its computers, laptop and desktop, linked by their keys.
struct Hub {
    QTemporaryDir dir;
    HubSync sync{dir.filePath(u"scratch"_s)};
    HubKeeper keeper{dir.filePath(u"libraries"_s)};
    HubRequests requests = HubRequests::usual();
    HubComputers computers{dir.filePath(u"state"_s), dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s}};
    QHash<QString, QString> fingerprints;

    [[nodiscard]] QString start() {
        QDir().mkpath(dir.filePath(u"scratch"_s));
        if (Library made(dir.filePath(u"libraries/home"_s)); !made.open())
            return u"no library made"_s;
        sync.addTo(requests);
        if (const auto opened = keeper.open(); !opened)
            return whyNot(opened);
        const auto person = Person::generate();
        if (!person)
            return person.error();
        for (const QString &name : {u"laptop"_s, u"desktop"_s}) {
            const auto key = SshKey::generate(dir.filePath(name), name);
            if (!key)
                return whyNot(key);
            const QString line = SshKey::line(*key);
            const Person::Signature signature = person->sign(Crypto::bytes(HubComputers::linkMessage(name, line)));
            const auto linked = computers.link({.name = name,
                                                .key = line,
                                                .identity = person->id(),
                                                .signature = QString::fromLatin1(Crypto::toByteArray(signature).toBase64(
                                                    QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))});
            if (!linked)
                return whyNot(linked);
            fingerprints.insert(name, linked->fingerprint);
        }
        return {};
    }

    [[nodiscard]] std::unique_ptr<HubSession> session(const QString &fingerprint) {
        auto opened = std::make_unique<HubSession>(
            computers, fingerprint, [this](const QByteArray &request) { return requests.answerLine(request, keeper).trimmed(); });
        std::ignore = opened->answer(compact(HubSession::hello()));
        return opened;
    }

    [[nodiscard]] SyncSummary syncWith(const QString &name, Computer &computer, SyncOptions options = {}) {
        const auto opened = session(fingerprints.value(name));
        return HubRemote::sync(computer.library, u"hub"_s, [&opened](const QByteArray &line) { return opened->answer(line); }, {}, options);
    }

    // What `omabook <arguments>` answers on the hub's library in a sync of the library of `device`.
    [[nodiscard]] std::expected<QJsonValue, Failure> step(const QStringList &arguments, const QString &device, bool dryRun = false) {
        std::expected<QJsonValue, Failure> answer = std::unexpected(Failure::said(u"no library"_s));
        std::ignore = keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
            const HubSyncSteps::Visit visit{
                .resolve = [this](const QString &named) -> std::expected<QString, Failure> { return dir.filePath(named); },
                .dryRun = dryRun,
                .device = device};
            answer = HubSyncSteps::run(*libraries.front(), arguments, visit);
            return {};
        });
        return answer;
    }

    // The files of the photos of the scans its library keeps.
    [[nodiscard]] QStringList photos() {
        QStringList files;
        std::ignore = keeper.whole([&](std::span<Library *const> libraries) -> std::expected<void, Failure> {
            for (const Scans::Scan &scan : Scans::all(*libraries.front()))
                for (const Scans::Photo &photo : scan.photos)
                    files << photo.file;
            return {};
        });
        return files;
    }
};

// A sync that pairs the library with the hub's (#214): another computer's, the first time.
[[nodiscard]] SyncOptions pairing() {
    SyncOptions options;
    options.pair = true;
    return options;
}

[[nodiscard]] bool clean(const SyncSummary &summary) {
    if (!summary.error.isEmpty() || !summary.problems.isEmpty())
        qWarning().noquote() << summary.error << summary.problems.join(u'\n');
    return summary.error.isEmpty() && summary.problems.isEmpty();
}

[[nodiscard]] QJsonObject asked(HubSession &session, const QJsonObject &request) {
    return QJsonDocument::fromJson(session.answer(compact(request))).object();
}

[[nodiscard]] QJsonObject fetchOf(const QJsonValue &visit, const QString &file) {
    return {{"request", "sync"}, {"visit", visit}, {"step", "fetch"}, {"file", file}, {"at", 0}};
}

} // namespace

class HubScanPhotosTests : public QObject {
    Q_OBJECT

private slots:
    // A scan made on the laptop reaches the desktop, which syncs only through
    // the hub, with its photos: the hub keeps them in its library's folder and
    // gives them on, and a sync after that carries none of them again.
    void aScansPhotosReachAComputerThatSyncsOnlyThroughTheHub() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        Computer laptop;
        Computer desktop;
        QCOMPARE(laptop.scan().photos.size(), 2);

        const SyncSummary sent = hub.syncWith(u"laptop"_s, laptop);
        QVERIFY(clean(sent));
        QCOMPARE(sent.scanPhotosSent, 2);
        const QStringList kept = hub.photos();
        QCOMPARE(kept.size(), 2);
        const QString library = QFileInfo(hub.dir.filePath(u"libraries/home"_s)).canonicalFilePath();
        for (qsizetype photo = 0; photo < kept.size(); ++photo) {
            QVERIFY2(QFileInfo(kept.at(photo)).canonicalFilePath().startsWith(library + u'/'), qPrintable(kept.at(photo)));
            QCOMPARE(contents(kept.at(photo)), contents(laptop.photos().at(photo)));
        }

        const SyncSummary taken = hub.syncWith(u"desktop"_s, desktop, pairing());
        QVERIFY(clean(taken));
        QCOMPARE(taken.scanPhotosTaken, 2);
        QCOMPARE(desktop.photos().size(), 2);
        for (qsizetype photo = 0; photo < 2; ++photo) {
            QVERIFY(!contents(laptop.photos().at(photo)).isEmpty());
            QCOMPARE(contents(desktop.photos().at(photo)), contents(laptop.photos().at(photo)));
        }

        // Once: a sync after it carries nothing, either way, from either computer.
        for (const QString &name : {u"desktop"_s, u"laptop"_s}) {
            const SyncSummary again = hub.syncWith(name, name == u"desktop"_s ? desktop : laptop);
            QVERIFY(clean(again));
            QCOMPARE(again.scanPhotosTaken + again.scanPhotosSent, 0);
        }

        // A scan made on the desktop goes back to the laptop the same way.
        QCOMPARE(desktop.scan().photos.size(), 2);
        QVERIFY(clean(hub.syncWith(u"desktop"_s, desktop)));
        const SyncSummary back = hub.syncWith(u"laptop"_s, laptop);
        QVERIFY(clean(back));
        QCOMPARE(back.scanPhotosTaken, 2);
        QCOMPARE(laptop.photos().size(), 4);
        for (const QString &file : laptop.photos())
            QVERIFY2(!contents(file).isEmpty(), qPrintable(file));
    }

    // The hub gives a scan's photos, and takes them, in a sync of one of its
    // own computers alone: a library it was never paired with is refused them,
    // and an observer's key opens no session to ask with.
    void theHubKeepsThemForOnesOwnComputersAlone() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        Computer laptop;
        QCOMPARE(laptop.scan().photos.size(), 2);
        QVERIFY(clean(hub.syncWith(u"laptop"_s, laptop)));
        const QString kept = hub.photos().value(0);
        QVERIFY(QFileInfo::exists(kept));

        // The laptop's library asks, and is answered.
        const auto own = hub.step({u"sync"_s, u"--scan-photos"_s}, Spaces::deviceId(laptop.library));
        QVERIFY2(own, qPrintable(whyNot(own)));
        QCOMPARE(own->toObject().value("held").toObject().size(), 2);
        // A library that is none of the hub library's own is told nothing and gives nothing.
        const QString stranger = QUuid::createUuid().toString(QUuid::Id128);
        for (const QStringList &arguments :
             {QStringList{u"sync"_s, u"--scan-photos"_s}, QStringList{u"sync"_s, u"--take-scan-photos"_s, u"f1/given.json"_s}}) {
            const auto refused = hub.step(arguments, stranger);
            QVERIFY(!refused);
            QCOMPARE(refused.error().code(), Failure::Code::HubSyncNotYours);
            QVERIFY(!hub.step(arguments, {}));
        }
        // And a dry run takes none, even from one's own.
        const auto dry = hub.step({u"sync"_s, u"--take-scan-photos"_s, u"f1/given.json"_s}, Spaces::deviceId(laptop.library), true);
        QVERIFY(!dry);
        QCOMPARE(dry.error().code(), Failure::Code::HubSyncDryRun);

        // The desktop's library, never synced yet, is none of the hub library's own (#214): its sync
        // is refused as it begins, and with no visit no photo is fetched; nor is it, from a visit
        // begun with another device than one of the library's own.
        Computer desktop;
        const SyncSummary refused = hub.syncWith(u"desktop"_s, desktop);
        QVERIFY2(refused.error.contains(u"--pair"_s), qPrintable(refused.error));
        QCOMPARE(refused.scanPhotosTaken + refused.scanPhotosSent, 0);
        QVERIFY(desktop.photos().isEmpty());
        const auto session = hub.session(hub.fingerprints.value(u"desktop"_s));
        const QJsonObject begun = asked(*session, {{"request", "sync"},
                                                   {"step", "begin"},
                                                   {"format", desktop.library.formatVersion()},
                                                   {"device", Spaces::deviceId(desktop.library)}});
        QVERIFY(!begun.value("ok").toBool());
        QVERIFY(!asked(*session, fetchOf(begun.value("visit"), kept)).value("ok").toBool());
        // The laptop's visit is given it.
        const QJsonObject laptops = asked(*session, {{"request", "sync"},
                                                     {"step", "begin"},
                                                     {"format", laptop.library.formatVersion()},
                                                     {"device", Spaces::deviceId(laptop.library)}});
        QVERIFY2(laptops.value("ok").toBool(), qPrintable(QString::fromUtf8(compact(laptops))));
        QVERIFY(asked(*session, fetchOf(laptops.value("visit"), kept)).value("ok").toBool());

        // An observer of the library is told its report alone: its key opens no session.
        const auto key = SshKey::generate(hub.dir.filePath(u"watcher"_s), u"watcher"_s);
        QVERIFY2(key, qPrintable(whyNot(key)));
        HubObservers observers = hub.computers.observers();
        const auto observer = observers.add({.key = SshKey::line(*key), .library = u"home"_s});
        QVERIFY2(observer, qPrintable(whyNot(observer)));
        const auto watching = hub.session(observer->fingerprint);
        QVERIFY(watching->over());
        QVERIFY(
            !asked(*watching, {{"request", "sync"}, {"step", "begin"}, {"format", laptop.library.formatVersion()}}).value("ok").toBool());
    }
};

QTEST_GUILESS_MAIN(HubScanPhotosTests)
#include "hubscanphotos_tests.moc"
