#pragma once

#include <QtTypes>
#include <expected>
#include <optional>

#include "failure.h"
#include "loans.h"

class Library;

// Removing a whole book, the one way every front end does it (#404): the
// command line, the tool and the window's Remove. A book with a paper copy
// lent out is refused, with the loan named, unless told to go ahead; its
// loans stay in the history either way, as those of a removed copy do
// (Loans::removeCopy). A sync taking a removal from another computer does
// not come here: that removal was asked for there.
namespace BookRemoval {

// Why the book would not be removed: a copy of it still lent out, the one
// lent first named and all of them counted. Nothing when none is out.
[[nodiscard]] std::optional<Failure> refusal(const Library &library, qint64 book);
// Moves the book to the trash (Library::remove), unless refused.
[[nodiscard]] std::expected<void, Failure> remove(Library &library, qint64 book, Loans::Lent lent = Loans::Lent::Refuse);

} // namespace BookRemoval
