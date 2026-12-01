#include "hubreportreading.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>
#include <QImageReader>
#include <QJsonValue>
#include <QTimeZone>
#include <algorithm>
#include <initializer_list>
#include <optional>
#include <tuple>

#include "graph.h"
#include "hubreport.h"
#include "library.h"
#include "readinggoal.h"
#include "readingstats.h"

using namespace Qt::StringLiterals;

namespace {

// A cover file is taken only when it is no larger than this many pixels each way.
constexpr int largestCover = 12000;

// The cover made small, as a JPEG within HubReport::coverBytes; empty when
// there is none to be had.
[[nodiscard]] QByteArray thumbnail(const QString &file) {
    // A cover.jpg is read as the JPEG it is named, whatever else a file synced here may hold: one decoder alone.
    QImageReader reader(file, "jpeg");
    reader.setAutoDetectImageFormat(false);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > largestCover || size.height() > largestCover)
        return {};
    const QSize bounds(HubReport::coverWidth, HubReport::coverHeight);
    if (size.width() > bounds.width() || size.height() > bounds.height())
        reader.setScaledSize(size.scaled(bounds, Qt::KeepAspectRatio).expandedTo({1, 1}));
    const QImage image = reader.read();
    if (image.isNull())
        return {};
    for (const int quality : {80, 55, 30}) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        if (buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "JPEG", quality) && bytes.size() <= HubReport::coverBytes)
            return bytes;
    }
    return {};
}

// The book most recently read, on any computer, as far as the hub was synced.
[[nodiscard]] QJsonValue current(const Library &library, const QList<Book> &books, bool titles) {
    const auto latest = std::ranges::max_element(books, {}, [](const Book &book) { return std::pair{book.lastRead, book.id}; });
    if (latest == books.end() || latest->lastRead <= 0)
        return QJsonValue::Null;
    QJsonObject current{{"percent", qRound(std::clamp(latest->percent, 0.0, 100.0) * 10) / 10.0},
                        {"last_read", QDateTime::fromSecsSinceEpoch(latest->lastRead, QTimeZone::UTC).toString(Qt::ISODate)}};
    if (!titles)
        return current;
    current.insert("title"_L1, latest->meta.title);
    const QByteArray picture = latest->hasCover ? thumbnail(library.coverPath(latest->id)) : QByteArray();
    if (picture.isEmpty())
        return current;
    // Which cover it is: another book's, or another picture, has another.
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArray::number(latest->id) + '\n');
    hash.addData(picture);
    current.insert("cover"_L1, QJsonObject{{"id", QString::fromLatin1(hash.result().toHex())},
                                           {"type", "image/jpeg"},
                                           {"data", QString::fromLatin1(picture.toBase64())}});
    return current;
}

} // namespace

QJsonObject HubReportReading::of(const Library &library, const Choice &choice) {
    QList<Book> books = library.books();
    books.removeIf([&choice](const Book &book) { return choice.hidden.contains(book.id); });
    QSet<qint64> told;
    for (const Book &book : std::as_const(books))
        told.insert(book.id);
    // Only the days of books that are told: one of a book hidden, or gone, counts in nothing.
    QList<ReadingDay> days = Graph(library).readingLog();
    days.removeIf([&told](const ReadingDay &day) { return !told.contains(day.bookId); });
    const int year = choice.today.year();
    ReadingStats::Summary summary = ReadingStats::summarize(books, days, year, choice.today);
    summary.goal = ReadingGoal::of(library, year);
    qint64 todays = 0;
    for (const ReadingStats::Day &day : std::as_const(summary.days))
        if (day.day == choice.today)
            todays += day.seconds;
    const auto reading = std::ranges::count_if(books, [](const Book &book) { return book.status() == "reading"_L1; });
    const QJsonValue goal = summary.goal.set() ? QJsonValue(QJsonObject{{"kind", ReadingGoal::nameOf(summary.goal.kind)},
                                                                        {"target", summary.goal.target},
                                                                        {"done", qRound(summary.goalDone() * 10) / 10.0}})
                                               : QJsonValue(QJsonValue::Null);
    return {{"available", true},
            {"date", choice.today.toString(Qt::ISODate)},
            {"current", current(library, books, choice.titles)},
            {"books_being_read", static_cast<qint64>(reading)},
            {"today_seconds", todays},
            {"year_seconds", summary.total.seconds},
            {"streak_days", summary.streaks.current},
            {"longest_streak_days", summary.streaks.longest},
            {"finished_this_year", summary.total.finished},
            {"goal", goal}};
}
