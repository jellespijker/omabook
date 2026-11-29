#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <expected>

#include "failure.h"
#include "graph.h"
#include "stylemeasure.h"

// The style profile of a book and of an author (#176, ADR 0016): how it is
// written, kept as facts of the book's node in the knowledge graph, each
// revealed at the end of the part it was told from, so that a reader is
// never told more of it than they have read. Two layers: what is measured
// from the words here (StyleMeasure, a fact "style" per part) and what a
// model says of each chapter (StyleDescribe, a fact "style.chapter"), in
// closed lists of words, so it names nothing of the book.
//
// Every read is of one tenant (ADR 0003), the graph's it is given, and cut at
// the reader's place (GraphContext::reachOf): all of a book read, nothing of
// one not begun.
namespace StyleProfile {

// What a model says of one chapter.
struct Chapter {
    BookPlace end{.section = 0, .fraction = 1.0}; // where it ends, and so is known from
    int tension = 0;                              // 0, at rest, to 10, at its height
    QString pace;                                 // of paces()
    QString turn;                                 // of turns(); empty where the story takes none
    QStringList tone, voice;                      // of tones() and voices()
    QStringList tropes;                           // of tropes()

    [[nodiscard]] QJsonObject toJson() const;
    // What of `object` is in the lists; where it ends is its caller's to say.
    [[nodiscard]] static Chapter fromJson(const QJsonObject &object);
};

// The words a description is made of.
[[nodiscard]] QStringList paces();
[[nodiscard]] QStringList turns();
[[nodiscard]] QStringList tones();
[[nodiscard]] QStringList voices();
[[nodiscard]] QStringList tropes();

// A part of a book as it was measured, up to where it ends.
struct Part {
    BookPlace end;
    StyleMeasure::Counts counts;
};

struct Measured {
    QString language; // the one its words were read as; empty for one without word lists
    QString file;     // the start of the hash of the file it was measured from
    QList<Part> parts;
};

// Measures a book from its file, without keeping anything.
[[nodiscard]] std::expected<Measured, Failure> measured(const Library &library, qint64 bookId);
// Measures a book and keeps it in the graph, in place of what was measured
// before. Left as it is when its file was measured by this version already,
// unless `again`. Answers whether anything was written.
std::expected<bool, Failure> keep(const Library &library, qint64 bookId, bool again = false);
// Whether the graph holds a measurement of this version of one of the book's files.
[[nodiscard]] bool kept(const Library &library, qint64 bookId);

// Whether a book has a file Omabook can measure.
[[nodiscard]] bool readable(const Library &library, qint64 bookId);

// Keeps what a model said of chapters, in place of what it said of those before.
void keepChapters(const Library &library, qint64 bookId, const QList<Chapter> &chapters);
// The chapters described by an older version than this one (AiVersions), each
// where it ends, whether the reader has reached it or not.
[[nodiscard]] QList<GraphPlace> olderChapters(const Library &library, qint64 bookId);
// Every chapter described, whether the reader has reached it or not: what
// not to send again.
[[nodiscard]] QList<int> describedSections(const Library &library, qint64 bookId);

// A profile as one reader may be told it.
struct Profile {
    qint64 book = 0;
    bool begun = false; // the reader is past the start: otherwise nothing is told
    bool whole = false; // read to its end
    bool measured = false;
    // The book's sections, as it was measured, and those of them the
    // measurement told here reaches: the length a curve is drawn along.
    int sections = 0, sectionsRead = 0;
    QString language;
    StyleMeasure::Counts counts;
    QList<Chapter> chapters; // those described, in order
};

// A book's profile as the graph holds it, cut at the reader's place; with
// `measure`, a book the graph holds no measurement of is measured now (and
// nothing is kept).
[[nodiscard]] Profile of(const Graph &graph, qint64 bookId, bool measure = true);
// The same of a book the graph holds no measurement of, told from one that
// was made of it and not kept.
[[nodiscard]] Profile ofUnkept(const Graph &graph, qint64 bookId, const Measured &unkept);
// The profile as plugins, commands and agents are told it.
[[nodiscard]] QJsonObject toJson(const Profile &profile);
// An author's: their books in the graph's tenant put together, each cut at
// its own reader's place, with each book's profile under "books".
[[nodiscard]] QJsonObject ofAuthor(const Graph &graph, const QString &author, bool measure = true);
// The same of profiles already read.
[[nodiscard]] QJsonObject together(const QList<Profile> &profiles);
// The books of an author the graph's tenant has.
[[nodiscard]] QList<qint64> booksOf(const Graph &graph, const QString &author);

} // namespace StyleProfile
