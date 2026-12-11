// Photos from a phone for a scan, through the hub (#390, story 50 of #369):
// the hub's own page, which a phone's browser opens at an address with a key
// in it that the owner's computer had the hub make. A photo the phone sends
// is let in as every photo is (ScanPhoto: made smaller, written anew, nothing
// of where it was taken) before anything keeps it; the photos sent, one
// request or many, wait together on the hub until the phone says to read
// them, and are then read into one scan by the scan's own pipeline, in the
// hub's library, which the person's computers take in by the normal sync.
// A phone without the key, with a wrong or a revoked one, is turned away, and
// so is what is no picture, or a photo larger than the hub takes.
//
// The hub is in this process, as in hubphones_tests: its keeper, its server
// on this computer only, its session; the phone is the test asking over
// HTTP; and what the scan found is asked, after the laptop's sync, of the
// MCP tools of the real binary, on the laptop's library.

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <memory>
#include <optional>

#include "crypto.h"
#include "ean13.h"
#include "fakedevice.h"
#include "fixtures.h"
#include "hubcomputers.h"
#include "hubdevices.h"
#include "hubkeeper.h"
#include "hubphone.h"
#include "hubplace.h"
#include "hubremote.h"
#include "hubrequests.h"
#include "hubsession.h"
#include "hubsync.h"
#include "library.h"
#include "mcpharness.h"
#include "person.h"
#include "scanpictures.h"
#include "spots.h"
#include "sshkey.h"
#include "sync.h"

using Fixtures::whyNot;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// Two books a catalog knows, and one it does not.
const QString dispossessed = u"9780306406157"_s;
const QString lathe = u"9781416556961"_s;
const QString unknown = u"9791090636071"_s;

