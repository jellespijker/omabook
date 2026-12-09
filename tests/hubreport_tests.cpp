// What a hub tells its observers (#335, ADR 0019, docs/hub-report.md): the
// work, its recent failures and the backups over all libraries, and the
// reading in the one the observer was added with; a list of allowed fields,
// with titles and the cover only for an observer added with them; nothing of a
// private book anywhere; made at most every half minute, and asked at most so
// often.
//
// Everything is in temporary folders: a hub's keeper of two libraries, its
// observers, its snapshots' record, and the work as the test says it stands.

#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QtTest>
#include <ctime>
#include <memory>
#include <optional>
#include <span>
#include <tuple>
#include <utility>

#include "fixtures.h"
#include "formatprovider.h"
#include "formats.h"
#include "graph.h"
#include "hubkeeper.h"
#include "hubobservers.h"
#include "hubreport.h"
#include "hubrequests.h"
#include "library.h"
#include "privatebooks.h"
#include "readinggoal.h"
#include "snapshothealth.h"
#include "snapshots.h"
#include "spaces.h"
#include "sshkey.h"

using Fixtures::whyNot;
using namespace Qt::StringLiterals;

namespace {

const QDateTime then(QDate(2026, 11, 30), QTime(20, 0));

[[nodiscard]] QString day(int back) { return then.date().addDays(-back).toString(Qt::ISODate); }

// A paper book called `title`, read to `percent`, last so many seconds before `then`.
[[nodiscard]] qint64 book(Library &library, const QString &title, double percent = 0, qint64 ago = 0) {
    BookMeta meta;
    meta.title = title;
    meta.authors = {u"Secret Author"_s};
    const qint64 id = library.addEntry(meta, true).id;
    if (percent > 0 && !library.setProgress(id, {.place = {}, .percent = percent, .updated = then.toSecsSinceEpoch() - ago}))
        return 0;
    return id;
}

// A hub with two libraries, "Novels" (read from) and "Workshelf", filled by
// `fill` before its keeper opens them.
struct Hub {
    QTemporaryDir dir;
    std::unique_ptr<HubKeeper> keeper;
    HubObservers observers{dir.filePath(u"state"_s), dir.filePath(u"home/.ssh/authorized_keys"_s), {u"/usr/bin/omabook"_s}};
    Snapshots snapshots{SnapshotPlace::in(dir.filePath(u"snapshots"_s)),
                        SnapshotContents{.settingsFile = dir.filePath(u"config.json"_s), .pluginsFolder = dir.filePath(u"plugins"_s)}};
    std::unique_ptr<SnapshotHealth> health = std::make_unique<SnapshotHealth>(snapshots);
    HubWork::Standing work;
    QDateTime now = then;
    std::unique_ptr<HubReport> report;

    [[nodiscard]] bool start(const std::function<bool(Library &novels, Library &work)> &fill = {}) {
        {
            Library novels(dir.filePath(u"libraries/Novels"_s));
            Library shelf(dir.filePath(u"libraries/Workshelf"_s));
            if (!novels.open() || !shelf.open() || (fill && !fill(novels, shelf)))
                return false;
        }
        keeper = std::make_unique<HubKeeper>(dir.filePath(u"libraries"_s));
        if (!keeper->open())
            return false;
        begin();
        return true;
    }

    // A report made anew, with nothing cached or counted.
    void begin() {
        report = std::make_unique<HubReport>(
            HubReport::Sources{.observers = observers, .work = [this] { return work; }, .health = *health, .now = [this] { return now; }});
    }

    // An observer's fingerprint.
    [[nodiscard]] QString observer(bool titles = false, const QString &library = u"Novels"_s) {
        static int made = 0;
        const auto key = SshKey::generate(dir.filePath(u"key%1"_s.arg(++made)), u"ha"_s);
        const auto added = key ? observers.add({.key = SshKey::line(*key), .library = library, .titles = titles})
                               : std::unexpected(Failure(Failure::Code::HubBadKey));
        return added ? added->fingerprint : QString();
    }

