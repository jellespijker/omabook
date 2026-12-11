// A scan of a video panned along a shelf (#387), as an agent meets it: the
// tools of the real binary are given a video the test makes with ffmpeg from
// frames it draws (some blurred, as a hand that moves too fast makes them);
// a stand-in AI server of the test's own reads every frame's spines from a
// script. The tools are then asked what the scan kept and what the library
// has: a few sharp frames of the many, each spine given once, and a video's
// spot said once for all its frames. And without ffmpeg a video is refused
// with why, and one too long to read before any frame is read. No real
// model or catalog is asked.

#include <QAtomicInt>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QtTest>
#include <memory>

#include "aiendpoint.h"
#include "aiprivacy.h"
#include "catalogstandin.h"
#include "fakeaiserver.h"
#include "mcpharness.h"
#include "settings.h"
#include "shelfpan.h"
#include "spinereader.h"
#include "videoframes.h"

using CatalogStandIn::noRealCatalogs;
using McpHarness::Machine;
using McpHarness::Server;
using namespace Qt::StringLiterals;

namespace {

// The pan: 61 frames of 960 by 540, 48 pixels apart, five a second, every odd one blurred.
constexpr QSize frameSize{960, 540};
constexpr int framesTaken = 61;

// The pan as a video, made with ffmpeg in `folder`, `count` frames `step`
// pixels apart; empty where there is no ffmpeg.
[[nodiscard]] QString panVideo(const QString &folder, int step = 48, int count = framesTaken) {
    const QString ffmpeg = QStandardPaths::findExecutable(u"ffmpeg"_s);
    if (ffmpeg.isEmpty())
        return {};
    const QDir frames(folder + u"/frames"_s);
    QDir().mkpath(frames.path());
    const int along = ((count - 1) * step) + frameSize.width();
    const QList<QImage> pan = ShelfPan::pan(ShelfPan::shelf(along, frameSize.height()), frameSize, step, count);
    for (qsizetype at = 0; at < pan.size(); ++at)
        pan.at(at).save(frames.filePath(u"frame-%1.png"_s.arg(at, 3, 10, QChar(u'0'))));
    const QString video = folder + u"/pan.mp4"_s;
    QProcess made;
    made.start(ffmpeg, {u"-nostdin"_s, u"-v"_s, u"error"_s, u"-framerate"_s, u"5"_s, u"-i"_s, frames.filePath(u"frame-%03d.png"_s),
                        u"-c:v"_s, u"mpeg4"_s, u"-q:v"_s, u"2"_s, u"-pix_fmt"_s, u"yuv420p"_s, u"-y"_s, video});
    if (!made.waitForFinished(120000) || made.exitCode() != 0)
        return {};
    return video;
}

[[nodiscard]] QJsonObject spine(const QString &title, double left, double right) {
    return {{"title", title}, {"author", ""}, {"partly", false}, {"box", QJsonArray{left, 0.05, right, 0.95}}};
}
[[nodiscard]] QByteArray said(const QString &text) {
    return QJsonDocument(
               QJsonObject{{"model", "llava"},
                           {"choices", QJsonArray{QJsonObject{{"message", QJsonObject{{"role", "assistant"}, {"content", text}}}}}}})
        .toJson(QJsonDocument::Compact);
}

// The stand-in AI server, on a thread of its own: it answers the question of
// the shelves with one shelf, and in every photo the first tile with Dune and
// Solaris, the others with no spine: each frame sees the same two books.
class SeeingServer {
public:
    SeeingServer() : m_server(std::make_unique<FakeServer>()) {
        m_server->answering = [this](const FakeServer::Request &request) {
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
            const QMutexLocker locked(&m_lock);
            if (prompt == SpineReader::shelvesPrompt()) {
                m_tile = 0;
                return FakeServer::Reply{.body = said(u"{\"shelves\": [{\"top\": 0.1, \"bottom\": 0.9}]}"_s)};
            }
            const QJsonArray spines = m_tile++ == 0 ? QJsonArray{spine("Dune", 0.2, 0.25), spine("Solaris", 0.6, 0.65)} : QJsonArray{};
            return FakeServer::Reply{.body = said(QString::fromUtf8(QJsonDocument(QJsonObject{{"spines", spines}}).toJson()))};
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
    [[nodiscard]] int asked() const { return m_asked.loadAcquire(); }

private:
    QThread m_thread;
    std::unique_ptr<FakeServer> m_server;
    QMutex m_lock;
    int m_tile = 0;
    QAtomicInt m_asked;
};

// A machine with no keyring to reach, its real catalogs off, and the stand-in as its AI server when there is one.
void setUp(Machine &machine, const QString &url = {}) {
    machine.more.insert("DBUS_SESSION_BUS_ADDRESS", "unix:path=" + machine.dir.filePath("no-bus"));
    noRealCatalogs(machine);
    if (url.isEmpty())
        return;
    Settings settings(machine.dir.filePath("home/.config/omabook/config.json"));
    AiPrivacy::carryOver(settings);
    settings.setAiProvider("openai");
    settings.setAiEndpoint({{"preset", "custom"}, {"base_url", url}});
    settings.setAiModelFor(AiEndpoints::modelsKey(settings), u"main"_s, u"llava"_s);
}

// A scan's findings as a tool answered them, each by the title read.
[[nodiscard]] QMultiHash<QString, QJsonObject> byTitle(const QJsonObject &scan) {
    QMultiHash<QString, QJsonObject> findings;
    for (const QJsonValue &finding : scan.value("findings").toArray())
        findings.insert(finding.toObject().value("read").toObject().value("title").toString(), finding.toObject());
    return findings;
}

} // namespace

class ScanVideoTests : public QObject {
    Q_OBJECT

private slots:
    void aVideoAlongAShelfGivesEachSpineOnce() {
        Machine machine;
        const QString video = panVideo(machine.dir.path());
        if (video.isEmpty())
            QSKIP("There is no ffmpeg here to make a video with.");
        SeeingServer seeing;
        setUp(machine, seeing.url());
        Server server(machine);

        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{video}}, {"spines", true}});
        QVERIFY2(scan.value("id").toInteger() > 0, qPrintable(server.noise().join('\n') + server.errors()));
        // A few of the frames were read and kept, as large as the video is.
        const QJsonArray photos = server.data("scan_show", {{"scan", scan.value("id")}}).value("photos").toArray();
        QVERIFY2(photos.size() >= 3 && photos.size() <= framesTaken / 3, qPrintable(QString::number(photos.size())));
        for (const QJsonValue &photo : photos) {
            QCOMPARE(photo.toObject().value("width").toInt(), frameSize.width());
            QVERIFY(QFileInfo::exists(photo.toObject().value("file").toString()));
        }
        // Each a shelf and four tiles.
        QCOMPARE(seeing.asked(), static_cast<int>(photos.size()) * 5);

