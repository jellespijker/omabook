<!-- Omabook: https://jellespijker.github.io/omabook/index.html -->

******omabook

```
~ $ omabook open
1,468 books  ·  graph grows as you read  ·  ? for keys
~ $
```

# The ebook library that lives on your keyboard.

Omabook is the ebook library and reader for Omarchy. Its knowledge graph links the people, places, ideas and events of every book you read, in the order you met them, and never past the page you are on.

Omabook is a free ebook reader and library for Linux. It runs on Arch and Omarchy, reads EPUB, PDF, FictionBook, Markdown and comics, imports a Calibre library, and keeps a knowledge graph of what you read.

MIT licence · Arch and Omarchy, x86_64 · Qt 6 · version 0.13.0 · [Install](docs/getting-started.html) · [What’s new](whats-new.html)

[Get started](docs/getting-started.html)[Releases](https://github.com/jellespijker/omabook/releases)

[Picture: The shelf as covers, one book selected with its details beside it, collection tabs above.]

The shelf. Press 1 to 5 for covers, spines, carousel, list or stacks.`2`

## One shelf, five ways

Covers, spines, carousel, list and stacks. Each library remembers its own.

[Picture: Books standing on shelves as spines, the selected one pulled out to show its cover.]

Spines (2).

[Picture: A pile of covers per series.]

Stacks (5), a pile per series.`6`

## The knowledge graph

Link ideas, people and places across every book you read.

Omabook is the ebook library and reader for Omarchy. Its knowledge graph links the people, places, ideas and events of every book you read, in the order you met them, and never past the page you are on.

**Each fact with its moment**
What a book says of a person changes as it goes on. Every version is kept with the page it was revealed on.

**Spoiler-safe**
Anything past your furthest page stays hidden, in the picture, the search and what the AI is told.

**Timelines**
Events in the order they happen, not the order you read them. A flashback lands where it belongs, alternate history branches off real history, and a real event a book only names is dated from Wikidata.

**Across books**
Themes, topics and ideas are shared nodes. Dashed lines show what one book echoes in another. One character met across the series of one world is one node, under all their names.

**How it is written**
Sentence length, dialogue, point of view and reading level, counted on your computer; tone, pace and tension from the AI. Never past your page.

**Yours to edit**
Add a thing, rename it, fold two into one. What you put in wins over what the model noted.

[Picture: A chapter with the people, places and things the graph knows marked in color, and the card of one of them.]

In the text, the names the map knows are marked in the color their kind has in the graph. (demo library of made-up books)

[Picture: A book's graph with what it connects to in other books around it, tied in by dashed lines.]

Dashed lines tie a book's things to the other books they echo. (demo library of made-up books)

[How the graph works](docs/knowledge-graph.html)`T`

## Three readers

A student, a reader, a researcher.

### Education

A term of history

Put the course books in a collection called Study. That collection is a graph of its own, so the novels you read for fun never leak into it. Three books describe the same war. Each event goes on real history, so the chronology lines them up on one ruler, by date, with the page where each book said it. Where two books disagree, the contradiction is ringed and says who said what.

### Reading

Back to book three, after a month

Press C and the companion tells you where things stand in under 200 words. Press W for who is who. Press M and the map beside the page shows the people and places you have met, marked in the text itself. Everything stops at your page, so nothing is spoiled, not by the search and not by the AI.

### Research

One idea, forty books

Search knows:“control theory” and finds every book that touched it, because a topic is one node shared by all the books that mention it. Connections across books say whether a passage echoes, contrasts with or answers another. Pages in a notebook link back to the passage. Export the graph as GraphML, Graphviz or Cypher when it is time to write.`,`

## Made for Omarchy

Theme, keys and launcher, the way the rest of the desktop works.

**Follows the theme, live**
Change the Omarchy theme and the shelf, the reader and the graph follow it while the app runs. Light or dark, the colors are the theme's.

**Every key is a file**
Keys, colors, views and panels are files in ~/.config/omabook/, picked up as you save. ? shows the keys as bound now.

**Launcher and voxtype**
It opens from the launcher like any Omarchy app. Where voxtype is installed, it does the dictation and the transcribing.

**The default agent**
Automatic uses the agent you picked with omarchy default agent, and follows it when you switch.

[Picture: The theme picker over the shelf, listing Omarchy themes with their colors.]

Arrow through the themes and the whole window shows each one. (demo library of made-up books)`A`

## AI, a first-class citizen

Local first. Hosted only where you say so.

**A provider per capability**
Seven capabilities, each with its own provider and model. Ollama on this computer first; Omarchy’s local models, any OpenAI-compatible server, a hosted API or a command if you choose.

**Hosted only where you allow it**
Each capability has its own say on whether a hosted provider may be used. Turn AI off and nothing is asked, nothing is listened to.

**Speak and hear**
Dictate a margin note. Ask the companion by voice and hear the answer. Say “next chapter” or “go to chapter 5” in English, German, French, Dutch or Spanish.

**Handwriting and recordings**
Write in the margins with a pen and have it read. Add an MP3 or M4B and it becomes a book you can search by what is said.

**Test every row**
A Test button on each row sends one small real request through that exact provider, server, key and model, and says what happened. A missing model is found on Ollama or Hugging Face, and a second server takes over when the first can’t be reached.

### The seven capabilities

**Answers**
The reading companion, catch-ups, who is who, asking about your library.

**Quick work**
Builds the knowledge graph, tidies the library, judges look-ups, understands voice commands the grammar doesn’t know.

**Handwriting**
Reads ink in margins and notebooks. A server of its own if you want one.

**Speech to text**
Dictation and recordings written out. voxtype first, then whisper.cpp, then a server.

**Text to speech**
Spoken answers and read-aloud, by the voice you choose.

**Embeddings**
Search by meaning across the library.

**Seeing pictures**
Reads the titles on the spines in a photo of your shelf.

[Set up each row](docs/ai.html)`P`

## Plugins

Storyteller writes books. Notebooks holds pages and ink. Barbarian Units shows old measures in metric.

### Storyteller 1.5

Writes you a book. Say what you are in the mood for: it builds a world, invents the people, plans a plot with twists seeded before they pay off, and writes chapter one. The next is written while you read the one before. Everything it writes is original by rule. It is also a worked example of a plugin. [Storyteller docs](docs/storyteller.html)

### Notebooks 1.0

Notebooks of pages on paper: lined, squared, dotted, music staves or Cornell. Write with a pen, type, add pictures and recordings. Handwriting is read, recordings are transcribed, and a page links to the passage you were reading. Export as PDF or Markdown. [Notebooks docs](docs/notebooks.html)

### Barbarian Units 1.0

Marks old and imperial measures in the book you are reading and shows them in metric in a tooltip. The text is never changed. It needs Omabook 0.8.0. [Barbarian Units docs](docs/barbarian-units.html)

[All plugins, found automatically](plugins.html)`O`

## Coming from Calibre

Bring the library, the reading and the plugins.

- Finds your Calibre libraries and offers to import them. Calibre’s folder is only read.
- Every book comes with its curated details, cover and formats, your stars, your place, and the viewer’s highlights and bookmarks.
- Calibre’s metadata plugins are found and used for look-ups. Conversion plugins run through ebook-convert.
- Import again later and it brings things up to date without adding a book twice.

[How the import works](docs/calibre.html)`Z`

## Paper books, too

The books on your shelf, where they stand, and who has them.

**Copies**
A book can have paper copies beside its files, each with its own edition, ISBN and note. Type an ISBN and it is looked up and added.

**Scan a shelf**
Drop a photo on the window. Barcodes on back covers are read, or, with an AI that can see, the titles on the spines. What it can’t settle waits in a review list, beside its piece of the photo.

**Spots**
A copy stands somewhere: Study › Left cabinet › Shelf 2, a box in the attic. spot:Study finds it again.

**Lending**
Lend a copy and the library keeps a card of who had it, stamped the day it went and the day it came back. Overdue says so; never who has it.

Copies, spots and loans are on all your own computers, and in no space you share or publish.

[Paper books](docs/paper-books.html)`Y`

## Phones and e-readers

OPDS, KOReader, and what you read coming back.

- Serves the library, or one collection, as an OPDS catalog. KOReader, Moon+ Reader, Librera and Thorium browse and download from it. A phone connects by a QR code.
- Serves with the window closed, or from the hub, always on.
- Read-only, behind a password, and never a book a plugin keeps private. Off until you turn it on.
- Keeps KOReader’s reading place in step with the library’s, and brings back the highlights, notes and places made in KOReader, on a Kobo or a Kindle.
- Sends a book to a Kobo, Kindle or PocketBook over USB, or mail to a Kindle.

[Set up a phone or e-reader](docs/phones-and-e-readers.html)`C`

## Spaces, and the hub

Share a collection. Keep everything on one always-on computer.

### Spaces

A space is a body of data with an owner and a say over who may write it. Yours is the personal space. A collection you publish is a space with one writer. A household library or a book club is a shared space with several. Each is signed, and a member removed is refused from then on.

### The hub

The hub is an Omabook without a window that stays on, on a home server, a NAS or a Raspberry Pi, as a package or a container. It keeps your libraries for your computers, which sync with it by themselves; builds new books’ knowledge graphs in the background; serves your phones and e-readers; and takes encrypted snapshots every night, copied to a second disk and away from home. You set it up from your own computer, over your own ssh, by a key that opens nothing but Omabook. A home automation system can watch it without being trusted with your library.

It is a peer, not a boss: without it, computers sync directly over ssh.

[Sync, the hub and snapshots](docs/sync.html)
