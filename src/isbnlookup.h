#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <expected>
#include <functional>

#include "bookmatch.h"
#include "bookops.h"
#include "failure.h"
#include "metadatasource.h"
#include "papercopies.h"

class Library;

// A book looked up by a bare ISBN, and added on paper (#380): the one
// operation above the metadata sources, which are asked as they are for any
// book, with details that hold only the ISBN. What they answer becomes a
// paper copy of a book the library already has, or a new book with one copy.
// Looking up and adding are two calls, so that what was found can be shown,
// or weighed, before anything is written (a scan of barcodes calls both for
// each ISBN it reads, #382). Both wait for their answer, so neither is for
// the window's thread.
//
// The ISBN asked for is the copy's, the edition one has: a catalog answers
// with the work, and often with another edition's ISBN. It is kept apart from
// what the catalog says (Found::isbn, Added::isbn), and a new book's own ISBN
// stays empty, since that field is part of what the book is across computers
// and in the spaces it is shared in (ADR 0009). A copy has no field for it
// yet (#395): until then it is in the answer only.
namespace IsbnLookup {

// What was typed or read as an ISBN, as its 13 digits: an ISBN-10 or ISBN-13,
// hyphens and spaces set aside, whose check digit holds. Anything else is
// refused (NotAnIsbn).
[[nodiscard]] std::expected<QString, Failure> isbn13(const QString &typed);

// What the catalogs answer to a book's details. The catalogs that are on
// (BookOps::lookUp) when none is given; a stand-in for the tests.
using Catalogs = std::function<BookOps::LookUp(const BookMeta &details)>;

// What an ISBN was found to be.
struct Found {
    QString isbn;            // the one asked for, as 13 digits
    MetaCandidate candidate; // the catalogs' answer taken: the first that names this ISBN itself, else the first
    BookMatch::Found mine;   // the library's own book of it (BookMatch), book 0 when it has none
    QStringList problems;    // catalogs that could not answer, and why

    [[nodiscard]] QJsonObject toJson() const;
};

// Asks the catalogs for the ISBN and the library for the book they answer
// with. Refused when it is no ISBN (NotAnIsbn), and when no catalog knows it
// (IsbnUnknown). Nothing is written.
[[nodiscard]] std::expected<Found, Failure> find(const Library &library, const QString &isbn, const Catalogs &catalogs = {});

// What adding made.
struct Added {
    QString isbn;         // the one asked for, as 13 digits: the copy's, to be kept on it (#395)
    qint64 book = 0;      // the book the copy is of
    bool newBook = false; // whether the book was made for it; else it was the library's already
    PaperCopy copy;       // the copy made
    QString title;        // the book's

    [[nodiscard]] QJsonObject toJson() const;
};

// Adds what was found: a paper copy of the library's own book, whose details
// stay as they are, or a new book in no collection, with the catalog's
// details but its ISBN, its cover when there is one to fetch, and one copy.
[[nodiscard]] std::expected<Added, Failure> add(Library &library, const Found &found);

} // namespace IsbnLookup
