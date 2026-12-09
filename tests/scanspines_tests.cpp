// A scan of a shelf photo read for its spines (#385), as an agent meets it:
// the tools of the real binary are given a photo the test draws, a stand-in
// AI server of the test's own answers for the model that sees pictures from a
// script, and a catalog of the test's own answers lookups; the tools are then
// asked what the library and the scan say. And the refusals: with the AI Off,
// or a hosted model not allowed for seeing pictures, the scan is refused with
// why and the stand-in server is shown nothing. No real model or catalog is asked.

#include <QAtomicInt>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <QtTest>
#include <memory>

#include "aiendpoint.h"
#include "aiprivacy.h"
#include "catalogstandin.h"
#include "fakeaiserver.h"
#include "mcpharness.h"
#include "settings.h"
#include "spinereader.h"
#include "spinetiles.h"

using CatalogStandIn::catalog;
using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

const QByteArray mobyAnswer = R"({"candidates": [{"title": "Moby Dick", "authors": ["Herman Melville"], "isbn": "9780142437247",
    "publisher": "Penguin", "published": "2003", "language": "en", "description": "A whale of a tale."}]})";

// The photo: 1600 by 1200, one shelf from a tenth to nine tenths down, which the model says.
constexpr QSize photoSize{1600, 1200};
const QList<SpineTiles::Shelf> oneShelf{{.top = 0.1, .bottom = 0.9}};

// A spine as the model answers it, where it stands in its tile, from 0 to 1 across.
[[nodiscard]] QJsonObject spine(const QString &title, const QString &author, double left, double right, bool partly = false) {
    return {{"title", title}, {"author", author}, {"partly", partly}, {"box", QJsonArray{left, 0.05, right, 0.95}}};
}
[[nodiscard]] QByteArray said(const QString &text) {
    return QJsonDocument(
               QJsonObject{{"model", "llava"},
                           {"choices", QJsonArray{QJsonObject{{"message", QJsonObject{{"role", "assistant"}, {"content", text}}}}}}})
        .toJson(QJsonDocument::Compact);
}

// The stand-in AI server, on a thread of its own: the binary is waited for on
// this one. It answers the question of the shelves with one shelf, and each
// tile, in the order it is shown them, with the next answer of the script.
class SeeingServer {
public:
    explicit SeeingServer(QStringList tiles) : m_server(std::make_unique<FakeServer>()) {
        m_server->answering = [this, tiles](const FakeServer::Request &request) {
            m_asked.fetchAndAddOrdered(1);
            const QString prompt = request.json()
                                       .value("messages")
                                       .toArray()
                                       .at(0)
                                       .toObject()
                                       .value("content")
                                       .toArray()
                                       .at(0)
                                       .toObject()
                                       .value("text")
                                       .toString();
            if (prompt == SpineReader::shelvesPrompt())
                return FakeServer::Reply{.body = said(u"{\"shelves\": [{\"top\": 0.1, \"bottom\": 0.9}]}"_s)};
            const QMutexLocker locked(&m_lock);
            return FakeServer::Reply{.body = said(tiles.value(m_tile++, u"{\"spines\": []}"_s))};
        };
        m_server->moveToThread(&m_thread);
        m_thread.start();
    }
    ~SeeingServer() {
        m_thread.quit();
        m_thread.wait();
    }
    SeeingServer(const SeeingServer &) = delete;
    SeeingServer &operator=(const SeeingServer &) = delete;

    [[nodiscard]] QString url() const { return m_server->url(); }
    // How many requests it was sent.
    [[nodiscard]] int asked() const { return m_asked.loadAcquire(); }

private:
    QThread m_thread;
    std::unique_ptr<FakeServer> m_server;
    QMutex m_lock;
    int m_tile = 0;
    QAtomicInt m_asked;
};

// The machine's settings: the AI server is the stand-in, its main model `model`.
void useServer(const Machine &machine, const QString &url, const QString &model = u"llava"_s) {
    Settings settings(machine.dir.filePath("home/.config/omabook/config.json"));
    AiPrivacy::carryOver(settings);
    settings.setAiProvider("openai");
    settings.setAiEndpoint({{"preset", "custom"}, {"base_url", url}});
    settings.setAiModelFor(AiEndpoints::modelsKey(settings), u"main"_s, model);
}

