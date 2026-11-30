# 16. A book's style is measured here and described in set words, as graph facts

- Status: accepted (#176)
- Date: 2026-11-28
- Builds on: ADR 0003 (tenants), ADR 0005 (codes), ADR 0007 (what is derived from a book's text),
  ADR 0008 (capabilities); the change log of ADR 0001
- Served by: jellespijker/omabook-storyteller#7 (writing in the manner of a book or an author)

## Context

The graph keeps what a book is about, not how it is written. A style profile per book and per author is
to be shown to the reader and given to plugins that write with it. It must never tell more than has been
read, must work without AI for what can be counted, and what a plugin writes from it must take technique
and nothing else.

## Decision

- **Two layers, both facts of the book's node.** A fact of kind `style` is a *measured part*: the counts
  of a run of chapters or pages (words, sentence and paragraph lengths, long words, speech, scene, a
  moving-average type-token ratio, pronouns and verb tenses outside speech, chapter lengths), as JSON. A
  fact of kind `style.chapter` is what a model said of one chapter. Each is revealed at the end of what
  it tells of, so the reader's cut (`GraphContext::reachOf`: all of a book read, nothing of one not
  begun) holds as for every graph fact, and tenant membership follows the book (ADR 0003). Both kinds
  are left out of the graph's timelines, search and layers.
- **Counts, not results, are kept**, so that parts add up: the profile up to a place is the sum of the
  parts before it, an author's the sum of their books' (in one tenant), and what a number means (a
  median, a point of view, LIX) is worked out where it is read and can change without measuring again.
  A book is kept in at most about 60 parts (40 for paged books).
- **Measured with word lists, on this computer.** Point of view and tense come from small lists for
  English, Dutch, German, French and Spanish; a book in another language has neither, nor a reading
  level. They are a rough measure, good over chapters.
- **Described in closed lists.** Tone, voice, pace, turn and tropes are words of fixed lists, tension a
  number from 0 to 10; anything else in an answer is dropped. So a profile can name nothing of a book
  by construction, holds nothing a reader could take as plot, and is told in the window's language.
- **Described as the graph is built** (#342, amending "only on request"), by the quick capability
  (#143), under the graph's consent: while reading, `graph build`, a batch and the hub, unless the
  setting `graph_describe` is off. **And on request**, to describe again too: the button of a book's
  details and its key, `omabook graph style describe`, `style_describe`. Only chapters wholly behind
  the reader are sent (the whole book only by the command's `--all`), of each at most 6,000
  characters, a few chapters a request.
- **What a build owes** is kept in the book's style record (ADR 0018): the chapters past those dealt
  with. One whose call failed or whose answer couldn't be read is asked about again by the next build,
  and the graph is built either way. What was built before this, or with the setting off, is not owed:
  bringing the book up to date describes it, after its estimate.
- **Measured when first asked for**: the window measures a begun book whose details or author are shown,
  beside the window, and keeps it where the graph has the book already (its node); else it holds it in
  memory, so that looking at a book adds nothing to the graph. `omabook graph style measure --all` measures
  and keeps a library. Commands, agents and plugins that only read a book not yet measured measure it in
  memory and write nothing.
  Books only a plugin reads, and books that must be converted first, are not measured.
- **The plugin API** (`omabook.library.style`, `omabook.library.authorStyle`) answers the same JSON as
  the command, cut the same way.

## The change log and other computers

- Facts are written and removed like every graph fact (ADR 0001); nothing is updated in place. A fact is
  told from another by its node, kind, value and book, so a value carries where it ends (`at`), the
  version of the measurement (`v`) and the start of the file's hash (`file`). The same file measured on
  two computers gives the same fact.
- Measuring again removes the facts that came out otherwise. A sync's taking (`SyncTakeGraph`) adds
  facts and removes none, so a computer may hold two measurements: it tells one, of a file it has, of
  the newest version, the latest written (`StyleProfile::of`). Chapters: the latest word of each.
- A fact removed and then said again is written anew in the log, so that it counts again.
- **An Omabook from before** stores these operations and sends them on, and its replay keeps them as
  facts it doesn't read; its taking of a sync passes over facts of a book's node. It shows nothing of
  them but as steps "ahead" of a book node's details after a replay. Should it ever reconcile its log
  against rows it never made, it would record them removed; a newer Omabook keeps its own rows then,
  and measuring again brings one back. No format step is needed.

## Alternatives considered

- **Derived tables outside the log**, as the meaning index (ADR 0007): nothing to sync and no growth of
  the log, but the described layer costs model requests that every computer would pay again, and the
  profile is knowledge with a moment, which the graph already cuts and keeps apart by tenant.
- **A new entity in the log** (`style`), which an older Omabook would hold untouched (#118): safest
  against old versions, at the price of a second store with its own cut, tenancy and sharing rules.
- **Results rather than counts**: parts couldn't be added.
- **Free words from the model** (a sentence on the voice): richer, but it can name a character or give
  away a turn, can't be translated, and a plugin couldn't promise that only technique goes on.
- **A model for point of view and tense**: better, but then the measured layer would need AI.

## Consequences

- A measured novel adds some tens of kilobytes to the log.
- A reader sees a profile grow as parts are finished; a book not begun shows none.
- No space carries these facts, published or shared: they are of the owner's own reading, and a layer
  would not show them.