        // Every frame saw both books: each is one new book with one paper copy, the same in every other frame.
        const QMultiHash<QString, QJsonObject> findings = byTitle(scan);
        for (const QString &title : {u"Dune"_s, u"Solaris"_s}) {
            const QList<QJsonObject> seen = findings.values(title);
            QCOMPARE(seen.size(), photos.size());
            QList<qint64> books;
            for (const QJsonObject &finding : seen)
                if (finding.value("state").toString() == "added"_L1)
                    books << finding.value("book").toInteger();
                else
                    QCOMPARE(finding.value("state").toString(), "same");
            QCOMPARE(books.size(), 1);
            QCOMPARE(server.data("copies_list", {{"book", books.first()}}).value("copies").toArray().size(), 1);
        }
        QVERIFY2(server.noise().isEmpty(), qPrintable(server.noise().join('\n')));
    }

    // The spots said are one for each file: a video's frames all show its spot.
    void aVideosFramesShowItsSpot() {
        Machine machine;
        const QString video = panVideo(machine.dir.path());
        if (video.isEmpty())
            QSKIP("There is no ffmpeg here to make a video with.");
        setUp(machine);
        const QString photo = machine.dir.filePath("table.png");
        Fixtures::write(photo, Fixtures::picture(800, 600, Qt::darkYellow));
        Server server(machine);
        QVERIFY(server.data("spot_add", {{"name", "Study"}}).value("path").toString() == "Study"_L1);

        const QJsonObject scan = server.data("scan_start", {{"photos", QJsonArray{video, photo}}, {"spots", QJsonArray{"Study", ""}}});
        QVERIFY2(scan.value("id").toInteger() > 0, qPrintable(server.noise().join('\n') + server.errors()));
        const QJsonArray photos = scan.value("photos").toArray();
        QVERIFY(photos.size() >= 4);
        for (qsizetype at = 0; at + 1 < photos.size(); ++at)
            QCOMPARE(photos.at(at).toObject().value("spot_path").toString(), "Study");
        QCOMPARE(photos.last().toObject().value("width").toInt(), 800);
        QCOMPARE(photos.last().toObject().value("spot_path").toString(), "");

        // Spots are said once for all, or once for each file.
        QVERIFY(!server.failure("scan_start", {{"photos", QJsonArray{video, photo}}, {"spots", QJsonArray{"Study", "", ""}}}).isEmpty());
    }

    // A video that would take more frames than a scan reads of one is refused
    // with how many, before any frame is shown to the model or kept.
    void aVideoTooLongIsRefusedBeforeAnyFrameIsRead() {
        Machine machine;
        // 60 frames, each a third of a frame on from the one before: some fifty stretches of the pan.
        const QString video = panVideo(machine.dir.path(), 288, 60);
        if (video.isEmpty())
            QSKIP("There is no ffmpeg here to make a video with.");
        SeeingServer seeing;
        setUp(machine, seeing.url());
        Server server(machine);
        const QString refused = server.failure("scan_start", {{"photos", QJsonArray{video}}, {"spines", true}});
        QVERIFY2(refused.contains("pan.mp4") && refused.contains(u"in %1 at most"_s.arg(VideoFrames::mostFrames))
                     && refused.contains("pan faster"),
                 qPrintable(refused));
        QCOMPARE(seeing.asked(), 0);
        QCOMPARE(server.data("scans_list").value("scans").toArray().size(), 0);
    }

    void aVideoIsReadWithFfmpegOrRefusedWithWhy() {
        Machine machine;
        setUp(machine);
        const QString video = machine.dir.filePath("pan.mp4");
        Fixtures::write(video, "no video at all");
        // Nothing on the path, ffmpeg least of all.
        machine.more.insert("PATH", machine.dir.filePath("bin"));
        Server server(machine);
        const QString refused = server.failure("scan_start", {{"photos", QJsonArray{video}}});
        QVERIFY2(refused.contains("pan.mp4") && refused.contains("ffmpeg"), qPrintable(refused));
        QCOMPARE(server.data("scans_list").value("scans").toArray().size(), 0);

        // With ffmpeg, a file that is no video is said to be unreadable.
        if (QStandardPaths::findExecutable(u"ffmpeg"_s).isEmpty())
            return;
        Machine other;
        setUp(other);
        Fixtures::write(other.dir.filePath("pan.mp4"), "no video at all");
        Server reading(other);
        const QString unreadable = reading.failure("scan_start", {{"photos", QJsonArray{other.dir.filePath("pan.mp4")}}});
        QVERIFY2(unreadable.contains("pan.mp4") && unreadable.contains("can't be read"), qPrintable(unreadable));
        QCOMPARE(reading.data("scans_list").value("scans").toArray().size(), 0);
    }
};

QTEST_MAIN(ScanVideoTests)
#include "scanvideo_tests.moc"
