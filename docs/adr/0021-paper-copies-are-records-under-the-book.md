# 21. A paper copy is a record of its own under the book, and the only truth for "paper"

- Status: accepted (#393; specified in #369)
- Date: 2026-12-02
- Builds on: [ADR 0001](0001-owned-spaces-and-replicated-logs.md) (the change log),
  [ADR 0009](0009-a-book-is-paired-by-its-global-id.md) (a book's identity across computers)
- Served by: #394 (copies in the change log), #395 (edition details and a note), #396 (spots), and the
  lending of copies, specified apart

## Context

A book could say one thing of paper: yes or no (`books.paper`, the book field `paper` in the change log).
It could not say that there are two copies, which edition each is, or where a copy stands, and so a
person's paper books were not in the library at all. Everything that asks about paper (the wishlist, the
Paper pill, `is:paper`, a merge, a sync) read that one mark.

## Decision

- **A paper copy is a record of its own under the book** (`PaperCopies`, the table `paper_copies`). The
  book stays the record of the work: title, authors, collections, tags, reading. A copy carries only what
  differs between two physical books of it; with this decision that is nothing yet, and its edition
  details, note and spot come with their own tickets. A book has any number of copies beside any number
  of files.
- **There is no edition level** between a book and its copies. Two editions of a work are one book with a
  copy each; a file and a paper copy of different editions are one book; a translation is another book,
  since its title and language differ.
- **Copies are the only truth for "paper".** A book is paper when it has at least one copy. The mark is
  not stored a second time: the column `books.paper` is gone (format 49), and `Book::paper`, and with it
  `Book::held`, the wishlist, the Paper pill, `is:paper` and a merge, read whether the book has a copy.
- **Removing a copy never removes a book.** A book whose last copy is removed stays, on the wishlist when
  it has no file either.
- **A copy has an id of its own that is never reused.** In a library it has a number, which the database
  gives no second copy, also after the copy is removed. Across a person's computers it has a global id,
  kept with the other global ids (`global_ids`, entity `copy`), where it stays after the copy is gone. A
  merge of two books moves the copies of the one to the other, each with both ids as they were.
- **A book's first copy takes a global id derived from the book's** (`p:` and the book's global id);
  every other copy takes one made up for it (`p:` and a UUID), and so does a first copy when the derived
  id was a copy's before. A paper book gets its one copy on each of a person's computers by itself: when
  the library is brought up to date, and when a computer hears from another that the book is paper.
  Derived, those are the same copy; made up, they would be two after the first sync that carries copies.
- **Migration.** Every book marked paper gets one copy when the library is brought up to date, added
  when the book was.
- **Copies know nothing of loans**, nor of anything else built on them. Removing a copy is unconditional
  in `PaperCopies`; a feature that must refuse it depends on copies and refuses in its own operation.
- **The yes or no stays as a way of speaking, not as a truth.** `omabook add --paper`, `omabook set
  --paper yes|no`, the tools' `paper` and the window's tick say "has a paper copy": yes of a book with no
  copy makes one, no removes the copies it has. Those are also what a sync with a computer from before
  the change log runs here.

## The change log and other computers

- With this decision copies are **this computer's own**: nothing of a copy is in the change log (#394
  puts them there, in the personal space only).
- **The book field `paper` is written as before**, "1" or "0" among what is said of a book's reading,
  now from whether the book has a copy. A book that gains its first copy or loses its last has its
  reading stamped, which is what makes the log write the field. So two computers, on this release or an
  older one, stay in step on which books are paper exactly as they did: a book another computer says is
  paper gets a copy here when it has none, and "not paper" from another computer is never taken, as it
  never was.
- A library rebuilt from the log (`SpaceReplay`) gives a book the log says is paper one copy, and leaves
  the copies of a book the log says is not paper.

## Alternatives considered

- **A count on the book** (`paper = 2`): no place for what differs between copies, and no identity for a
  loan or a spot to refer to.
- **An edition level** (work, edition, copy, as library catalogues have): right for a catalogue of
  everything published, heavy for one person's shelves. It would make every book choose an edition, and
  every search, collection and sync decide which level it means.
- **Keeping `books.paper` beside the copies**, updated by triggers: every reader would go on working
  untouched, but there would be two truths, and each new writer could let them come apart.
- **Copies in the log alone** (as the year's goal, #68): no table to keep, but the shelf asks of every
  book whether it is paper, a collection's rule has only the book to ask, and a merge moves rows.
- **A made-up id for every copy**: simplest, and it doubles the copies of every paper book at the first
  sync between two computers that each migrated.