    [[nodiscard]] QJsonObject ask(const QString &observer, const QString &cover = {}) {
        const auto answered = report->answer({{"observer", observer}, {"cover", cover}}, *keeper);
        return answered ? *answered : QJsonObject{{"failed", answered.error().english()}};
    }
    [[nodiscard]] QJsonObject told(const QString &observer, const QString &cover = {}) {
        return ask(observer, cover).value("report"_L1).toObject();
    }

    // The number a book of the library has.
    [[nodiscard]] qint64 numberOf(const QString &library, const QString &title) {
        qint64 number = 0;
        std::ignore = keeper->write(library, HubKeeper::Moment::None, [&](Library &held) -> std::expected<QJsonObject, Failure> {
            for (const Book &each : held.books())
                if (each.meta.title == title)
                    number = each.id;
            return QJsonObject();
        });
        return number;
    }
    [[nodiscard]] QString globalId(const QString &library, qint64 number) {
        QString id;
        std::ignore = keeper->write(library, HubKeeper::Moment::None, [&](Library &held) -> std::expected<QJsonObject, Failure> {
            id = Spaces::globalId(held, u"book"_s, number);
            return QJsonObject();
        });
        return id;
    }
};

// What reading is like in "Novels": Dune read today and the two days before,
// Moss finished this year, Salt being read, a goal of ten books.
[[nodiscard]] bool read(Library &novels) {
    const qint64 dune = book(novels, u"Dune Secret"_s, 42.46, 60);
    const qint64 moss = book(novels, u"Moss Secret"_s, 100, 900000);
    const qint64 salt = book(novels, u"Salt Secret"_s, 10, 5000);
    if (!novels.setReading(moss, {}, 0, day(40)))
        return false;
    Graph graph(novels);
    graph.logReading(dune, 0, 10, day(2), 600);
    graph.logReading(dune, 10, 30, day(1), 900);
    graph.logReading(dune, 30, 42, day(0), 1200);
    graph.logReading(salt, 0, 10, day(0), 300);
    graph.logReading(moss, 0, 100, day(40), 7200);
    graph.logReading(moss, 0, 5, u"2025-03-01"_s, 5000);
    return ReadingGoal::set(novels, {.year = 2026, .kind = ReadingGoal::Kind::Books, .target = 10}).has_value();
}

// A notebook in `library`, which says nothing of its kind being private.
[[nodiscard]] qint64 unsaidNotebook(Library &library, const QString &folder, const QString &title) {
    const QString file = QDir(folder).filePath(title + u".omanotebook"_s);
    if (!Fixtures::write(file, R"({"title": "Diary", "pages": []})"))
        return 0;
    const FormatProvider notebooks{
        .id = "plugin:notebooks/Notebook", .name = "Notebook", .extensions = {"omanotebook"}, .claims = {}, .describe = {}};
    Formats::addProvider(notebooks);
    const Library::Added added = library.add(file);
    Formats::removeProvider(notebooks.id);
    return added.error.isEmpty() && PrivateBooks::kinds(library).isEmpty() ? added.id : 0;
}

// Every field name in the report, by where it is.
void fields(const QJsonValue &value, const QString &at, QStringList &found) {
    if (value.isArray()) {
        for (const auto &each : value.toArray())
            fields(each, at + u"[]"_s, found);
        return;
    }
    const QJsonObject object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QString name = at.isEmpty() ? it.key() : at + u'.' + it.key();
        found << name;
        fields(it.value(), name, found);
    }
}

