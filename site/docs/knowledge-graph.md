<!-- The knowledge graph: https://jellespijker.github.io/omabook/docs/knowledge-graph.html -->

# The knowledge graph

Omabook keeps a graph of what you read, in the library’s own database: the characters, places, groups, concepts, items, events, plot threads and themes of each book; the topics beyond the book that it touches; and the books, authors, series and tags themselves.

[Picture: The graph of a library: books, authors and tags on the left, the people, places and ideas of a story on the right.]

Press 6 for the library as a graph. (demo library of made-up books)

## It grows as you read

When you finish a chapter, the model is sent the pages read since last time, with the names of what the graph already holds, and answers with things and relations. A marker with the book says how far that got, so no page is sent twice. It costs AI calls, so it is a setting: *grows as you read* (the default), *only when you ask for it* (`omabook graph build <book>`) or *off*. `Shift+U` builds it for the books you already read. With a hosted AI, several books are built at once; set how many with `omabook graph jobs`.

A [hub](sync.html) builds each new book’s graph in the background, and your computers get it with the next sync instead of building it again.

## Catching up with newer AI

When Omabook learns something new, such as describing style or dating real events, the books built before are behind. Omabook says which, and what they would gain, and shows how many books, requests and tokens it takes before anything is sent. `Shift+N`, or `omabook ai behind` and `omabook ai update`. It never goes past your page, and leaves what you added or changed by hand as it is.

## Never past your page

Anything past the furthest you have read in a book is a spoiler. It is not shown, searched or sent to the AI. The details keep a count, *Later in the book (n)*, and opening it asks first.

[Picture: A novel with its characters marked and the map of the book so far beside the page.]

Press M while reading for the map so far (demo library of made-up books).

## Across books

A character of one series is never merged with one of the same name in another, but a theme or a real-world topic is one node shared by every book that touches it. That is what links your reading together. Once per build of a book, a small request puts its most telling things beside those of other books you read, and notes what connects them: echoes, contrasts with, and the like. They show as dashed lines.

One character met across the series of one author, or of books tagged with the same `world:`, is one node, under all their names, but only where the model says it is the same person. A character of an unrelated story stays its own.

## Timelines

The chronology puts events in the order they *happen*, not the order you read them. `T` on the shelf shows the selected book’s chronology; `Shift+T` while reading shows the open book’s. One lane per timeline on a ruler: the book’s own, its series’, a world several books share, or real history. A real date puts an event on real history, which is how books with nothing else in common meet. Events with no time are listed apart, and contradictions are ringed with where each side was said.

Timelines branch. Alternate history is a branch of real history, the same up to the event where it parts and its own after it, so a novel in which the war ends otherwise no longer mixes its events in with real history. An alternative universe or a reboot is a branch of its world’s timeline, and a branch can branch again.

A real event a book only names, with no date, is looked up by its name on [Wikidata](https://www.wikidata.org) and dated, marked as looked up. Only the event’s name is sent, never the book’s text. Where several events share the name, you are asked. Switch it off with `omabook chronology lookup off`.

## How a book is written

A book’s details, and an author’s page in the graph, show its style: sentence and paragraph length, dialogue, point of view and tense, vocabulary, reading level, chapter length. It is counted on your computer, without AI, and only as far as you have read. As the graph is built, the model for quick work adds the tone, voice, pace, tension, turns and tropes of the chapters you read, in set words that name nothing of the book. `Shift+H` describes the selected book now.

## By hand and by command

`N` adds a thing, `E` edits it, `Shift+M` folds two into one. What you put in is marked as yours and wins. Export with `omabook graph export 12 --format graphml` (also json, dot, cypher).

```
omabook graph find tide --kind concept
omabook graph node 31 --timeline --book 12 --upto 5
omabook chronology --collection Novels --timeline "Real history" --from 1940 --to 1942
```
