# 18. Each AI product of a book carries the version it was made with

- Status: accepted (#318)
- Date: 2026-11-29
- Builds on: ADR 0001 (the change log), ADR 0011 (the hub is a peer), ADR 0015, ADR 0016

## Context

AI features learn new things. A book processed before a feature did has no way to gain it but a full
`--again`, nothing says which books those are, and a full re-read overwrites what a person wrote and brings
back what they removed.

## Decision

- **Four features, each with a version** (`AiVersions`): the graph, its chronology, its connections to
  other books and the style description. A version is raised when the feature learns something new, with a
  sentence saying what a book would gain.
- **What a book's product was made with is kept in the change log**: for the graph, chronology and
  connections a field of the book (`ai:graph`, ...), for the style description in each chapter's fact.
  `ai:style` keeps how far building the graph has dealt with descriptions (`to`), and as `older`, of
  version 0, what the graph took in without them (#342): that is behind with no version raised, and a
  graph with no `ai:style` at all is behind as far as it goes. It
  travels with the book (ADR 0001), so another computer takes the result and how far it goes, and makes
  nothing of it again. A product with no record was made before versions were kept: version 1, but 0 for a
  chronology that tells of no time or timeline and for connections never compared. A graph begun now
  records all three, so a comparison nobody asked for yet is no version behind.
- **A book half brought up to date says so in its record**: the older version, up to where the newer has
  taken over, and as far as the older goes. That is the only progress kept, so a stopped run goes on there,
  also on another computer, and a book gone further than its reader is finished as they read on.
- **Only what is missing is asked for where the feature allows**: a chronology by sending the text with the
  names of the events that have no time (`GraphTimesPass`; a stretch without one isn't sent), a style
  description by describing only its older chapters, connections by one comparison. A newer graph reads the
  text again, which brings its chronology along.
- **A re-read only adds** (`GraphKeep`, a graph that keeps to it): nothing there is changed; nothing the log
  says was removed is made again, nor a new relation between two things one was removed from. A merge is
  found again by the folded-in name. `graph build --again` keeps the same, but may give anew a summary the
  model gave.
- **A yes is to an estimate**: a run is given the plan that was shown and sends no request more than it
  counted, and no page past the reader's place then or now. The command line prints the estimate and needs
  `--yes`; the MCP tool needs the estimate's `plan` mark. The window offers it once per set of versions
  (`ai_updates_offered`). The hub doesn't bring books up to date.

## Raising a version (#321 and after)

Add one in `AiVersions`' table and a sentence to `Words::brought`. Every product recorded with less is then behind.
A chronology behind is brought up to date by `GraphTimesPass`, which asks about events without a time; a
version that must ask about others changes which events that is, and a step that asks something besides
the model (a looked-up date) is a step of `AiUpdateWork` beside it.

## Consequences

- A summary the model would now write better is not rewritten by an update.
- A removal is remembered by name, so a thing of the same name in the same book or series isn't made again;
  adding it by hand brings it back.
- Older Omabooks keep the new fields in the log without reading them (#118).

## Alternatives considered

- **A table of versions in the library**: would not travel, and would be a second record beside the log.
- **Read again from the start with `--again`**: sends what needn't be sent and undoes hand work.
