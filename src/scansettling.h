#pragma once

#include <QString>
#include <QStringList>
#include <cstdint>
#include <expected>
#include <variant>

#include "failure.h"
#include "isbnlookup.h"
#include "scans.h"

class Library;

// A finding that waits, corrected by the person (#398): they type what it is,
// an ISBN or a title, and that is found out about as a scan finds out about
// what it read. An ISBN is looked up as a bare ISBN is (IsbnLookup). A title
// is looked for among the library's own books first (AsRead::mine) and then,
// unless it is to be taken as typed, asked of the catalogs. The rules
// (ScanDecision) then say what becomes of the finding, as they do of a
// reading: a paper copy of the library's book, a new book with one copy, or it
// waits on, with the reason. It waits for its answers, so it is not for the
// window's thread.
namespace ScanSettling {

// The ISBN as on the book: 10 or 13 digits, hyphens and spaces are fine.
struct Isbn {
    QString isbn;
};
// The title, and the authors when the person gave them. As typed: no catalog
// is asked, and a book the library has not becomes a new one exactly as given.
struct Title {
    QString title;
    QStringList authors;
    bool asTyped = false;
};
using Typed = std::variant<Isbn, Title>;

struct Settled {
    Scans::Finding finding; // as it is now: added, or still waiting, with why
    qint64 book = 0;        // added: the book its copy is of
    bool newBook = false;   // added: whether the book was made for it
    QStringList problems;   // catalogs that could not answer, and why
};

// Refused, with nothing changed: a number that is no finding's
// (NoSuchFinding), a finding that does not wait (FindingNotWaiting), what is
// no ISBN (NotAnIsbn) and a title of no words (BookNeedsTitle). A lookup that
// is not sure is no refusal: the finding waits on, and says why.
[[nodiscard]] std::expected<Settled, Failure> correct(Library &library, qint64 finding, const Typed &typed,
                                                      const IsbnLookup::Catalogs &catalogs = {});

// What the person says of a finding that waits as moved, or a second copy
// (#399): the copy of the book that stood elsewhere (Finding::copy) moved to
// the spot the finding's photo shows, and stands there from now on, gaining
// the ISBN read when it had none, and the finding is seen as that copy; or the
// finding is a second copy, which is added, standing there, with the ISBN
// read, and the finding is added. Refused, with nothing changed: a number
// that is no finding's (NoSuchFinding), a finding that does not wait
// or waits for another reason (FindingNotWaiting), and one
// whose copy elsewhere was removed since (NoSuchCopy): correct it instead.
enum class Answer : std::uint8_t { Moved, Second };
[[nodiscard]] std::expected<Settled, Failure> answer(const Library &library, qint64 finding, Answer answer);

} // namespace ScanSettling
