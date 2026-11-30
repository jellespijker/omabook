// What a sync takes of memory (#349), on a made-up library like the one a
// window grew to gigabytes with, synced over the stand-in ssh, each sync on a
// thread of its own as the window runs it. Memory, not time: it is the same on
// a loaded machine. OMABOOK_SYNC_MEMORY=full measures at that library's size,
// some 1,500 books and 90,000 operations, over several syncs, and says what
// it finds (QTEST_FUNCTION_TIMEOUT in milliseconds gives a slow machine time).

#include <QElapsedTimer>
#include <QFile>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>
#include <cstring>
#include <malloc.h>
#include <memory>
#include <vector>

#include "changelog.h"
#include "fixtures.h"
#include "graph.h"
#include "hubautorun.h"
#include "hubautosync.h"
#include "library.h"
#include "remote.h"
#include "sync.h"

using namespace Qt::StringLiterals;

namespace {

[[nodiscard]] bool full() { return qEnvironmentVariable("OMABOOK_SYNC_MEMORY") == u"full"_s; }

// A third of that library, enough to hold the bounds, or all of it.
struct Size {
    int books = 500;
    int things = 1300;
};

[[nodiscard]] Size size() { return full() ? Size{.books = 1500, .things = 3800} : Size{}; }

// Under a sanitizer memory is the sanitizer's, which keeps what is freed.
[[nodiscard]] constexpr bool sanitized() {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    return true;
#else
    return false;
#endif
}

// A line of /proc/self/status in KiB, as MB: "VmRSS", resident now, or "VmHWM", at most.
[[nodiscard]] qint64 status(const QByteArray &key) {
    QFile file(u"/proc/self/status"_s);
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    for (const QByteArray &line : file.readAll().split('\n'))
        if (line.startsWith(key + ':'))
            return line.mid(key.size() + 1).simplified().split(' ').first().toLongLong() / 1024;
    return 0;
}

// The most resident so far is what is resident now, from here on.
[[nodiscard]] bool resetPeak() {
    QFile file(u"/proc/self/clear_refs"_s);
    return file.open(QIODevice::WriteOnly) && file.write("5") == 1 && file.flush();
}

[[nodiscard]] QString heap() {
    const struct mallinfo2 info = mallinfo2();
    return u"arenas %1 MB, in use %2 MB, free %3 MB, mmapped %4 MB"_s.arg(info.arena >> 20)
        .arg(info.uordblks >> 20)
        .arg(info.fordblks >> 20)
        .arg(info.hblkhd >> 20);
}

// Books with details as long as books have, and with `graph` things of their
// stories, which make most of a log.
void fill(Library &library, bool graph) {
    const auto [books, things] = size();
    const Library::Batch batch(library);
    QList<qint64> ids;
    for (int number = 0; number < books; ++number) {
        BookMeta meta;
        meta.title = u"The made-up book number %1"_s.arg(number);
        meta.authors = {u"Author %1"_s.arg(number % 400), u"Second Author %1"_s.arg(number % 90)};
        meta.series = u"Series %1"_s.arg(number % 120);
        meta.seriesIndex = number % 12;
        meta.publisher = u"A publisher of made-up books"_s;
        meta.language = u"en"_s;
        const QString digits = u"978%1"_s.arg(number, 9, 10, QLatin1Char('0'));
        int sum = 0;
        for (int at = 0; at < 12; ++at)
            sum += digits.at(at).digitValue() * (at % 2 == 0 ? 1 : 3);
        meta.isbn = digits + QString::number((10 - sum % 10) % 10);
        meta.published = u"2001-02-03"_s;
        meta.description = u"A description of book %1, as long as a blurb usually is, repeated to length. "_s.arg(number).repeated(8);
        meta.tags = {u"tag %1"_s.arg(number % 30), u"tag %1"_s.arg(number % 7)};
        ids << library.addEntry(meta, true).id;
    }
    if (!graph)
        return;
    Graph made(library);
    qint64 before = 0;
    for (int thing = 0; thing < things; ++thing) {
        const qint64 book = ids.at(thing % books);
        const QString said = u"Met in round %1, and said of at some length so that it weighs. "_s.arg(thing).repeated(2);
        const qint64 node = made.upsert({}, u"character"_s, u"Somebody called number %1"_s.arg(thing), said, {},
                                        GraphPlace{book, thing % 7, 0.5}, u"Somebody %1"_s.arg(thing));
        if (before > 0 && thing % 2 == 0)
            made.link(node, before, u"knows"_s, u"They met once."_s, GraphPlace{book, thing % 7, 0.6});
        before = node;
    }
}

// What a sync took: of memory at most, over what was resident before it, in MB.
struct Taken {
    qint64 growth = 0;
    QString problem;
};

Taken measured(const char *what, const QString &root, const Remote &remote, bool dryRun) {
    std::ignore = malloc_trim(0);
    if (!resetPeak())
        return {.growth = 0, .problem = u"the peak can't be reset"_s};
    const qint64 before = status("VmRSS");
    QElapsedTimer took;
    took.start();
    SyncSummary summary;
    const std::unique_ptr<QThread> thread(QThread::create([&] {
        Library library(root);
        if (!library.open(&summary.error))
            return;
        SyncOptions options;
        options.dryRun = dryRun;
        summary = syncLibrary(library, remote, {}, options);
    }));
    thread->start();
    thread->wait();
    const qint64 elapsed = took.elapsed();
    const qint64 peak = status("VmHWM");
    const qint64 after = status("VmRSS");
    const QString kept = heap();
    took.restart();
    std::ignore = malloc_trim(0);
    qInfo().noquote() << u"%1: %2 ms, RSS %3 MB before, peak %4 MB, %5 MB after (%6); trimmed in %7 ms to %8 MB"_s
                             .arg(QLatin1StringView(what))
                             .arg(elapsed)
                             .arg(before)
                             .arg(peak)
                             .arg(after)
                             .arg(kept)
                             .arg(took.nsecsElapsed() / 1.0e6, 0, 'f', 1)
                             .arg(status("VmRSS"));
    return {.growth = peak - before, .problem = summary.error + summary.problems.join(u'\n')};
}

} // namespace

