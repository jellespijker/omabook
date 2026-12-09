# 24. Spots are kept in the change log, and a copy names its spot by the spot's id

- Status: accepted (#396; specified in #369)
- Date: 2026-12-08
- Builds on: [ADR 0001](0001-owned-spaces-and-replicated-logs.md) (the change log),
  [ADR 0021](0021-paper-copies-are-records-under-the-book.md) (paper copies),
  [ADR 0022](0022-loans-are-kept-in-the-change-log.md) (the log as the store)
- Served by: #397 (renaming, moving and removing spots, and `spot:` in a search), #399 (the spot a scanned photo shows)
- Amended: 2026-12-09 (#397: what a rename, a move and a removal write, and `spot:` in a search; #399: the spot a scan's photo shows)

## Context

A person wants to say where each paper copy stands, in a tree of their own: a room, a cabinet in it, a row in
that, a box in the attic, any depth and any names. The tree and where each copy stands must be on all of
their computers and in no shared or published space. Later, a spot is renamed, moved with everything under
it, or removed, its copies then standing in the spot above (#397); and two computers can change the tree
while apart. A record can travel as a table mirrored into the log, or with the log as its store (ADR 0001,
ADR 0022).

## Decision

- **The log is the store of spots.** A spot is the entity `spot` of the personal space's change log, by an
  id made up for it (`sp:` and a UUID), with a field for each thing said of it, the latest winning: `name`,
  `parent` (the id of the spot it is in; none at the top), and `removed`, the tombstone of one removed. There
  is no table, no step in the library's format, and nothing a sync takes into rows (`SpotTree`, `Spots`).
- **Why the log**, as for loans: a person has tens of spots, not thousands, and every question asked of them
  (a path, the spots inside one, which spot words name) is asked of the whole tree, read once. Moving a spot
  is one field; two computers that each moved or renamed one while apart both hold, and nothing is
  replayed into rows that a rule could refuse.
- **Where a copy stands is a field of the copy**, `spot`, the spot's id: a column of `paper_copies` and a
  field of the entity `copy` in the log, as its edition and note are (ADR 0021). The column is added to a
  library of any format when it is opened (`PaperCopies::withDetails`), with no format step: an Omabook from
  before it reads the columns it knows by name, and keeps and passes on the field it doesn't know (`OpKinds`).
  A search for what stands in a spot (#397) is then one look at a column.
- **A copy stands in the spot its id names, or in the nearest spot above it that is still there.** The id is
  never rewritten when a spot goes: the spot above is found when the copy is read (`SpotTree::standing`). So
  a copy placed on one computer in a spot the other removed meanwhile is never lost, and stands where that
  computer's copies of the removed spot stand. Removing a spot (#397) re-parents its spots and copies the
  same way, by writing where they now are.
- **A tree two computers changed apart can loop** (each moved one spot under the other). Reading the tree
  passes each spot once, so a path is always finite; #397 refuses a move that would loop on one computer.
- **Renaming, moving and removing a spot (#397)** each write the spot's own fields and nothing of a copy,
  but for a removal. A rename writes `name`, a move `parent`; a copy names its spot by its id, so its path
  follows. A move into the spot itself or into one under it is refused (`SpotUnderItself`), and so is a
  rename or a move that would give two spots in one the same name (`SpotThere`). A removal writes the new
  `parent` of each spot directly in it and the new `spot` of each copy standing in it (the spot above, or
  none), and then the tombstone, so that the other computers read the same tree without working it out;
  a copy or spot the other computer put in the removed spot meanwhile still stands in the spot above it,
  found as it is read. Two spots in one may then have one name; they stay two, and are named by more
  of their paths.
- **`spot:` in a search** finds the books with a copy that stands in a spot its words name (its id, or a
  path they are or end) or in any spot under it (`SpotSearch`). A book carries nothing of where its copies
  stand, so whoever searches hands it in beside the books, as `is:lent` is (`Book::Lookups`). A
  collection's rule refuses it (`SpotIsNoRule`): a rule holds the same books for whoever opens the
  library, and spots are on one's own computers only.
- **What names a spot** on the command line and for an agent: its id, its whole path (`Study > Left
  cabinet`, `›` or `>` between the names, compared without regard to case), the end of its path when that
  ends no other path, or the start of its id; more than one is refused with their paths (`WhichSpot`). Two
  spots in one spot are not given the same name here; two computers may still each add one, and both stay.
- **Adding a path adds each spot in it that is missing**, so one command builds a branch of the tree.
- **Personal space only.** `spot` is in the lists of what travels between one's own computers (`Replication`,
  `OpKinds`) and in no list of what a published or shared space takes.
- **Spots and collections stay two trees.** They look alike; a collection carries a rule and is a tenant of
  the graph, a spot carries neither.
- **A scan's photo names the spot it shows by the spot's id too (#399)**: a column of the scan's photos,
  added on opening as a copy's is, and said with each photo in the scan's `photos` field in the log. A copy a
  scan adds stands there; whether a book seen there is a copy that stands there already, one that moved
  there, or a second copy is decided by the scan's rules (`ScanDecision`), which compare the spot a copy
  stands in (`SpotTree::standing`) with the photo's, so a spot removed since is no different there either.
- **No order on a shelf is stored.** A spot holds copies, not their order; a scan's kept photo shows it.

## Alternatives considered

- **A table of spots mirrored into the log**, with numbers: a short number on the command line and SQL joins
  for the paths. It costs a format step, a writer, a fold and a take, and a move made on two computers apart
  would be refused or reordered at take time. A spot is named by its path instead, which a person can type.
- **The spot's path written on the copy** ("Study/Left cabinet"): no rename or move without rewriting every
  copy, and two computers' rewrites would collide.
- **Fixed levels** (room, bookcase, shelf): a box in the attic and a shelf at the office don't fit the same
  levels.

## Consequences

- Writing a spot changes no row, so nothing counts it as a write of the library: a view that shows spots is
  told to look again by whoever wrote one. Placing a copy changes its row, and is counted as before.
- A copy's name uses its spot's name after its edition and its note (`PaperCopies::nameOf`, ADR 0021).
- "Shelf" is never used for furniture: it already says a book's reading status and how the library is shown.
