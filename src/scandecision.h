#pragma once

#include <QList>
#include <QString>
#include <expected>
#include <variant>

#include "scans.h"

// What becomes of what a scan read (#382): the rules, as one function of what
// was read and what was found out about it, which asks no model, no catalog
// and no library and writes nothing. The scan (ScanPipeline) finds out, asks
// here, and then does what is said.
namespace ScanDecision {

// What a lookup that is sure says of a reading.
struct Known {
    qint64 book = 0; // the library's own book of it, 0 when it has none
    // Which book it is, among books the library has not: two readings with
    // the same are of one book (the same ISBN read twice, say).
    QString work;
};

// One reading and what was found out about it: what it is, or why that is not known.
struct Seen {
    Scans::Reading reading;
    std::expected<Known, Scans::Finding::Why> looked;
};

// A paper copy of a book the library has.
struct CopyOfBook {
    qint64 book = 0;
    bool operator==(const CopyOfBook &) const = default;
};
// A new book, with one paper copy.
struct NewBook {
    bool operator==(const NewBook &) const = default;
};
// A paper copy of the new book another reading of this scan makes: the one at `first` in what was seen.
struct CopyOfNewBook {
    qsizetype first = 0;
    bool operator==(const CopyOfNewBook &) const = default;
};
// Nothing is added: the finding waits for the person.
struct Wait {
    Scans::Finding::Why why = Scans::Finding::Why::None;
    bool operator==(const Wait &) const = default;
};
using Outcome = std::variant<CopyOfBook, NewBook, CopyOfNewBook, Wait>;

struct Decided {
    QList<Outcome> outcomes; // one for each reading seen, in their order
};

// What becomes of each reading. One the lookup is sure of is a paper copy: of
// the library's book when it has it, else of a new book, which the first
// reading of it makes and every later one in the scan gets another copy of
// (two of the same book on the table are two copies). Any other waits.
[[nodiscard]] Decided decide(const QList<Seen> &seen);

} // namespace ScanDecision