class SyncMemoryTests : public QObject {
    Q_OBJECT

private slots:
    // A sync holds no more of the log than it must (#349): its memory at most
    // grows by less than 1.75 kB for each operation, a dry run's and a sync's
    // with a little to carry. It took some 1.3 once the take folded the log as
    // it read it, and 2.5 to 3 holding the whole log and copies of it.
    void aSyncHoldsLittleOfALargeLog() {
        if (sanitized())
            QSKIP("memory under a sanitizer is the sanitizer's");
        QTemporaryDir dir;
        Library here(dir.filePath(u"Here"_s));
        QVERIFY(here.open());
        {
            Library there(dir.filePath(u"There"_s));
            QVERIFY(there.open());
            fill(here, true);
            fill(there, false);
        }
        const Remote remote(u"laptop:"_s + dir.filePath(u"There"_s), {Fixtures::standInSsh(dir.path(), QStringLiteral(OMABOOK_BINARY))});
        const Taken pairing = measured("pairing", here.root(), remote, false);
        if (!pairing.problem.isEmpty() && pairing.problem.contains(u"peak"_s))
            QSKIP("this system doesn't say a process's peak memory afresh");
        QCOMPARE(pairing.problem, QString());
        QSqlQuery count = ChangeLog::query(here, u"SELECT COUNT(*) FROM space_ops"_s);
        QVERIFY(count.next());
        const qint64 operations = count.value(0).toLongLong();
        count.finish();
        const qint64 bound = operations * 1750 / (1024 * 1024) + 4;
        qInfo().noquote() << u"%1 books, %2 operations: a sync may take %3 MB"_s.arg(size().books).arg(operations).arg(bound);
        for (int round = 0; round < (full() ? 4 : 1); ++round) {
            QVERIFY(here.setProgress(1 + round, {.place = {.section = round + 1, .fraction = 0.5}, .percent = 10.0 + round, .updated = 0}));
            for (const bool dryRun : {true, false}) {
                const Taken taken = measured(dryRun ? "dry run" : "sync", here.root(), remote, dryRun);
                QCOMPARE(taken.problem, QString());
                QVERIFY2(taken.growth < bound, qPrintable(u"%1 MB, over %2"_s.arg(taken.growth).arg(bound)));
            }
        }
    }

    // What the background service's sync held is the system's again once it is
    // over (#349), also where something allocated after it stays.
    void aSyncInTheBackgroundGivesBackWhatItHeld() {
        if (sanitized())
            QSKIP("memory under a sanitizer is the sanitizer's");
        QTemporaryDir dir;
        QVERIFY(HubAutoSync(dir.path()).turn(u"hub"_s, true).has_value());
        constexpr std::size_t piece = 4096;
        constexpr int pieces = 50000; // 200 MB
        std::unique_ptr<char[]> stays;
        int syncs = 0;
        HubAutoRun service({.folder = dir.path(),
                            .hosts = [] { return QStringList{u"hub"_s}; },
                            .sync =
                                [&](const QString &) {
                                    ++syncs;
                                    std::vector<std::unique_ptr<char[]>> held;
                                    held.reserve(pieces);
                                    for (int one = 0; one < pieces; ++one) {
                                        held.push_back(std::make_unique_for_overwrite<char[]>(piece));
                                        std::memset(held.back().get(), 1, piece);
                                    }
                                    stays = std::make_unique<char[]>(piece);
                                    return SyncSummary();
                                },
                            .now = [] { return QDateTime::currentDateTimeUtc(); },
                            .wait = [] { return SyncWait::Reason::None; },
                            .notify = {},
                            .every = std::chrono::hours(1)});
        const qint64 before = status("VmRSS");
        service.tick();
        QCOMPARE(syncs, 1);
        const qint64 kept = status("VmRSS") - before;
        QVERIFY2(kept < 50, qPrintable(u"%1 MB kept"_s.arg(kept)));
    }
};

QTEST_MAIN(SyncMemoryTests)
#include "syncmemory_tests.moc"
