#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QtTypes>
#include <array>
#include <cstdint>
#include <optional>

#include "bookplace.h"

class Library;

// What each AI product of a book was made with (#318, ADR 0018): the graph,
// its chronology, its connections to other books and the style description.
// A feature's version is raised when it learns something new; a book whose
// product was made with an older one is behind, and can be brought up to date.
//
// It is kept as a field of the book in the change log ("ai:graph", ...), which
// travels with its other fields, so a computer that synced the result of another
// doesn't make it again. Each chapter of a style description carries its version
// itself; its record says which chapters building the graph still describes
// (#342): those past `to`. Those up to `older.until`, built without being
// described, are brought up to date only when asked.
//
// TO RAISE A VERSION: add one to current(), and say in aiversions.cpp what a book
// processed before it would gain. How such a book is brought up to date is
// AiUpdate's (the graph by reading it again, the chronology by asking only
// for what it lacks, the connections by comparing again, a description by
// describing its chapters again).
namespace AiVersions {

enum class Feature : std::uint8_t { Graph, Chronology, Connections, Style };
inline constexpr std::array features{Feature::Graph, Feature::Chronology, Feature::Connections, Feature::Style};

// Whether the library holds anything an AI feature made that could fall behind.
[[nodiscard]] bool anything(const Library &library);

// The version this Omabook makes a feature's product with.
[[nodiscard]] int current(Feature feature);
// "graph", "chronology", "connections" or "style".
[[nodiscard]] QString name(Feature feature);
// What a product made with version `since` would gain, a sentence for each
// version after it, in the desktop's language where a translator is installed
// (English on the command line).
[[nodiscard]] QStringList gains(Feature feature, int since);
// Every feature's version: another one once any is raised.
[[nodiscard]] QString signature();

// The part of a product still made with an older version.
struct Older {
    int version = 0;
    std::optional<BookPlace> done; // up to where the newer one has taken over; nowhere yet when empty
    BookPlace until;               // as far as the older product goes
};

struct Record {
    int version = 0;
    std::optional<BookPlace> to; // how far the product goes, where it is made as the book is read
    std::optional<Older> older;

    [[nodiscard]] QString written() const;
    // The record a value says; nothing for one that says none.
    [[nodiscard]] static std::optional<Record> read(const QString &value);
};

// The field of a book a feature's record is kept in.
[[nodiscard]] QString field(Feature feature);
// A book's record, as the log has it now.
[[nodiscard]] std::optional<Record> of(const Library &library, qint64 book, Feature feature);
void write(const Library &library, qint64 book, Feature feature, const Record &record);

// The version of a product there is no record of, made before they were kept.
// The chronology of a graph that tells of no time and no timeline is older
// than the chronology (0); so are connections never compared (0).
[[nodiscard]] int unrecorded(const Library &library, qint64 book, Feature feature);

// Before the graph of a book is added to as it is read: notes what it is made
// with (its chronology and connections too), unless that is noted.
// `builtBefore` says how far it has a graph already, which keeps the version it
// was made with, and none of whose chapters a build describes.
void beginning(const Library &library, qint64 book, const std::optional<BookPlace> &builtBefore);
// The graph of a book now goes this far.
void reached(const Library &library, qint64 book, const BookPlace &place);
// The graph of a book is about to be made again from its first page.
void afresh(const Library &library, qint64 book);

// The style record of a book whose graph goes as far as `built`: the one kept,
// or the one of a graph made before descriptions came with it.
[[nodiscard]] Record styleRecord(const Library &library, qint64 book, const BookPlace &built);
// Building the graph described every chapter up to here.
void described(const Library &library, qint64 book, const BookPlace &upTo);
// The graph was built up to here with describing switched off: those chapters
// are described only when asked.
void passedOver(const Library &library, qint64 book, const BookPlace &upTo);
// Bringing a book up to date described what was built without it, up to `to`.
void caughtUp(const Library &library, qint64 book, const BookPlace &built, const BookPlace &to);

} // namespace AiVersions
