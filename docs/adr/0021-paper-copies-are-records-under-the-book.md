# 21. A paper copy is a record of its own under the book, and the only truth for "paper"

- Status: accepted (#393; specified in #369)
- Date: 2026-12-02
- Builds on: [ADR 0001](0001-owned-spaces-and-replicated-logs.md) (the change log),
  [ADR 0009](0009-a-book-is-paired-by-its-global-id.md) (a book's identity across computers)
- Served by: #394 (copies in the change log, below), #395 (edition details and a note, below), #396 (spots), and the
  lending of copies, specified apart

## Context

A book could say one thing of paper: yes or no (`books.paper`, the book field `paper` in the change log).
It could not say that there are two copies, which edition each is, or where a copy stands, and so a
person's paper books were not in the library at all. Everything that asks about paper (the wishlist, the
Paper pill, `is:paper`, a merge, a sync) read that one mark.

## Decision

- **A paper copy is a record of its own under the book** (`PaperCopies`, the table `paper_copies`). The
  book stays the record of the work: title, authors, collections, tags, reading. A copy carries only what
  differs between two physical books of it: its own ISBN, edition, year, publisher and a note (#395),
  any of which may be left unsaid; and where it stands, its spot (#396, ADR 0024). A book has any number of copies
  beside any number of files.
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
  id was a copy's before, here or as the log has it from another computer. A paper book gets its one
  copy on each of a person's computers by itself: when the library is brought up to date, and when a
  computer hears from another that the book is paper. Derived, those are the same copy; made up, they
  would be two after the first sync that carries copies.
- **Migration.** Every book marked paper gets one copy when the library is brought up to date, added
  when the book was.
- **Copies know nothing of loans**, nor of anything else built on them. Removing a copy is unconditional
  in `PaperCopies`; a feature that must refuse it depends on copies and refuses in its own operation.
- **The yes or no stays as a way of speaking, not as a truth.** `omabook add --paper`, `omabook set
  --paper yes|no`, the tools' `paper` and the window's tick say "has a paper copy": yes of a book with no
  copy makes one, no removes the copies it has. Those are also what a sync with a computer from before
  the change log runs here. Since #395 the no is refused of a book of which a copy carries details (below).

## What a copy carries, and what it is called (#395)

- **A copy's details are its own, and all optional**: `isbn` (kept as 13 digits), `edition`, `year`,
  `publisher`, `note`. They are columns of the copy and fields of its entity in the change log, each the
  latest written winning; one written after the copy was removed elsewhere is news of the copy, as any
  field of it is. The library's format is 52.
- **One function says what a copy is called** (`PaperCopies::nameOf`), for every front end: its edition,
  else its note, else the name of its spot (#396), else "Copy 2" by its place among the book's
  copies in the order they were added. Nobody labels copies.
- **A copy's ISBN finds its book, and pairs nothing.** `BookMatch` (a bare ISBN looked up, a barcode
  scanned) finds a book by the ISBN of one of its copies as by the book's own. It is no entry key of the
  book and no part of its global id: two books on two computers are never paired by what their copies
  carry (ADR 0009). A book added by its bare ISBN therefore has the ISBN, and the year and publisher the
  catalog gave, on its copy, and none of the three itself.
- **A single copy is added, changed and removed by one operation each** (`CopyOps`), which the command,
  the tools and the window call. `PaperCopies::remove` stays unconditional; what is built on copies and
  must refuse a removal does so in `CopyOps::remove`, which removes through `Loans::removeCopy`: a copy
  that is lent out is refused unless the caller passes the go-ahead (`--lent`, `lent`; ADR 0022).
- **"No paper copy" does not wipe what was said of a copy.** The yes or no of a book (`BookOps::setPaper`)
  removes its copies, each by `CopyOps::remove`, only while none carries details and none is lent out;
  where one does or is it is refused (`CopiesHaveDetails`, `CopyLentOut`) before anything else of the
  book changes. The window's tick is shown
  only for a book with no copy, which it gives its first; a book with copies has them listed in its
  details, where each is removed by itself. Considered and not taken: removing only the copies without
  details (a "no" that leaves the book paper says something false), and asking for a force flag (the
  single removal is already the way, and it is the one a loan can refuse).

## The change log and other computers

As first decided (#393) copies were this computer's own. Since #394 they travel, as follows.

- **A copy is an entity of the personal space's change log**, `copy`, by its global id, in the style of a
  bookmark (ADR 0001): rows in `paper_copies`, written into the log by the rows a write touched
  (`ChangeLogCopies`), and taken from the log into rows by a sync (`SyncTakeCopies`). What a copy is, is
  a field each, the latest winning: `book` (the book's global id) and `added`. What later tickets keep of
  a copy (edition details, a note, its spot) is another field of the same entity, never a kind of its
  own; a field an Omabook does not know yet is kept and passed on until it does (`OpKinds`, `KeptOps`).
- **Personal space only.** The entity travels between a person's own computers and is in no list of what
  a published or shared space takes, so it never leaves.
- **A removal is said, and stays.** Removing a copy writes a tombstone (`removed`), and nothing writes
  that a copy is back: a copy removed on one computer is removed on the others. A copy that goes with
  its book has no tombstone, as a bookmark has none: the book's own removal says it, a computer that
  kept the book keeps its copies, and a book added again has them again.
- **A merge moves copies, it makes none.** The copies of the folded book say their new book (`book`); on
  another computer they are put on that book under the global id, and the number, they had there.
- **The book field `paper` is output for an Omabook that knows no copies**, written as before from
  whether the book has a copy, also by a computer that got the copies by a sync. It is read back only of
  a book of which the log knows no copy at all, removed or not: such a book that the other computer
  says is paper gets its first copy, called by the book, so every computer that hears it makes the same
  one. Of every other book the copies speak: "not paper" is never taken, as it never was, and a "paper"
  still said by a computer that has not heard of a removal brings nothing back. An older Omabook that
  marks a book paper again after its copies were all removed elsewhere is therefore not heard; a copy
  added on a computer that knows copies says it.
- **A book known by two ids.** Two computers that know a book with no file by different ids, linked
  since (ADR 0009), each called its first copy after their own id. A first copy named by an id of the
  book that this computer does not know the book by is this computer's own first copy of it: each keeps
  the name it gave, the two are one copy, and a removal of either is a removal of both. What refers to a
  copy from another computer (a loan) must look it up the same way.
- **A sync takes the copies before the books' reading**, so that a book that comes with both is written
  into this computer's log once, as it then is; what this computer says of the book's `paper` is stamped
  with the time the log has of its reading, never the time it is taken at (#243).
- A book that gets a yes with no copy named (added as paper, `set --paper yes`, the window's tick, a
  library rebuilt from the log) has again the copies the log has of it, as when the book was removed
  here and added again, or just came from another computer; where the log has none, the yes makes its
  first copy.
- **The sync guard lets a book lose its last paper copy** (ADR 0011, #187): that is no field emptied
  by accident, the log says of the copy itself that it was removed or moved. A book that gains its first
  copy or loses its last is in the plan a dry run announces.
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
