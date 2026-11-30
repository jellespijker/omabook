#pragma once

#include <QDate>
#include <QJsonObject>
#include <QSet>
#include <QString>

class Library;

// The reading part of the hub's report (#335, HubReport): one library's, as of
// `today` in the hub's time zone, of the books but `hidden`, which are left out
// of every figure: the current book, the days read, today's and the year's
// time, the days in a row, the books finished and the goal.
namespace HubReportReading {

struct Choice {
    QDate today;
    QSet<qint64> hidden; // the books of a private kind, by their numbers
    bool titles = false; // whether the current book's title and cover are told
};

[[nodiscard]] QJsonObject of(const Library &library, const Choice &choice);

} // namespace HubReportReading
