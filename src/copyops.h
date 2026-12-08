#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <expected>
#include <optional>

#include "failure.h"
#include "loans.h"
#include "papercopies.h"
#include "spots.h"

class Library;

// What every front end does with one paper copy (#395), each written once:
// the command prints the result, the tools hand it to an agent, the window
// shows it in the book's details. A copy is added, changed and removed here
// and nowhere else above the library, so that what is built on copies and
// must refuse one of those has one place to do so: a copy that is lent out
// is not removed unasked (Loans::removeCopy, #374); PaperCopies itself
// refuses nothing of the kind.
namespace CopyOps {

// What is said of a copy's details: each one that is named, and no other. One
// named empty (a year of 0) is taken away. Where it stands is said as
// SpotTree::find takes it (an id, a path, the end of one), empty for nowhere,
// and kept as the spot's id.
struct Said {
    std::optional<QString> isbn, edition, publisher, note;
    std::optional<int> year;
    std::optional<QString> spot;

    [[nodiscard]] bool operator==(const Said &) const = default;

    // As a tool or the window says it: an object with any of "isbn",
    // "edition", "year", "publisher", "note" and "spot".
    [[nodiscard]] static Said from(const QVariantMap &named);
    // All of `details`, each named.
    [[nodiscard]] static Said of(const CopyDetails &details);
    // `details` with what was named in place of what they had, but for the
    // spot, which add and change find first.
    [[nodiscard]] CopyDetails over(CopyDetails details) const;
};

// Another copy of a book, with what is said of it. A spot that is none, or
// that words name more than one of, is refused (NoSuchSpot, WhichSpot).
[[nodiscard]] std::expected<PaperCopy, Failure> add(const Library &library, qint64 book, const Said &said = {});
// What is said of a copy, in place of what it had; the rest stays.
[[nodiscard]] std::expected<PaperCopy, Failure> change(const Library &library, qint64 copy, const Said &said);
// Removes one copy, and answers what it was. The one way a single copy is
// removed: by `omabook copies remove`, the tool copy_remove, the book's
// details in the window, and a "no paper copy" said of the book
// (BookOps::setPaper). One that is lent out is refused (CopyLentOut, Loans)
// unless `lent` says to go ahead; its loan stays either way. `at` stamps what
// is said of the book's reading when this was its last (none for now).
[[nodiscard]] std::expected<PaperCopy, Failure> remove(const Library &library, qint64 copy, Loans::Lent lent = Loans::Lent::Refuse,
                                                       std::optional<qint64> at = std::nullopt);

// A copy as every front end says it: what it is (PaperCopy::toJson), its
// "name", what it is called (PaperCopies::nameOf), and "spot_path", where it
// stands ("Study › Left cabinet › Shelf 2"; empty for nowhere said).
[[nodiscard]] QJsonObject described(const Library &library, const PaperCopy &copy);
[[nodiscard]] QJsonObject described(const Library &library, const PaperCopy &copy, const SpotTree &spots);
// A book's copies so, in the order they were added.
[[nodiscard]] QJsonArray of(const Library &library, qint64 book);

} // namespace CopyOps