// A machine with no keyring to reach, its real catalogs off and the test's own on.
void setUp(Machine &machine) {
    machine.more.insert("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + machine.dir.filePath("no-bus"));
    noRealCatalogs(machine);
}

// The photo, drawn and written to the machine.
[[nodiscard]] QString shelfPhoto(const Machine &machine) {
    const QString file = machine.dir.filePath("shelf.png");
    Fixtures::write(file, Fixtures::picture(photoSize.width(), photoSize.height(), Qt::darkYellow));
    return file;
}

// A scan's findings as a tool answered them, each by the title read.
[[nodiscard]] QMultiHash<QString, QJsonObject> byTitle(const QJsonObject &scan) {
    QMultiHash<QString, QJsonObject> findings;
    for (const QJsonValue &finding : scan.value("findings").toArray())
        findings.insert(finding.toObject().value("read").toObject().value("title").toString(), finding.toObject());
    return findings;
}

// The titles of findings a tool listed.
[[nodiscard]] QStringList titlesOf(const QJsonObject &listed) {
    QStringList titles;
    for (const QJsonValue &finding : listed.value("findings").toArray())
        titles << finding.toObject().value("read").toObject().value("title").toString();
    titles.sort();
    return titles;
}

} // namespace

class ScanSpinesTests : public QObject {
    Q_OBJECT

private slots:
    void aShelfPhotosSpinesBecomePaperCopies() {
        Machine machine;
        setUp(machine);
        QVERIFY(catalog(machine, "shelf", {{.isbn = {}, .answer = mobyAnswer, .title = u"Moby-Dick"_s}}));
        const QList<QRect> tiles = SpineTiles::tiles(photoSize, oneShelf);
        QCOMPARE(tiles.size(), 4);
        // Moby-Dick stands in the strip the first two tiles share, and is read in both.
        const double mobyAt = tiles.at(1).left() + 8;
        const auto inTile = [&](qsizetype tile, double x) { return (x - tiles.at(tile).left()) / tiles.at(tile).width(); };
        const auto json = [](const QJsonArray &spines) {
            return QString::fromUtf8(QJsonDocument(QJsonObject{{"spines", spines}}).toJson(QJsonDocument::Compact));
        };
        SeeingServer seeing({json({spine("The Dispossessed", "Ursula K. Le Guin", 0.1, 0.15),
                                   spine("Moby-Dick", "Herman Melville", inTile(0, mobyAt), inTile(0, mobyAt + 20))}),
                             json({spine("Moby-Dick", "Herman Melville", inTile(1, mobyAt), inTile(1, mobyAt + 20)),
                                   spine("", "", 0.3, 0.35), spine("The Left Hand of", "", 0.4, 0.45, true),
                                   spine("Dune", "Frank Herbert", 0.5, 0.55), spine("Dune", "Frank Herbert", 0.56, 0.61)}),
                             json({spine("Solaris", "", 0.5, 0.55)})});
        useServer(machine, seeing.url());
        Server server(machine);
        const qint64 mine = server
                                .data("book_add_entry", {{"title", "The Dispossessed"},
                                                         {"authors", QJsonArray{"Ursula K. Le Guin"}},
                                                         {"description", "Mine."},
                                                         {"paper", true}})
                                .value("id")
                                .toInteger();
        QVERIFY2(mine > 0, qPrintable(server.noise().join('\n')));

        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{shelfPhoto(machine)}}, {"spines", true}});
        QVERIFY2(scan.value("id").toInteger() > 0, qPrintable(server.noise().join('\n') + server.errors()));
        // The shelves were asked for once, and each of the four tiles once.
        QCOMPARE(seeing.asked(), 5);
        const QMultiHash<QString, QJsonObject> findings = byTitle(scan);
        QCOMPARE(findings.size(), 7);
        for (const QJsonObject &finding : findings)
            QCOMPARE(finding.value("kind").toString(), "spine");

        // The library's book gained a copy, and none of its details changed.
        const QJsonObject again = findings.value("The Dispossessed");
        QCOMPARE(again.value("state").toString(), "added");
        QCOMPARE(again.value("added_as").toString(), "read");
        QCOMPARE(again.value("book").toInteger(), mine);
        QCOMPARE(server.data("book_get", {{"id", mine}}).value("description").toString(), "Mine.");

        // Read in two tiles, it is one finding: a new book as printed, with the catalog's description.
        QCOMPARE(findings.count("Moby-Dick"), 1);
        const QJsonObject moby = findings.value("Moby-Dick");
        QCOMPARE(moby.value("state").toString(), "added");
        QCOMPARE(moby.value("added_as").toString(), "catalog");
        const QJsonObject whale = server.data("book_get", {{"id", moby.value("book").toInteger()}});
        QCOMPARE(whale.value("title").toString(), "Moby-Dick");
        QCOMPARE(whale.value("description").toString(), "A whale of a tale.");
        QCOMPARE(whale.value("language").toString(), "en");
        for (const char *edition : {"isbn", "publisher", "published"})
            QVERIFY2(whale.value(edition).toString().isEmpty(), edition);

        // What could not be read waits, beside its piece of the photo.
        QCOMPARE(findings.value("").value("state").toString(), "waiting");
        QCOMPARE(findings.value("").value("why").toString(), "unread");
        QCOMPARE(findings.value("The Left Hand of").value("why").toString(), "partly_read");

        // Two of one book: two copies of one new book, as read.
        const QList<QJsonObject> dune = findings.values("Dune");
        QCOMPARE(dune.size(), 2);
        QCOMPARE(dune.at(0).value("book").toInteger(), dune.at(1).value("book").toInteger());
        QCOMPARE(dune.at(0).value("added_as").toString(), "read");
        QCOMPARE(findings.value("Solaris").value("added_as").toString(), "read");

        // A catalog was asked only of the spines with an author read, and only for new books.
        QFile asked(machine.dir.filePath("shelf.asked"));
        QVERIFY(asked.open(QIODevice::ReadOnly));
        const QByteArray questions = asked.readAll();
        QVERIFY2(questions.contains("Moby-Dick") && questions.contains("Dune"), questions.constData());
        QVERIFY2(!questions.contains("Solaris") && !questions.contains("Dispossessed"), questions.constData());

        // Either kind can be listed, to check them.
        const qint64 id = scan.value("id").toInteger();
        QCOMPARE(titlesOf(server.data("scan_findings", {{"scan", id}, {"added_as", "catalog"}})), QStringList{"Moby-Dick"});
        QCOMPARE(titlesOf(server.data("scan_findings", {{"scan", id}, {"added_as", "read"}})),
                 (QStringList{"Dune", "Dune", "Solaris", "The Dispossessed"}));

        // The shelf is offered as a spot, and none was made.
        const QJsonArray shelves = scan.value("shelves").toArray();
        QCOMPARE(shelves.size(), 1);
        QCOMPARE(shelves.first().toObject().value("findings").toArray().size(), 7);
        QCOMPARE(server.data("spots_list").value("spots").toArray().size(), 0);
        // Made one when asked, the copies seen on it stand there.
        const QJsonObject made = server.data("scan_shelf_spot", {{"finding", moby.value("id")}, {"name", "Shelf 1"}});
        QCOMPARE(made.value("path").toString(), "Shelf 1");
        const QJsonArray copies = server.data("copies_list", {{"book", dune.at(0).value("book")}}).value("copies").toArray();
        QCOMPARE(copies.size(), 2);
        for (const QJsonValue &copy : copies)
            QCOMPARE(copy.toObject().value("spot_path").toString(), "Shelf 1");
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // With the AI Off, or a hosted model not allowed for seeing pictures, the
    // scan is refused with why, nothing is written and the server is shown nothing.
    void spinesAreReadOnlyWhereAModelMaySeeThem() {
        Machine machine;
        setUp(machine);
        SeeingServer seeing({});
        Server off(machine);
        QVERIFY(off.failure("scan_start", {{"photos", QJsonArray{shelfPhoto(machine)}}, {"spines", true}}).contains("AI is turned off"));
        QCOMPARE(off.data("scans_list").value("scans").toArray().size(), 0);

        useServer(machine, seeing.url(), u"llava:cloud"_s);
        Server hosted(machine);
        const QString refused = hosted.failure("scan_start", {{"photos", QJsonArray{shelfPhoto(machine)}}, {"spines", true}});
        QVERIFY2(refused.contains("llava:cloud"), qPrintable(refused));
        QCOMPARE(hosted.data("scans_list").value("scans").toArray().size(), 0);
        QCOMPARE(seeing.asked(), 0);
    }
};

QTEST_MAIN(ScanSpinesTests)
#include "scanspines_tests.moc"