// Every field a report may have, with and without titles: docs/hub-report.md's.
[[nodiscard]] QStringList allowedFields(bool titles) {
    QStringList allowed{u"backups"_s,
                        u"backups.last_snapshot"_s,
                        u"backups.set_up"_s,
                        u"backups.unfinished_forgets"_s,
                        u"backups.warnings"_s,
                        u"backups.warnings[].kind"_s,
                        u"backups.warnings[].medium"_s,
                        u"failures"_s,
                        u"failures[].at"_s,
                        u"failures[].code"_s,
                        u"failures[].kind"_s,
                        u"generated"_s,
                        u"hub"_s,
                        u"hub.daemon"_s,
                        u"hub.version"_s,
                        u"reading"_s,
                        u"reading.available"_s,
                        u"reading.books_being_read"_s,
                        u"reading.current"_s,
                        u"reading.current.last_read"_s,
                        u"reading.current.percent"_s,
                        u"reading.date"_s,
                        u"reading.finished_this_year"_s,
                        u"reading.goal"_s,
                        u"reading.goal.done"_s,
                        u"reading.goal.kind"_s,
                        u"reading.goal.target"_s,
                        u"reading.longest_streak_days"_s,
                        u"reading.streak_days"_s,
                        u"reading.today_seconds"_s,
                        u"reading.year_seconds"_s,
                        u"report"_s,
                        u"work"_s,
                        u"work.done"_s,
                        u"work.kind"_s,
                        u"work.state"_s,
                        u"work.total"_s,
                        u"work.waiting"_s};
    if (titles)
        allowed << u"failures[].title"_s << u"reading.current.cover"_s << u"reading.current.cover.data"_s << u"reading.current.cover.id"_s
                << u"reading.current.cover.type"_s << u"reading.current.title"_s << u"work.title"_s;
    allowed.sort();
    return allowed;
}

[[nodiscard]] QByteArray text(const QJsonObject &object) { return QJsonDocument(object).toJson(QJsonDocument::Compact); }

} // namespace

