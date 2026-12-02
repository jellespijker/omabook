# 22. A loan is kept in the change log, by the id of its copy, and looked up when read

- Status: accepted (#374; specified in #373)
- Date: 2026-12-02
- Builds on: [ADR 0001](0001-owned-spaces-and-replicated-logs.md) (the change log),
  [ADR 0021](0021-paper-copies-are-records-under-the-book.md) (paper copies)
- Served by: #375 (the commands and tools), #376 to #378 (the shelf, the library card, the Loans view)

## Context

A loan records one time a paper copy left the house. It must be on all of a person's computers and in
no shared or published space; two computers that each lent the same copy while apart must both keep
their loan; a loan must outlive its copy and a merge of its book. A record can travel in two ways
(ADR 0001): a table mirrored into the change log, as annotations and paper copies are, or the log as the
store, as the year's reading goal and the private books are.

## Decision

- **The log is the store.** A loan is the entity `loan` of the personal space's change log, by an id made
  up for it (`l:` and a UUID), with a field for each thing said of it, the latest winning: `copy`,
  `borrower`, `lent`, `note`, `due`, `ended` (how and on which day, together, so the two change as one),
  and `removed`, the tombstone of one deleted. There is no table of loans, no step in the library's
  format, and nothing a sync takes into rows (`Loans`).
- **Why the log.** Every question asked of loans (those still out, a copy's, a book's, a borrower's, the
  names in use, how much of each book is out) is asked of all of them at once, and a person has tens or
  hundreds, not thousands: one read of the log's loans answers each. "Replay accepts whatever arrives"
  holds by construction, since nothing is replayed into rows that a rule could refuse; a return on one
  computer and a correction on the other are two fields and both hold. A table would add a format step,
  a writer, a fold, a take, and a second place for the rule that a copy is lent once.
- **A loan names its copy by the copy's global id**, and the copy is **looked up when the loan is read**,
  never when it arrives: the copy here by that id; else, for a book's first copy called after an id of the
  book this computer doesn't know the book by, this computer's own first copy of that book (as
  `SyncTakeCopies` does, ADR 0021); else no copy, and the book the log last said the copy was of. So a
  loan that arrives before its copy, of a copy since removed, or of a book since merged finds its book
  as soon as this computer can tell.
- **Lending a copy that is out is refused when lending, on the computer that lends**, by reading the
  loans. Nothing refuses a loan the log brings.
- **A borrower is the name on the loan.** Names are compared simplified and without regard to case; a
  loan to a name in use is written as that name is; a rename writes the new name on every loan of the old
  one and of the new.
- **Lent out is worked out, never kept**: a copy in the library with an open loan. A loan of a copy that
  is gone is in the history and counts for no book.
- **Removing a lent copy is refused in `Loans::removeCopy`**, which `CopyOps::remove`, the one removal
  of a single copy that the command, the tool and the window go through, calls (ADR 0021);
  `PaperCopies::remove` stays unconditional.
- **No day is read from the clock below the front ends.** Overdue is "due before the day asked about".
- **Personal space only.** `loan` is in the lists of what travels between one's own computers
  (`Replication`, `OpKinds`) and in no list of what a published or shared space takes.

## Alternatives considered

- **A table mirrored into the log**, with numbers for loans: a short number to name a loan by on the
  command line, and SQL for the queries. The cost is above, and the look-up of a copy would happen at
  take time, when the copy may not be there yet. A loan is named instead by its id or a start of it.
- **A column on the copy** ("lent to, since"): no history, and two computers' loans of one copy could
  not both stay.

## Consequences

- An Omabook from before loans keeps the operations untouched and passes them on (#118).
- A reader of many books' loans reads them once (`Loans::all`, `Loans::summaries`) and not per book.
- A write of a loan changes no row, so nothing counts it as a write of the library: a view that shows
  loans must be told to look again by whoever wrote one.