[[nodiscard]] QByteArray compact(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

[[nodiscard]] quint16 freePort() {
    QTcpServer probe;
    return probe.listen(QHostAddress::LocalHost, 0) ? probe.serverPort() : 0;
}

// The catalogs as the hub is handed them: the two books, by their ISBN, and nothing for any other.
[[nodiscard]] BookOps::LookUp scripted(const BookMeta &details) {
    BookOps::LookUp answer;
    const auto book = [](const QString &title, const QString &isbn) {
        return MetaCandidate::fromJson(QJsonObject{{"title", title}, {"authors", QJsonArray{"Ursula K. Le Guin"}}, {"isbn", isbn}},
                                       u"script"_s);
    };
    if (details.isbn == dispossessed)
        answer.candidates << book(u"The Dispossessed"_s, dispossessed);
    if (details.isbn == lathe)
        answer.candidates << book(u"The Lathe of Heaven"_s, lathe);
    return answer;
}

// A phone's photo of a table with these books' barcodes on it, as its camera
// gives it: held on its side, and saying where it was taken.
[[nodiscard]] QByteArray photoOf(const QStringList &isbns) {
    QList<ScanPictures::Pasted> pasted;
    for (qsizetype at = 0; at < isbns.size(); ++at)
        pasted << ScanPictures::Pasted{Ean13::picture(isbns.at(at)), {100, 100 + (static_cast<int>(at) * 400)}};
    return ScanPictures::withCameraDetails(ScanPictures::photo({1600, 1200}, pasted));
}

// Every file in `folder` and the folders in it.
[[nodiscard]] QStringList filesIn(const QString &folder) {
    QStringList files;
    for (QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        files << it.next();
    return files;
}

[[nodiscard]] QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// What the server answers a request that says it brings `length` bytes and brings none: its status line.
[[nodiscard]] QByteArray headOnly(const QString &address, const QByteArray &path, qint64 length) {
    const QUrl url(address);
    QTcpSocket socket;
    socket.connectToHost(url.host(), static_cast<quint16>(url.port()));
    if (!socket.waitForConnected(5000))
        return {};
    socket.write("POST " + path + " HTTP/1.1\r\nHost: hub\r\nContent-Type: image/jpeg\r\nContent-Length: " + QByteArray::number(length)
                 + "\r\n\r\n");
    QByteArray said;
    QTest::qWaitFor(
        [&] {
            said += socket.readAll();
            return said.contains("\r\n") || socket.state() == QAbstractSocket::UnconnectedState;
        },
        5000);
    return said.left(said.indexOf("\r\n"));
}

// A hub of one library ("home"), its sync, its phones and e-readers served
// on this computer only, the phone's page beside them with the catalogs of
// the test, and one computer linked: the laptop.
struct Hub {
    QTemporaryDir dir;
    HubKeeper keeper{dir.filePath(u"libraries"_s)};
    HubRequests requests = HubRequests::usual();
    HubSync sync{dir.filePath(u"scratch"_s)};
    HubComputers computers{dir.filePath(u"state"_s), dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s}};
    std::unique_ptr<HubDevices> devices;
    std::unique_ptr<HubPhone> phone;
    QString laptop;

    [[nodiscard]] HubPlace place() const {
        return HubPlace({.state = dir.filePath(u"state"_s), .runtime = dir.filePath(u"run"_s), .credentials = {}});
    }

    [[nodiscard]] QString start() {
        QDir().mkpath(dir.filePath(u"scratch"_s));
        QDir().mkpath(dir.filePath(u"state"_s));
        if (Library made(dir.filePath(u"libraries/home"_s)); !made.open())
            return u"no library made"_s;
        if (const auto opened = keeper.open(); !opened)
            return whyNot(opened);
        sync.addTo(requests);
        HubDevices::Around around;
        around.tailscale = dir.filePath(u"no-tailscale"_s);
        devices = std::make_unique<HubDevices>(keeper, place(), std::move(around));
        devices->addTo(requests);
        phone = std::make_unique<HubPhone>(HubPhone::Parts{.keeper = keeper, .devices = *devices, .place = place(), .catalogs = scripted});
        phone->addTo(requests);
        devices->follow();
        return link();
    }

    [[nodiscard]] QString link() {
        const auto person = Person::generate();
        if (!person)
            return person.error();
        const auto key = SshKey::generate(dir.filePath(u"laptop"_s), u"laptop"_s);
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

    // What the laptop's session is answered, as the daemon would answer it.
    [[nodiscard]] QJsonObject ask(const QJsonObject &request) {
        HubSession session(computers, laptop, [this](const QByteArray &line) { return requests.answerLine(line, keeper).trimmed(); });
        std::ignore = session.answer(compact(HubSession::hello()));
        return QJsonDocument::fromJson(session.answer(compact(request))).object();
    }

    // Served on this computer only, at a free port; the address phones and e-readers reach.
    [[nodiscard]] QString serve() {
        return ask({{"request", "devices-set"}, {"options", QJsonObject{{"serve", "localhost"}, {"port", freePort()}}}})
            .value("address"_L1)
            .toString();
    }

    // The phone's address, with a key made anew.
    [[nodiscard]] QString newKey() { return ask({{"request", "phone-set"}, {"new_key", true}}).value("url"_L1).toString(); }

    // The photos waiting on the hub, as the page says.
    [[nodiscard]] int waiting(const QString &url) {
        return FakeDevice::ask("GET", QUrl(url + u"/state"_s)).json().value("waiting"_L1).toInt();
    }

    [[nodiscard]] SyncSummary syncWith(Library &library) {
        HubSession session(computers, laptop, [this](const QByteArray &request) { return requests.answerLine(request, keeper).trimmed(); });
        std::ignore = session.answer(compact(HubSession::hello()));
        return HubRemote::sync(library, u"hub"_s, [&session](const QByteArray &line) { return session.answer(line); }, {}, {});
    }
};

[[nodiscard]] FakeDevice::Answer send(const QString &url, const QByteArray &photo, const QString &spot = {}) {
    const QString to = url + u"/photos"_s + (spot.isEmpty() ? QString() : u"?spot="_s + QString::fromLatin1(QUrl::toPercentEncoding(spot)));
    return FakeDevice::ask("POST", QUrl(to), {{"Content-Type", "image/jpeg"}}, photo);
}

} // namespace

class HubPhoneScanTests : public QObject {
    Q_OBJECT

private slots:
    // No page without a key, the owner's computer's to make; with one, the page
    // a phone takes photos with, its camera asked for, and the spots offered.
    void onlyTheKeyOpensThePage() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString address = hub.serve();
        QVERIFY2(address.startsWith(u"http://127.0.0.1:"_s), qPrintable(address));
        QJsonObject status = hub.ask({{"request", "phone"}});
        QVERIFY2(status.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(status))));
        QVERIFY(!status.value("key"_L1).toBool());
        QVERIFY(status.value("url"_L1).toString().isEmpty());
        // No key made yet: nothing opens.
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone"_s)).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone/"_s)).status, 403);

        const QString url = hub.newKey();
        QVERIFY2(url.startsWith(address + u"/phone/"_s), qPrintable(url));
        const QString key = url.section(u'/', -1);
        QVERIFY2(key.size() >= 32, qPrintable(key));
        status = hub.ask({{"request", "phone"}});
        QVERIFY(status.value("key"_L1).toBool());
        QCOMPARE(status.value("url"_L1).toString(), url);

        // Without the key, or with a wrong one, nothing is opened or taken.
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone"_s)).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone/wrong"_s)).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone/"_s + key.chopped(1))).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(address + u"/phone/wrong/state"_s)).status, 403);
        QCOMPARE(send(address + u"/phone/wrong"_s, photoOf({lathe})).status, 403);
        QCOMPARE(FakeDevice::ask("POST", QUrl(address + u"/phone/wrong/read"_s)).status, 403);
        QCOMPARE(hub.waiting(url), 0);

        const FakeDevice::Answer page = FakeDevice::ask("GET", QUrl(url));
        QCOMPARE(page.status, 200);
        QVERIFY2(page.type.startsWith("text/html"), page.type.constData());
        const QString html = QString::fromUtf8(page.body);
        QVERIFY2(html.contains(u"type=\"file\""_s) && html.contains(u"accept=\"image/*\""_s) && html.contains(u"capture"_s),
                 qPrintable(html));
        QVERIFY(html.contains(u"spines"_s));
        // The key goes nowhere but back to its own hub.
        QVERIFY(!html.contains(u"http"_s));
        QCOMPARE(FakeDevice::ask("GET", QUrl(url + u"/"_s)).status, 200);
    }

    // A key made anew turns the old one away, and a revoked one opens nothing.
    void aRevokedKeyIsRefused() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QVERIFY(!hub.serve().isEmpty());
        const QString first = hub.newKey();
        QCOMPARE(FakeDevice::ask("GET", QUrl(first)).status, 200);
        const QString second = hub.newKey();
        QVERIFY(second != first);
        QCOMPARE(FakeDevice::ask("GET", QUrl(first)).status, 403);
        QCOMPARE(send(first, photoOf({lathe})).status, 403);
        QCOMPARE(FakeDevice::ask("GET", QUrl(second)).status, 200);

        const QJsonObject revoked = hub.ask({{"request", "phone-set"}, {"revoke", true}});
        QVERIFY2(revoked.value("ok"_L1).toBool(), qPrintable(QString::fromUtf8(compact(revoked))));
        QVERIFY(!revoked.value("key"_L1).toBool());
        QCOMPARE(FakeDevice::ask("GET", QUrl(second)).status, 403);
        QCOMPARE(send(second, photoOf({lathe})).status, 403);
        QCOMPARE(FakeDevice::ask("POST", QUrl(second + u"/read"_s)).status, 403);
        // Asked of anything but the owner's computers' requests, nothing changes.
        QCOMPARE(hub.ask({{"request", "phone-set"}, {"no_such", true}}).value("ok"_L1).toBool(), false);
    }

    // What is no picture, or a photo larger than the hub takes, is turned away and kept nowhere.
    void whatIsNoPhotoIsRefused() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        const QString address = hub.serve();
        const QString url = hub.newKey();
        QVERIFY(!url.isEmpty());

        const FakeDevice::Answer text = send(url, "#!/bin/sh\necho this is no photo\n");
        QCOMPARE(text.status, 415);
        QVERIFY(!text.json().value("said"_L1).toString().isEmpty());
        QCOMPARE(send(url, QByteArray()).status, 415);
        // Starting as a picture does, and none.
        QCOMPARE(send(url, QByteArray("\x89PNG\r\n\x1a\n") + QByteArray(4096, 'x')).status, 415);
        QCOMPARE(hub.waiting(url), 0);

        // Larger than the hub takes: turned away from what it says it brings, unread.
        const QByteArray path = QUrl(url).path().toUtf8() + "/photos";
        QCOMPARE(headOnly(address, path, HubPhone::largestPhoto + 1), QByteArray("HTTP/1.1 413 Payload Too Large"));
        // And a page that is not the phone's takes no more than any request may bring.
        QCOMPARE(headOnly(address, "/phone/wrong/photos", qint64{2} * 1024 * 1024), QByteArray("HTTP/1.1 413 Payload Too Large"));
        QCOMPARE(hub.waiting(url), 0);
        // Nothing waits to be read.
        QCOMPARE(FakeDevice::ask("POST", QUrl(url + u"/read"_s)).status, 409);
        // Nothing of any of it was kept on the hub.
        QVERIFY2(filesIn(hub.dir.filePath(u"state/phone"_s)).isEmpty(), qPrintable(filesIn(hub.dir.filePath(u"state/phone"_s)).join(u' ')));
    }

    // Photos sent one at a time wait together, each in the spot it was said
    // to show, kept only as let in; read, they are one scan, which the laptop
    // takes in by its sync: the tools there tell its photos and findings.
    void photosFromAPhoneJoinOneScanThatReachesTheComputers() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        Machine machine;
        std::optional<Library> laptop(std::in_place, machine.library);
        QVERIFY(laptop->open());
        const auto study = Spots::add(*laptop, u"Study › Left cabinet"_s);
        QVERIFY2(study, qPrintable(whyNot(study)));
        SyncSummary synced = hub.syncWith(*laptop);
        QVERIFY2(synced.error.isEmpty(), qPrintable(synced.error));
        QVERIFY(!hub.serve().isEmpty());
        const QString url = hub.newKey();

        // The spot the laptop made is offered on the page.
        QVERIFY(QString::fromUtf8(FakeDevice::ask("GET", QUrl(url)).body).contains(u"Left cabinet"_s));
        // A spot that is none is refused, and nothing waits for it.
        QCOMPARE(send(url, photoOf({lathe}), u"sp:none"_s).status, 400);

        const QByteArray first = photoOf({dispossessed, unknown});
        QVERIFY(ScanPictures::saysOfCamera(first));
        const FakeDevice::Answer one = send(url, first, study->id);
        QCOMPARE(one.status, 201);
        QCOMPARE(one.json().value("waiting"_L1).toInt(), 1);
        // Only what was let in is kept on the hub: not where it was taken, nor with what.
        const QStringList kept = filesIn(hub.dir.filePath(u"state/phone"_s));
        QVERIFY(!kept.isEmpty());
        for (const QString &file : kept) {
            QVERIFY2(!contents(file).contains("GPS") && !ScanPictures::saysOfCamera(contents(file)), qPrintable(file));
            QVERIFY(!contents(file).contains(first.mid(first.size() / 2, 64)));
        }
        // The second joins it, in another request and of no spot.
        const FakeDevice::Answer two = send(url, photoOf({lathe}));
        QCOMPARE(two.status, 201);
        QCOMPARE(two.json().value("waiting"_L1).toInt(), 2);
        QCOMPARE(hub.ask({{"request", "phone"}}).value("waiting"_L1).toInt(), 2);

        const FakeDevice::Answer read = FakeDevice::ask("POST", QUrl(url + u"/read"_s));
        QCOMPARE(read.status, 202);
        QTRY_VERIFY_WITH_TIMEOUT(!hub.ask({{"request", "phone"}}).value("reading"_L1).toBool(), 60000);
        const QJsonObject last = hub.ask({{"request", "phone"}}).value("last"_L1).toObject();
        QVERIFY2(last.value("scan"_L1).toInteger() > 0, qPrintable(QString::fromUtf8(compact(last))));
        QCOMPARE(last.value("photos"_L1).toInt(), 2);
        QCOMPARE(last.value("added"_L1).toInt(), 2);
        QCOMPARE(last.value("waiting"_L1).toInt(), 1);
        // The page says so too, and nothing waits on the hub any more.
        const QJsonObject state = FakeDevice::ask("GET", QUrl(url + u"/state"_s)).json();
        QCOMPARE(state.value("waiting"_L1).toInt(), 0);
        QVERIFY2(!state.value("said"_L1).toString().isEmpty(), qPrintable(QString::fromUtf8(compact(state))));
        QVERIFY(filesIn(hub.dir.filePath(u"state/phone"_s)).isEmpty());

        synced = hub.syncWith(*laptop);
        QVERIFY2(synced.error.isEmpty(), qPrintable(synced.error));
        QCOMPARE(synced.scanPhotosTaken, 2);
        laptop.reset();

        Server server(machine, {});
        const QJsonArray scans = server.data("scans_list").value("scans"_L1).toArray();
        QCOMPARE(scans.size(), 1);
        QCOMPARE(scans.first()["photos"_L1].toInt(), 2);
        QCOMPARE(scans.first()["added"_L1].toInt(), 2);
        QCOMPARE(scans.first()["waiting"_L1].toInt(), 1);
        const QJsonObject scan = server.data("scan_show", {{"scan", scans.first()["id"_L1]}});
        const QJsonArray photos = scan.value("photos"_L1).toArray();
        QCOMPARE(photos.size(), 2);
        QCOMPARE(photos.at(0)["spot_path"_L1].toString(), u"Study › Left cabinet"_s);
        QCOMPARE(photos.at(1)["spot_path"_L1].toString(), QString());
        for (const QJsonValue &photo : photos) {
            const QByteArray file = contents(photo["file"_L1].toString());
            QVERIFY2(file.startsWith("\xFF\xD8"), qPrintable(photo["file"_L1].toString()));
            QVERIFY(!file.contains("GPS") && !ScanPictures::saysOfCamera(file));
        }
        QHash<QString, QJsonObject> findings;
        for (const QJsonValue &finding : scan.value("findings"_L1).toArray())
            findings.insert(finding["read"_L1]["isbn"_L1].toString(), finding.toObject());
        QCOMPARE(findings.size(), 3);
        QCOMPARE(findings.value(dispossessed).value("state"_L1).toString(), u"added"_s);
        QCOMPARE(findings.value(dispossessed).value("title"_L1).toString(), u"The Dispossessed"_s);
        QCOMPARE(findings.value(lathe).value("state"_L1).toString(), u"added"_s);
        QCOMPARE(findings.value(unknown).value("state"_L1).toString(), u"waiting"_s);
        QCOMPARE(findings.value(unknown).value("why"_L1).toString(), u"unknown"_s);
        // The book read in the photo of the spot stands there.
        const QJsonArray copies =
            server.data("copies_list", {{"book", findings.value(dispossessed).value("book"_L1)}}).value("copies"_L1).toArray();
        QCOMPARE(copies.size(), 1);
        QCOMPARE(copies.first()["spot_path"_L1].toString(), u"Study › Left cabinet"_s);
    }

    // A photo sent while others are read waits for the next scan; reading
    // while the hub reads already is refused.
    void aPhotoSentWhileReadingWaitsForTheNext() {
        Hub hub;
        const QString started = hub.start();
        QVERIFY2(started.isEmpty(), qPrintable(started));
        QVERIFY(!hub.serve().isEmpty());
        const QString url = hub.newKey();
        QCOMPARE(send(url, photoOf({lathe})).status, 201);
        QCOMPARE(FakeDevice::ask("POST", QUrl(url + u"/read"_s)).status, 202);
        const FakeDevice::Answer again = FakeDevice::ask("POST", QUrl(url + u"/read"_s));
        const FakeDevice::Answer more = send(url, photoOf({dispossessed}));
        QCOMPARE(more.status, 201);
        QTRY_VERIFY_WITH_TIMEOUT(!hub.ask({{"request", "phone"}}).value("reading"_L1).toBool(), 60000);
        // Either the first was still being read, and the second read was refused, or it was read already, and nothing waited.
        QCOMPARE(again.status, 409);
        QCOMPARE(hub.ask({{"request", "phone"}}).value("last"_L1).toObject().value("photos"_L1).toInt(), 1);
        QCOMPARE(hub.waiting(url), 1);
    }
};

QTEST_GUILESS_MAIN(HubPhoneScanTests)
#include "hubphonescan_tests.moc"
