#pragma once

#include "bookheld.h"
#include "library.h"
#include "spotsearch.h"

// What a search is given beside the books it looks at (Book::matches): what
// is known of them, what the reader wrote in them, a plugin's own books'
// words, which are lent out, and where their paper copies stand. Each is asked only of a search that wants
// it, and without it that part of a search finds nothing. Kept apart from
// the book, which carries none of it.
struct Book::Lookups {
    Knows knows;
    Noted noted;
    Noted written; // and a bare word, in a plugin's own book's words (#136, BookWords)
    // And "is:lent": a book of which a paper copy is out (#376, BookHeld::lent).
    BookHeld::LentOut lent;
    // And "spot:": a book with a paper copy in a spot or under it (#397, SpotSearch).
    SpotSearch::Within spots;
};