class HubReportTests : public QObject {
    Q_OBJECT

private slots:
    void theReadingIsTheChosenLibrarys() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &shelf) {
            const qint64 other = book(shelf, u"Manual Secret"_s, 50, 1);
            Graph(shelf).logReading(other, 0, 50, day(0), 9999);
            return read(novels);
        }));
        const QJsonObject report = hub.told(hub.observer());
        QCOMPARE(report.value("report").toInt(), 1);
        QCOMPARE(report.value("generated").toString(), then.toUTC().toString(Qt::ISODate));
        QCOMPARE(report.value("hub").toObject(), (QJsonObject{{"version", QString::fromLatin1(OMABOOK_VERSION)}, {"daemon", "running"}}));
        const QJsonObject reading = report.value("reading").toObject();
        QCOMPARE(reading.value("available").toBool(), true);
        QCOMPARE(reading.value("date").toString(), day(0));
        QCOMPARE(reading.value("current").toObject().value("percent").toDouble(), 42.5);
        QCOMPARE(reading.value("current").toObject().value("last_read").toString(), then.addSecs(-60).toUTC().toString(Qt::ISODate));
        QCOMPARE(reading.value("books_being_read").toInt(), 2);
        QCOMPARE(reading.value("today_seconds").toInt(), 1500);
        QCOMPARE(reading.value("year_seconds").toInt(), 600 + 900 + 1200 + 300 + 7200);
        QCOMPARE(reading.value("streak_days").toInt(), 3);
        QCOMPARE(reading.value("longest_streak_days").toInt(), 3);
        QCOMPARE(reading.value("finished_this_year").toInt(), 1);
        QCOMPARE(reading.value("goal").toObject(), (QJsonObject{{"kind", "books"}, {"target", 10}, {"done", 1}}));
        // The other library's, to the observer added with it.
        const QJsonObject other = hub.told(hub.observer(false, u"Workshelf"_s)).value("reading").toObject();
        QCOMPARE(other.value("today_seconds").toInt(), 9999);
        QCOMPARE(other.value("goal"), QJsonValue(QJsonValue::Null));
        // One whose library the hub keeps no more.
        QCOMPARE(hub.told(hub.observer(false, u"Gone"_s)).value("reading").toObject(), (QJsonObject{{"available", false}}));
    }

    void anEmptyLibraryHasNothingToTell() {
        Hub hub;
        QVERIFY(hub.start());
        const QJsonObject report = hub.told(hub.observer(true));
        QCOMPARE(report.value("reading").toObject().value("current"), QJsonValue(QJsonValue::Null));
        QCOMPARE(report.value("reading").toObject().value("streak_days").toInt(), 0);
        QCOMPARE(report.value("work").toObject(), (QJsonObject{{"state", "idle"}, {"waiting", 0}}));
        QCOMPARE(report.value("failures").toArray(), QJsonArray());
        QCOMPARE(
            report.value("backups").toObject(),
            (QJsonObject{
                {"set_up", false}, {"last_snapshot", QJsonValue()}, {"warnings", QJsonArray()}, {"unfinished_forgets", QJsonArray()}}));
    }

    // The report is a list of allowed fields: a field it gains is added here, and to docs/hub-report.md.
    void onlyTheAllowedFieldsLeave_data() {
        QTest::addColumn<bool>("titles");
        QTest::newRow("without titles") << false;
        QTest::newRow("with titles") << true;
    }
    void onlyTheAllowedFieldsLeave() {
        QFETCH(bool, titles);
        // A disk whose name and folder say too much.
        Hub hub;
        QVERIFY(hub.snapshots.setUp(hub.dir.filePath(u"secret-repository"_s)));
        hub.health = std::make_unique<SnapshotHealth>(hub.snapshots, [&hub] {
            return QList<SnapshotHealth::Target>{{.name = u"secretdisk"_s,
                                                  .medium = SnapshotWarnings::Medium::Disk,
                                                  .location = hub.dir.filePath(u"secret-place"_s),
                                                  .repository = std::unexpected(Failure::said(u"secret words"_s)),
                                                  .passwordAt = {},
                                                  .absent = true,
                                                  .snapshot = std::nullopt}};
        });
        hub.health->noteSnapshot(std::unexpected(Failure::said(u"secret restic words about Dune Secret"_s)), then);
        QVERIFY(hub.start([](Library &novels, Library &) {
            QImage cover(900, 1400, QImage::Format_RGB32);
            cover.fill(Qt::darkRed);
            return read(novels) && novels.setCover(novels.books().first().id, cover)
                   && novels.setCover(book(novels, u"Newer Secret"_s, 50, 1), cover);
        }));
        const qint64 salt = hub.numberOf(u"Novels"_s, u"Salt Secret"_s);
        hub.work.running = HubWork::Under{.job = {.library = u"Novels"_s, .book = salt, .title = u"Salt Secret"_s}, .done = 2, .total = 7};
        hub.work.waiting = {{.library = u"Novels"_s, .book = salt, .title = u"Salt Secret"_s}};
        hub.work.failed = {{.library = u"Novels"_s,
                            .id = hub.globalId(u"Novels"_s, salt),
                            .title = u"Salt Secret"_s,
                            .outcome = u"failed"_s,
                            .said = u"secret words naming /home/secret and Salt Secret"_s,
                            .code = u"HubWorkUnfinished"_s,
                            .at = then.addSecs(-100)}};
        const QJsonObject report = hub.told(hub.observer(titles));
        QStringList found;
        fields(report, {}, found);
        found.removeDuplicates();
        found.sort();
        QCOMPARE(found, allowedFields(titles));
        // Warnings are their kinds: no destination's name, place or words, whatever the titles.
        const QJsonArray warnings = report.value("backups").toObject().value("warnings").toArray();
        QVERIFY(warnings.contains(QJsonObject{{"kind", "disk-absent"}, {"medium", "disk"}}));
        QByteArray said = text(report);
        if (titles) {
            said.replace("Newer Secret", "").replace("Salt Secret", "");
            QCOMPARE(report.value("reading").toObject().value("current").toObject().value("title").toString(), u"Newer Secret"_s);
        }
        // Authors, library names, destinations, paths and failures' words never go.
        for (const char *secret : {"Secret", "secret", "Novels", "Workshelf", "/home", "words", "SHA256"})
            QVERIFY2(!said.contains(secret), secret);
        QVERIFY(!said.contains(hub.dir.path().toUtf8()));
        QCOMPARE(report.value("failures").toArray().first().toObject().value("code").toString(), u"HubWorkUnfinished"_s);
    }

    // A notebook read more, later and longer than anything else, finished this
    // year, let into a shared space: the report is as it would be without it.
    void aPrivateBookIsLeftOutOfEverything_data() {
        QTest::addColumn<QString>("knownIn");
        QTest::addColumn<bool>("shared");
        QTest::newRow("kept private") << u"Novels"_s << false;
        QTest::newRow("let into a space") << u"Novels"_s << true;
        QTest::newRow("a kind another library says") << u"Workshelf"_s << false;
    }
    void aPrivateBookIsLeftOutOfEverything() {
        QFETCH(QString, knownIn);
        QFETCH(bool, shared);
        Hub without;
        QVERIFY(without.start([](Library &novels, Library &) { return read(novels); }));
        const QJsonObject expected = without.told(without.observer(true));

        Hub hub;
        QVERIFY(hub.start([&](Library &novels, Library &shelf) {
            if (!read(novels))
                return false;
            // A notebook in the library read from, its kind said there or in the other library alone.
            qint64 notebook = 0;
            if (knownIn == u"Novels"_s)
                notebook = Fixtures::privateNotebook(novels, hub.dir.path(), u"Diary Secret"_s);
            else if (Fixtures::privateNotebook(shelf, hub.dir.path(), u"Elsewhere Secret"_s) > 0)
                notebook = unsaidNotebook(novels, hub.dir.path(), u"Diary Secret"_s);
            if (shared && !PrivateBooks::share(novels, notebook, true))
                return false;
            Graph graph(novels);
            // Today's most, the days that would stretch the streak, one finished and the latest read.
            for (const int back : {0, 3, 4, 5, 6})
                graph.logReading(notebook, 0, 99, day(back), 50000);
            return notebook > 0 && novels.setProgress(notebook, {.place = {}, .percent = 99, .updated = then.toSecsSinceEpoch()})
                   && novels.setReading(notebook, {}, 0, day(0));
        }));
        const qint64 notebook = hub.numberOf(u"Novels"_s, u"Diary Secret"_s);
        QVERIFY(notebook > 0);
        // The hub working on it, waiting to, and having failed at it.
        hub.work.running =
            HubWork::Under{.job = {.library = u"Novels"_s, .book = notebook, .title = u"Diary Secret"_s}, .done = 1, .total = 3};
        hub.work.waiting = {{.library = u"Novels"_s, .book = notebook, .title = u"Diary Secret"_s}};
        hub.work.failed = {{.library = u"Novels"_s,
                            .id = hub.globalId(u"Novels"_s, notebook),
                            .title = u"Diary Secret"_s,
                            .outcome = u"failed"_s,
                            .said = {},
                            .code = u"HubWorkUnfinished"_s,
                            .at = then}};
        const QJsonObject report = hub.told(hub.observer(true));
        QCOMPARE(report.value("reading").toObject(), expected.value("reading").toObject());
        QCOMPARE(report.value("work").toObject(), (QJsonObject{{"state", "idle"}, {"waiting", 0}}));
        QCOMPARE(report.value("failures").toArray(), QJsonArray());
        QVERIFY(!text(report).contains("Diary"));
    }

    void workOnABookThatCantBeFoundIsNotTold() {
        Hub hub;
        QVERIFY(hub.start());
        hub.work.running = HubWork::Under{.job = {.library = u"Novels"_s, .book = 77, .title = u"Gone"_s}, .done = 1, .total = 2};
        hub.work.waiting = {{.library = u"Novels"_s, .book = 78, .title = u"Gone"_s}, {.library = u"Elsewhere"_s, .book = 1}};
        hub.work.failed = {{.library = u"Novels"_s, .id = u"b:gone"_s, .title = u"Gone"_s, .code = u"Said"_s, .at = then},
                           {.library = u"Elsewhere"_s, .id = u"b:gone"_s, .title = u"Gone"_s, .code = u"Said"_s, .at = then}};
        const QJsonObject report = hub.told(hub.observer(true));
        QCOMPARE(report.value("work").toObject(), (QJsonObject{{"state", "idle"}, {"waiting", 0}}));
        QCOMPARE(report.value("failures").toArray(), QJsonArray());
    }

    void theWorkAndItsRecentFailuresAreTold() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &) { return read(novels); }));
        const qint64 dune = hub.numberOf(u"Novels"_s, u"Dune Secret"_s);
        const QString id = hub.globalId(u"Novels"_s, dune);
        const HubWork::Subject job{.library = u"Novels"_s, .book = dune, .title = u"Dune Secret"_s};
        hub.work.unavailable = true;
        hub.work.waiting = {job, job};
        const auto failed = [&](int daysAgo, const QString &code) {
            return HubWorkLog::Kept{
                .library = u"Novels"_s, .id = id, .title = u"Dune Secret"_s, .code = code, .at = then.addDays(-daysAgo)};
        };
        // One from before codes were kept, one with words where a code belongs, one too old.
        hub.work.failed = {failed(2, QString()), failed(1, u"/home/secret broke"_s), failed(8, u"AiError"_s), failed(3, u"AiTimedOut"_s)};
        const QString observer = hub.observer();
        QJsonObject report = hub.told(observer);
        QCOMPARE(report.value("work").toObject(), (QJsonObject{{"state", "unavailable"}, {"waiting", 2}}));
        QJsonArray failures = report.value("failures").toArray();
        QCOMPARE(failures.size(), 3);
        QCOMPARE(failures.at(0).toObject(),
                 (QJsonObject{{"kind", "graph"}, {"code", "Unknown"}, {"at", then.addDays(-1).toUTC().toString(Qt::ISODate)}}));
        QCOMPARE(failures.at(1).toObject().value("code").toString(), u"Unknown"_s);
        QCOMPARE(failures.at(2).toObject().value("code").toString(), u"AiTimedOut"_s);
        // At most ten, the latest first.
        for (int at = 0; at < 20; ++at)
            hub.work.failed << failed(0, u"AiError"_s);
        hub.work.running = HubWork::Under{.job = job, .done = 2, .total = 5};
        hub.begin();
        report = hub.told(observer);
        QCOMPARE(report.value("failures").toArray().size(), HubReport::mostFailures);
        QCOMPARE(report.value("work").toObject(),
                 (QJsonObject{{"state", "running"}, {"kind", "graph"}, {"done", 2}, {"total", 5}, {"waiting", 2}}));
    }

    void theCoverGoesOnlyWhenItIsAnotherThanTheObserverHas() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &) {
            QImage red(2000, 3000, QImage::Format_RGB32);
            red.fill(Qt::red);
            QImage blue(600, 900, QImage::Format_RGB32);
            blue.fill(Qt::blue);
            return novels.setCover(book(novels, u"Red"_s, 5, 10), red) && novels.setCover(book(novels, u"Blue"_s, 5, 20), blue);
        }));
        const auto coverOf = [](const QJsonObject &report) {
            return report.value("reading").toObject().value("current").toObject().value("cover").toObject();
        };
        const QString observer = hub.observer(true);
        const QJsonObject first = coverOf(hub.told(observer));
        QCOMPARE(first.value("type").toString(), u"image/jpeg"_s);
        const QString id = first.value("id").toString();
        QCOMPARE(id.size(), 64);
        const QByteArray data = QByteArray::fromBase64(first.value("data").toString().toLatin1());
        QVERIFY(!data.isEmpty() && data.size() <= HubReport::coverBytes);
        const QImage sent = QImage::fromData(data, "JPEG");
        QVERIFY(!sent.isNull() && sent.width() <= HubReport::coverWidth && sent.height() <= HubReport::coverHeight);
        // The one it has is named and not sent; the next ask without it gets it again.
        QCOMPARE(coverOf(hub.told(observer, id)), (QJsonObject{{"id", id}, {"type", "image/jpeg"}}));
        QCOMPARE(coverOf(hub.told(observer, QString(64, u'0'))), first);
        QCOMPARE(coverOf(hub.told(observer)), first);
        // Another book being read has another cover, whatever the observer holds.
        const qint64 blue = hub.numberOf(u"Novels"_s, u"Blue"_s);
        QVERIFY(hub.keeper->write(u"Novels"_s, HubKeeper::Moment::None, [&](Library &library) -> std::expected<QJsonObject, Failure> {
            std::ignore = library.setProgress(blue, {.place = {}, .percent = 6, .updated = then.toSecsSinceEpoch()});
            return QJsonObject();
        }));
        hub.now = then.addSecs(60);
        const QJsonObject next = coverOf(hub.told(observer, id));
        QVERIFY(next.value("id").toString() != id && next.contains("data"));
        // Without titles, no cover and no id of one, even when one is named.
        QVERIFY(coverOf(hub.told(hub.observer(false), id)).isEmpty());
    }

    // A cover is a JPEG and read as one: a file of another format in its place, as a sync could leave there, goes
    // through no other decoder.
    void aCoverThatIsNoJpegIsNotRead() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &) {
            QImage red(600, 900, QImage::Format_RGB32);
            red.fill(Qt::red);
            const qint64 id = book(novels, u"Red"_s, 5, 10);
            return novels.setCover(id, red) && red.save(novels.coverPath(id), "PNG");
        }));
        const QJsonObject current = hub.told(hub.observer(true)).value("reading").toObject().value("current").toObject();
        QCOMPARE(current.value("title").toString(), u"Red"_s);
        QVERIFY(!current.contains("cover"));
    }

    void aReportIsMadeOnceInAWhile() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &) { return read(novels); }));
        const QString observer = hub.observer();
        const QJsonObject first = hub.told(observer);
        QVERIFY(hub.keeper->write(u"Novels"_s, HubKeeper::Moment::None, [](Library &library) -> std::expected<QJsonObject, Failure> {
            Graph(library).logReading(library.books().first().id, 50, 60, day(0), 4000);
            return QJsonObject();
        }));
        hub.now = then.addSecs(HubReport::fresh.count() - 1);
        QCOMPARE(hub.told(observer), first);
        // Another observer's choices are made apart: titles never come from the cache of one without.
        QVERIFY(text(hub.told(hub.observer(true))).contains("Dune Secret"));
        QVERIFY(!text(hub.told(observer)).contains("Dune Secret"));
        hub.now = then.addSecs(HubReport::fresh.count());
        const QJsonObject later = hub.told(observer);
        QVERIFY(later.value("reading").toObject().value("today_seconds").toInt()
                > first.value("reading").toObject().value("today_seconds").toInt());
        // A new day is a new report.
        hub.now = QDateTime(then.date(), QTime(23, 59, 50));
        QCOMPARE(hub.told(observer).value("reading").toObject().value("date").toString(), day(0));
        hub.now = hub.now.addSecs(15);
        const QJsonObject tomorrow = hub.told(observer).value("reading").toObject();
        QCOMPARE(tomorrow.value("date").toString(), day(-1));
        QCOMPARE(tomorrow.value("today_seconds").toInt(), 0);
    }

    // "Today" and the streak are of the hub's time zone (TZ): two zones a day apart from each other.
    void todayAndTheStreakAreOfTheHubsTimeZone_data() {
        QTest::addColumn<QByteArray>("zone");
        QTest::addColumn<int>("ahead"); // hours from UTC
        QTest::newRow("far ahead of UTC") << QByteArray("AHEAD-14") << 14;
        QTest::newRow("far behind UTC") << QByteArray("BEHIND+12") << -12;
    }
    void todayAndTheStreakAreOfTheHubsTimeZone() {
        QFETCH(QByteArray, zone);
        QFETCH(int, ahead);
        const bool had = qEnvironmentVariableIsSet("TZ");
        const QByteArray was = qgetenv("TZ");
        const auto back = qScopeGuard([&] {
            if (had)
                qputenv("TZ", was);
            else
                qunsetenv("TZ");
            ::tzset();
        });
        qputenv("TZ", zone);
        ::tzset();
        const QDate today = QDateTime::currentDateTimeUtc().addSecs(ahead * 3600).date();
        Hub hub;
        QVERIFY(hub.start([today](Library &novels, Library &) {
            Graph graph(novels);
            const qint64 dune = book(novels, u"Dune"_s);
            graph.logReading(dune, 0, 10, today.addDays(-1).toString(Qt::ISODate), 600);
            graph.logReading(dune, 10, 20, today.toString(Qt::ISODate), 700);
            return dune > 0;
        }));
        // The hub's own clock, not the test's.
        HubReport report({.observers = hub.observers, .work = [&hub] { return hub.work; }, .health = *hub.health});
        const auto answered = report.answer({{"observer", hub.observer()}}, *hub.keeper);
        QVERIFY2(answered, qPrintable(whyNot(answered)));
        const QJsonObject reading = answered->value("report").toObject().value("reading").toObject();
        QCOMPARE(reading.value("date").toString(), today.toString(Qt::ISODate));
        QCOMPARE(reading.value("today_seconds").toInt(), 700);
        QCOMPARE(reading.value("streak_days").toInt(), 2);
    }

    // The newest snapshot of the hub's own repository, and a warning of it by its kind of place.
    void theBackupsSayWhenTheLastSnapshotWas() {
        Hub hub;
        QVERIFY(hub.snapshots.setUp(hub.dir.filePath(u"repository"_s)));
        hub.health = std::make_unique<SnapshotHealth>(hub.snapshots);
        QDateTime taken;
        QVERIFY(hub.start([&](Library &novels, Library &) {
            if (!read(novels) || !hub.snapshots.take(novels, SnapshotReason::Asked))
                return false;
            taken = QDateTime::currentDateTimeUtc();
            return true;
        }));
        hub.health->look(taken);
        hub.now = taken.toLocalTime().addDays(3);
        const QJsonObject backups = hub.told(hub.observer()).value("backups").toObject();
        QCOMPARE(backups.value("set_up").toBool(), true);
        const QString last = backups.value("last_snapshot").toString();
        const QDateTime at = QDateTime::fromString(last, Qt::ISODate);
        QVERIFY2(last.endsWith(u'Z') && at.isValid() && qAbs(at.secsTo(taken)) < 120, qPrintable(last));
        QVERIFY2(backups.value("warnings").toArray().contains(QJsonObject{{"kind", "snapshot-old"}, {"medium", "own"}}),
                 text(backups).constData());
    }

    void anObserverIsAnsweredOnlySoOften() {
        Hub hub;
        QVERIFY(hub.start());
        const QString observer = hub.observer();
        const QString other = hub.observer();
        for (int at = 0; at < HubReport::asksPerMinute; ++at) {
            hub.now = then.addSecs(at);
            QVERIFY(hub.ask(observer).contains("report"));
        }
        hub.now = then.addSecs(30);
        for (int at = 0; at < 3; ++at)
            QCOMPARE(hub.ask(observer), (QJsonObject{{"refused", "too-often"}, {"retry_after", 30}}));
        QVERIFY(hub.ask(other).contains("report"));
        // What was refused counts for nothing.
        hub.now = then.addSecs(60);
        QVERIFY(hub.ask(observer).contains("report"));
        QVERIFY(hub.ask(observer).contains("refused"));
    }

    // What an observer sees is what it was added with, whatever the request says;
    // a key that is no observer's, or no more, sees nothing.
    void theDaemonGoesByWhatTheObserverWasAddedWith() {
        Hub hub;
        QVERIFY(hub.start([](Library &novels, Library &) { return read(novels); }));
        const QString observer = hub.observer();
        HubRequests requests;
        hub.report->addTo(requests);
        const QJsonObject answer =
            requests.answer({{"request", "report"}, {"observer", observer}, {"titles", true}, {"library", "Workshelf"}}, *hub.keeper);
        QVERIFY(answer.value("ok").toBool());
        QVERIFY(!text(answer).contains("Secret"));
        QCOMPARE(answer.value("report").toObject().value("reading").toObject().value("today_seconds").toInt(), 1500);
        for (const QString &nobody : {QString(), u"SHA256:nobody"_s})
            QCOMPARE(hub.ask(nobody), (QJsonObject{{"refused", "not-an-observer"}}));
        QVERIFY(hub.observers.remove(observer));
        QCOMPARE(hub.ask(observer), (QJsonObject{{"refused", "not-an-observer"}}));
    }
};

QTEST_GUILESS_MAIN(HubReportTests)
#include "hubreport_tests.moc"
