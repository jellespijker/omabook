# 25. Reference works are plugins; core keeps the reveal and what leaves the computer

- Status: accepted (#442; specified in #441)
- Date: 2026-12-09
- Builds on: ADR 0003 (tenants), ADR 0020 (real events dated from Wikidata)

## Context

Books are not the only place a world is written down. A fan wiki such as Coppermind knows that Wit is Hoid, and in
what order the Cosmere's events happen, across books a reader owns. A plugin could already write such things into
the graph: `http.get` fetches, and `graph.upsert`, `graph.link` and `graph.branch` write at any place it names. The
graph's promises would then be kept on the plugin's honour: a wiki page has no place in a book, and spoils whatever
it is about; a request can carry anything anywhere. ADR 0020 keeps those promises for one source, Wikidata, in core.

## Decision

- **A reference work is a plugin; its rules are core's.** The plugin knows one work: how to search it, how its
  pages and citations are written, which books it covers. Core keeps the reveal, the trust order, what leaves the
  computer, the tenants and the limits on what comes back. The first plugin is for Coppermind alone; a plugin for
  any MediaWiki waits for a second wiki to show what is shared.
- **It corrects and connects; it doesn't add.** A looked-up fact is about a thing the books already named: another
  name, its sameness with another thing, an event's date or order. Knowledge no owned book states is not taken.
- **Placed by its citation, or not taken.** The plugin answers a citation as the work writes it (a work's title and
  a chapter's label); core maps it onto a book of the library and a section of its contents. What it can't map
  surely, has no citation, or cites a book the library lacks, is left out. A looked-up fact is revealed at that
  place, so it is cut at the reader's place, and is in that book's tenants, as every fact is.
- **Sameness is a placed relation, not a merge.** Two things the work says are one stay two until the reader
  reaches the citation; a merge has no place and would tell it on the first page. Merging stays the person's.
- **Asked only about its books.** A reference work says what it covers (an author, a series, a world); core asks it
  only about things met in those, so no other book's names leave and no namesake is taken.
- **Matched as ADR 0020 matches**: exactly, by a title or another name; among several, the model chooses only among
  them, shown the passage read, or the person is asked and nothing is placed.
- **Core makes the request.** A reference work has no `http` of its own: it names its host in plugin.json and asks
  through a narrow call, which sends only a name, or an id it got back, to that host, without cookies, and bounds
  what comes back. Each work can be switched off, and then nothing is asked. A hub looks nothing up; what was found
  reaches it through the log.
- **It ranks last**: below what the person put in by hand and what any book says; a disagreement is a
  contradiction, shown.
- **The claim, not the text.** Kept are the claim, its citation and a link made from the page's id: no copied prose.
  It travels as any graph fact does, into a shared or published space with its graph part.
- **When**: as a book's graph is built, for things newly met in a covered book; books built before by bringing them
  up to date, whose estimate counts the requests.
- **Wikidata becomes the first, built in.** ADR 0020's lookup moves onto this seam with its rules unchanged, so one
  path keeps them.

## Considered options

- **Plugins write the graph freely** (possible today): nothing to build, but every source keeps the reveal and the
  privacy rule itself, or doesn't.
- **Each source in core**, as Wikidata was: the rules kept, but every wiki's quirks in Omabook.
- **A generic wiki plugin first**: one example's quirks turned into settings.

## Consequences

- The plugin API gains a kind of plugin, its declaration (host, what it covers) and the narrow request call; these
  become part of what a plugin may rely on across releases.
- Identity and order across a series can come only where a wiki cites a chapter; what it says without one stays out.
- As built (#442): the narrow call is two paths the plugin declares, a search with `{name}` and a page with `{id}`,
  which core fills and fetches; the plugin's script only reads what came back (`searched`, `read`), so it never makes
  a request, and an id is sent only when the work's own answer held it. A claim is revealed at the end of the section
  it cites.
