# 20. Real events are dated from Wikidata, by their name

- Status: accepted (#321); runs on the reference-work seam of ADR 0026 (#442), its rules unchanged
- Date: 2026-11-30
- Builds on: ADR 0015 (timelines branch at an event), ADR 0018 (AI products carry their version)

## Context

A book often names a real event without dating it ("de slag bij Poitiers"), so it was on no calendar and not on
real history. A model's memory of dates can't be checked and is sometimes wrong, and it tells namesakes apart
badly without saying so. A source that can be checked means asking a service outside the computer.

## Decision

- **The model names, the source dates.** Reading a book, the model marks an event the text speaks of as one of
  real history with the name it is known by. The date comes only from Wikidata (point in time, or start and end,
  to a year or finer), looked up by that name, with a link to the item.
- **Only the name leaves the computer**, with the languages it is searched in (the book's and English), and then
  the ids found. No text, title, place or account; no cookies. On unless switched off (`history_lookup`), and
  switched off nothing is asked. A hub looks nothing up.
- **A match is exact**: a label or alias equal to the name, case, accents and a leading article aside.
- **It is placed only where it is clear**: one dated event of that name; or the only one the book's own date
  allows; or the one the model picks, shown the passage the reader has read and the candidates. The model can only
  choose among those or say it can't. Else the candidates are kept, the person is asked, and nothing is placed.
- **Invented and alternate history stay alone** (ADR 0015): nothing is looked up for an event with a time on a
  story's own calendar or on a world's timeline or a branch, nor in a book with a branch off real history that
  wasn't refused. Asked about by hand there, only the person's own choice places it.
- **It is a graph fact of its own** (`history`), revealed where the book speaks of the event: what was named,
  found, asked, chosen or refused, as a small JSON value. So it travels and is cut at the reader's place as every
  fact is, and older Omabooks keep it in the log without reading it. A person's word outranks what was found by
  itself.
- **A looked-up time is marked and comes last**: after what was put in by hand and after what any book says
  (`chronology_order`). It disagreeing with a book's date is a contradiction, shown.
- **What comes back is data**: bounded in size, item ids checked, names and descriptions made plain text, dates
  parsed by the chronology's own rules, links made from the id and never taken from an answer.
- **Books built before** are chronology version 2: the pass of ADR 0018 asks about every event not yet looked at,
  taking only "real" from the answer for one that has a time, and the update looks them up. Its estimate counts
  one request more for telling namesakes apart.

## Consequences

- An event the model didn't mark, or knows by another name than Wikidata does, stays undated; by hand it can be
  asked about under its own name.
- A Julian date is kept as written, marked Julian, on the real calendar, as books write such dates.
- Dates coarser than a year (a century) are not taken. Years before 1 BC are turned into the chronology's count.
- A date already placed stays if a later page shows the book departs from real history; the person refuses it.

## Alternatives considered

- **The model gives the date**: can't be checked.
- **Look up every undated event**: sends the names of invented events, and a namesake would place a fantasy's
  battle in our history.
- **A table of looked-up dates**: would not travel and would not be cut at the reader's place.
