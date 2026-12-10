# Omabook

An ebook library and reader whose books, reading and knowledge stay one's own.

## Annotations

**Annotation**:
Anything a reader adds to a book at a place in it: a highlight, a margin note, book ink or free ink.
_Avoid_: Note (alone), markup, comment

**Highlight**:
A passage of a book marked in a colour.
_Avoid_: Underline, mark, selection

**Plugin mark**:
Words of a book a plugin points out in the reader, with a short text of its own on them: kept on this computer, for that plugin, and no part of the book, its annotations or the graph (`PluginMarks`).
_Avoid_: Annotation, highlight, tooltip (alone)

**Highlight colour**:
One of the five colours a highlight is in, known by its own name (yellow, blue, green, orange, purple) and called what the reader chooses ("Important"); each has a line of its own under the words, so it is told apart without its colour (`HighlightColors`).
_Avoid_: Category, tag, label

**Pen gesture**:
A stroke of the pen over a book's text that means something rather than staying as ink: a line under words, a loop round them or a bar beside lines highlights them; a scribble takes highlights away (`Ink::gestureOf`).
_Avoid_: Ink (for this), drawing, shortcut

**Margin note**:
Words about a passage or place in a book, typed or written by hand, shown beside it.
_Avoid_: Note (alone), comment, annotation (for this kind only)

**Handwritten margin note**:
A margin note written with the pen: its ink is the note, kept as strokes on it; its words are what was read of the ink, searched and shown on request (`NoteRecognition`).
_Avoid_: Ink note, scribble, drawing

**Margin column**:
The strip beside the text where margin notes stand, each at the height of its passage; part of the page's layout, there only when the window has room for it beside a comfortable page (`PageLayout::columns`).
_Avoid_: Sidebar, notes pane, gutter (the space between pages)

**Book ink**:
Handwriting or drawing directly on a page of a book whose pages don't reflow, such as a PDF or a comic.
_Avoid_: Drawing, scribble, ink (alone, which is the notebook plugin's)

**Free ink**:
Handwriting or drawing in the side margins and between the lines of a flowing book, each stroke anchored to the line beside it and drawn beside that line, at its height, however the text is laid out: *margin ink* on the whole line, *line ink* on the words under or over it (`LineInk`, `InkLines`, ADR 0010).
_Avoid_: Book ink (for this, which is on fixed pages), margin note (which is on words chosen first), drawing

**Page region**:
A part of a page of a book whose pages don't reflow, measured across and down in the page's width, so it is the same part at any zoom: where book ink lies on its page, and what a highlight or a margin note on a comic's panel is on, which has no words to find it by (`PageRegion`, `Annotation::area`).
_Avoid_: Area, box, rectangle, selection

**Ink surface**:
Where a pen writes and draws, in Omabook or a plugin's panel: pressure makes the line wider, the pen's other end erases, a palm is ignored while the pen is near (`InkSurface`).
_Avoid_: Canvas, drawing area

**Stroke**:
One line of ink, from the pen touching down to lifting: its points, each with its pressure, tilt and moment, kept as data rather than a picture (`Ink::Stroke`).
_Avoid_: Path, line (alone), scribble

**Highlighter stroke**:
A stroke laid on as one shape, its colour see-through and no darker where the line crosses itself, as a highlighter pen's; ink, not a highlight of the book's words (`Ink::Stroke::highlighter`).
_Avoid_: Highlight (for ink), marker

**Ink batch**:
What an ink surface did between two pauses of the pen, strokes added and removed, kept as one change wherever its strokes are kept; erasing part of a stroke is its removal and its pieces' addition (`Ink::Change`).
_Avoid_: Diff, delta, update

**Recognised text**:
The words of handwriting as a vision model read them, kept with the strokes they came from by the hash of the ink and the model, so it is read once and found by search on every computer (`RecognitionStore`).
_Avoid_: OCR (alone), transcription (for ink)

**Transcript**:
The words of a recording, written out by voxtype or whisper.cpp on this computer or by a transcription server (`Recognition::Result`); each word with its moment where the way gives them (whisper.cpp and most servers do, voxtype doesn't: `timed`).
_Avoid_: Captions, subtitles

**Writing out**:
Making a recording's transcript through the speech-to-text capability, a piece of five minutes at a time, each kept as it is written out, so a long recording stops and goes on where it was (`Transcriber`, `TranscriptStore`). A recording in the library written out reads as a book (`RecordingBook`).
_Avoid_: Transcoding, dictation (that is #148's, as it is said)

**Own server**:
A server what is written and said may be sent to without asking: on this computer, on the tailnet, or at an address the person marked as theirs. Any other is hosted, and is sent it only where chosen twice over: allowed in the settings and asked for (`RecognitionRoute::whyNot`).
_Avoid_: Local server (for the tailnet), trusted server

**Lost annotation**:
An annotation whose passage can no longer be found in its book, kept until the reader places or removes it.
_Avoid_: Orphan, broken annotation

**Annotation layer**:
Someone else's annotations on a book, shown beside one's own, under the name they chose (`MemberNames`) and in their colour, and cut at one's own place: carried by a space whose annotations part is on, switched off one person at a time or all (`AnnotationLayers`).
_Avoid_: Shared highlights, overlay

**Part of a space**:
What a space holds beyond its collection and its books, switched on by name: its graph, questions, ratings, reading, files and annotations. What is one's own is off until one switches it on (`SpaceParts`).
_Avoid_: Section, feature, scope (for this meaning)

**Private book**:
A book of a kind its plugin keeps the person's own (a notebook, `"private"` in its plugin.json): in their own collections and on their own computers, and in no shared or published space unless they let that one book go (`PrivateBooks`).
_Avoid_: Hidden book, secret book, personal book

**Paper copy**:
One physical book one has, of a book in the library: a record of its own under the book, with a number no other copy is ever given. A book has any number of them, beside any number of file formats, and is paper for as long as it has one (`PaperCopies`, ADR 0021). A copy carries only what sets it apart from another copy of the same book: its own ISBN, edition, year, publisher and a note, any of which may be left unsaid. It is called by the first of those that names it: its edition, else its note, else the name of its spot, else "Copy 2" by the order the copies were added (`PaperCopies::nameOf`).
_Avoid_: Paper book (for one copy), physical book, hard copy, edition, the paper flag

**Spot**:
Where paper copies stand: one node of a tree the person builds, of any depth and with any names, such as Study › Left cabinet › Shelf 2, or a box in the attic. A spot has a name and the spot it is in, and no fixed level; it is shown by its path from the top. A paper copy stands in one spot or in none. A spot can be renamed, or moved with every spot and copy in it; removing one moves what stood in it to the spot above, so no copy is lost with a spot, and `spot:` in a search finds what stands in a spot or in any spot inside it. Spots are one's own: on one's own computers and in no shared or published space (`SpotTree`, ADR 0024). Spots and collections are two trees: a spot carries no rule and no graph.
_Avoid_: Location, place (a point in a book), shelf (a book's reading status, and how the library is shown), room, bookcase (for a spot in general)

**Loan**:
One time a paper copy left the house: who borrowed it, the day it was lent, where it was handed over and when it is due back when those were said, and how it ended, returned or written off as not coming back. A loan is of one copy, outlives it, and is one's own: on one's own computers and in no shared or published space (`Loans`).
_Avoid_: Lending (for the record), checkout, borrowing (that is the other direction), rental

**Borrower**:
Who a paper copy is lent to: a name on the loan, not a record of its own. Two names are the same borrower when they differ only in capitals and spaces; the borrowers are the names on the loans there are.
_Avoid_: Contact, person, member, friend, lender (that is oneself)

**Lent out**:
Of a paper copy: it has a loan that has not ended. Of a book: at least one of its copies is. It is worked out from the loans and never recorded; a copy that is lent out keeps its place in the library (`LoanSummary`).
_Avoid_: On loan, borrowed, checked out, away, missing

**Returned**:
How a loan ends when its copy comes back, on the day it did: what the window and the command line say of it, and what a person presses ("Returned"). Taking back is the act (`takeBack`, `omabook loans return`); returned is what the loan then is.
_Avoid_: Checked in, given back, take back (as what the loan is)

**Written off**:
How a loan ends when its copy is not coming back, on the day that was said: the loan ends and the copy leaves the library, as one operation, while the loan stays in the history and the copy's card with the book; a book whose last copy it was stays, as its file, or on the wishlist when it has no file either (ADR 0021). A loan whose copy was removed before is only ended. Writing off is the act (`LoanOps::writeOff`, `omabook loans writeoff`, the tool `loan_write_off`); "Not coming back" is what a person presses in the window, and NOT RETURNED what the card stamps.
_Avoid_: Lost, gave away, write-off (as what the loan is)

**Library card**:
A paper copy's whole history of loans, shown in the book's details as an old lending library kept one in the book's pocket: a row per loan with who had it and the day it went out and came back, stamped. A copy that is gone keeps its card when it was lent (`LendingDesk::cards`).
_Avoid_: Loan history, ticket, record

**Loans view**:
Every loan of the library in one list, a line each, opening on the loans still out, with the ended ones a switch away: where a person answers "who has my books?", and takes back or puts right a loan (`LoansView`).
_Avoid_: Loans list, lending dashboard, borrowers view

**Scan**:
One batch of photos read for books, kept with its photos and its findings: read for the barcodes on back covers, or for the titles on spines by a model that sees pictures, which is trusted for what it reads and asked only for that, a catalog adding to a new book only where it agrees with both title and author. Each photo may show a spot, in which the copies the scan adds stand; scanning a spot again adds no second copy of what stands there, and lists what stands there and was not seen, leaving it be. A scan is open for as long as one of its findings waits, also on another day; closing it dismisses what still waits. A closed scan is kept, and says which books came from it. A scan of spines offers each shelf it saw in a photo as a spot, and makes none unasked.
_Avoid_: Import, capture, session, shelf scan (for a scan of barcodes)

**Finding**:
One thing a scan saw in a photo that may be a book (a barcode on a back cover, or a spine), with where in the photo it is, what was read there, and what became of it: added, as a paper copy, and of a spine whether as read or with a catalog's details; seen, as a copy that stood in its photo's spot already; the same as another finding, seen in an overlapping photo of the spot; waiting for the person to say what it is, or whether a copy that stands elsewhere moved there or this is a second copy, or because no title, or only part of one, could be read off its spine; or dismissed, as nothing to add. A finding that waits is corrected (the person types its ISBN or title, and a sure answer makes it added) or dismissed; one that is added or dismissed stays that.
_Avoid_: Result, hit, detection, match, candidate (a candidate is a catalog's answer)

**Place**:
A point in a book in the book's own terms: its section (a chapter, or a page of a PDF or comic) and how far into it, so it is the same text in any window. Where a book was read to, where the graph met a thing, and where a bookmark is are all places (`BookPlace`).
_Avoid_: Position (alone), location, offset

**Passage**:
A stretch of a book's text that an annotation is attached to: two places and the words between, with a few before and after, found again by its words when the book's layout changes (`Passage`).
_Avoid_: Selection, range, quote, excerpt (the text the graph is built from)

**Stretch**:
A run of about a hundred and sixty words of a book's text, sharing its first and last forty with the stretches beside it, within one section: what the meaning index keeps and a search by meaning finds (`TextStretches`).
_Avoid_: Chunk, passage (an annotation's), excerpt (the graph's)

**Meaning index**:
A book's stretches, each with the embedding a model on the person's own server gave it, kept in the library beside the book and never in the change log; made only for the books asked for (or every book, by a setting) and made again when the book's file changes (`MeaningIndex`).
_Avoid_: Vector store, semantic index, embeddings (for the whole)

## Collections and the graph

**Tenant**:
A top-level collection's own part of the knowledge graph, kept entirely apart from every other: nothing in it is shared with, merged into or read from another tenant.
_Avoid_: Side, book side, partition, scope (for this meaning)

**Relation note**:
What a book, or a hand, says of a relation between two things of the graph, kept with the place it was said at and told only to a reader who has got there (`RelationNotes`).
_Avoid_: Edge comment, remark, description

**Tenant membership**:
Which tenants see a thing, a fact or a relation of the graph, each stored once: those of the books it was learned from.
_Avoid_: Copy, partition, side

**Unfiled**:
The tenant of the books that are in no top-level collection.
_Avoid_: None, default, uncategorised

**Timeline**:
One order of story time that events are on in the chronology: a book's own, a series', a world's, real history (one for the whole library), one the reader names, or a branch. Two books share a timeline when their events are on the same one (`Chronology::Whose`).
_Avoid_: Reveal history, "When it was revealed" (the order a reader learned things in), track

**Branch**:
A timeline that is the same as another, its parent, up to an event and its own after it: the events before the split are shared with the parent, those after are the branch's alone. A branch can branch again (`Chronology::Split`, ADR 0015).
_Avoid_: Fork, copy, version (for the timeline; a Storyteller story's branch is a book, whose timeline is a branch)

**Alternate history**:
A branch of real history: a book's world that is ours up to an event and goes otherwise after it. Its events are never on real history.
_Avoid_: Fiction on real history, counterfactual

**Split**:
The event at which a branch departs from its parent, with the place in a book where that was revealed; neither it nor what comes after shows before it is read.
_Avoid_: Divergence point, fork point, branch point

**Proposed branch**:
A branch the AI recognised while building a book's graph, waiting for the reader to take it or not; until taken it is no timeline, and its events stay in their book's own order (`Chronology::Standing`).
_Avoid_: Suggestion, guess, pending timeline

**Reference work**:
A work about books rather than a book, which Omabook looks the graph's things up in: Wikidata for real history, a fan wiki such as Coppermind for the books it covers. It is asked only about things met in those books, and it ranks below what a book says and what the person put in by hand.
_Avoid_: Source, provider, wiki (alone), external data

**Looked-up fact**:
What a **reference work** says of a thing the books already named, such as another name it goes by, its sameness with another thing, or when or in what order an event happened. It is kept with the place in a book its citation points to, and told only to a reader who has got there; no copied text, only the claim and a link to the page.
_Avoid_: Wiki fact, enrichment, external fact

**Style profile**:
How a book is written, and an author over their books: what is measured from its words here (*the measured layer*) and what a model says of each chapter in set words (*the described layer*), kept as facts of the book's node in the graph, each revealed where its stretch ends, so it is never told past the reader's place (`StyleProfile`, ADR 0016).
_Avoid_: Style skill (a plugin's, made from a profile), analysis, fingerprint, summary

**Owed chapter**:
A chapter a build of the knowledge graph has still to have described: read, in the graph, past those the builds have dealt with. What the graph took in without descriptions is not owed; bringing the book up to date describes it (`GraphDescribe`, #342).

**Measured part**:
A run of a book's chapters or pages measured together, one fact of a style profile's measured layer; the profile up to a place is the sum of the parts that end before it (`StyleProfile::Part`).
_Avoid_: Stretch (the meaning index's), chunk

## AI

**Capability**:
One kind of thing Omabook asks a model to do, chosen on its own: answers, the quick model, handwriting, speech to text, text to speech, embeddings or seeing pictures. Each has its own provider and model, and its own say over whether a hosted one may be used (`Capability`, resolved by `AiRegistry`, ADR 0008).
_Avoid_: Feature, tier (for all seven), task, skill

**Seeing pictures**:
The capability that shows a model one picture with what is asked of it in words, and takes its answer as text: a photo of a shelf, asked which books stand there. It is not handwriting, which is recognition and answers with the words written (`Capability::Pictures`, `AiRegistry::see`, #384).
_Avoid_: Vision (alone), image recognition, OCR, picture recognition

**Provider**:
What does a capability's work: a service (Claude's API, Gemini's, OpenAI's), a subscription through its agent (Claude Code, Antigravity), a server (Ollama, Omarchy's local models, another of the OpenAI-compatible API), a program on this computer (voxtype, whisper.cpp, Piper, speech-dispatcher) or a command; the person's own or hosted, as an own server is (`AiProvider`, ADR 0008).
_Avoid_: Backend, engine (alone), vendor, model (what a provider runs)

**Fallback**:
The second provider a capability uses while its first server can't be reached at all (off, or the laptop away from home), never when it answers with an error: this computer, or another server chosen in its row, by the same privacy rule, with a hosted one needing its own allowance. Omabook goes back to the first by itself once it answers; quick work has none and waits for its server (`AiFallback`, `ServerReach`, #174).
_Avoid_: Failover, backup server, retry (that is another model on the same provider)

**Dictation**:
Saying words into a text field instead of typing them: heard while the person holds the field's microphone or its key (or between two presses), written out by speech to text, and put where the cursor is; or voxtype's own dictation, which types them itself (`Dictation`, #148). A recording is something kept; dictation keeps nothing but the words.
_Avoid_: Recording (for this), voice input, speech recognition (for the whole of it)

**Spoken answer**:
An AI's answer read aloud, to a question asked by dictation: the companion's or one about the library, read by the voice chosen for text to speech and stopped by asking again (`SpokenAnswer`, #149).
_Avoid_: Voice mode, voice assistant, reading aloud (that is a book's)

**Voice command**:
A command said while reading ("next chapter", "go to chapter 5"), heard by dictation and understood by a grammar of the command table in the window's five languages, or by the model for quick work where the grammar doesn't know it (`VoiceGrammar`, `VoiceCommands`, #150). It runs what the command's key runs, or one of the three only said: a chapter by its number, highlighting the selection, and what a word means.
_Avoid_: Voice control, wake word, speech command

## Phones and e-readers

**Serving**:
Offering the library to phones and e-readers over the network: the OPDS catalog that their apps browse and download from, and KOReader's progress sync, each when switched on, only where the person allowed. Off until chosen.
_Avoid_: Sharing (that is publishing a collection), hosting, exposing

**Reach**:
Where Omabook serves: this computer only, the home network (every network the computer is on, unencrypted), or the tailnet. Set in Phones and e-readers or with `omabook serve --reach` (`DeviceReach`).
_Avoid_: Scope, interface, bind address

**Catalog token**:
The password an app gives the catalog, made once and kept in the keyring, also put in the catalog's address (`/t/<token>/opds`) for an app that takes no password. A new one locks out every app with the old one.
_Avoid_: API key, PIN

**Background service**:
The person's own systemd user service, `omabook-serve.service`, that serves with the window closed, from login on; while it is chosen the window leaves serving to it. Which Omabook serves (the window, the background service, or `omabook serve` in a terminal) each says when asked from this computer (`DeviceServing`). Automatic sync has one of its own, `omabook-hubsync.service`, allowed apart.
_Avoid_: Daemon (the hub's), server, system service

## Hub and backups

**Hub**:
An Omabook without a window that is always on and belongs to one person: it keeps their libraries for their computers to sync with, serves them to phones and e-readers, does their background work (the knowledge graph, the meaning index, writing out recordings) and backs them up. Managed only from that person's own computers.
_Avoid_: Server (an own server is an AI's), headless Omabook, NAS, cloud

**Observer**:
Something the owner lets read a hub's report and nothing else, such as a home automation system. It is not one of their computers: it neither syncs nor manages the hub.
_Avoid_: Linked computer (for this), client, viewer, subscriber

**Stopped work**:
A hub's background work after jobs failed one after another for a reason that is the hub's, not a book's: no more are started until a person says to try again, its settings change or a single try some hours on succeeds (`HubStreak`).
_Avoid_: Paused, disabled

**Paused work**:
A hub's background work its owner chose to stop until a time, or switched off, from a linked computer or on the hub (`HubWorkChoice`): nothing failed, and it goes on by itself when the time comes.
_Avoid_: Stopped (that is work that kept failing)

**Set aside** (of a hub's library):
A library in the hub's folder that the hub keeps no more, as its owner chose: not synced, worked on or snapshotted, its folder left as it is, until it is kept again (`HubKeeper::setAside`).
_Avoid_: Removed, deleted, archived

**Hub report**:
What a hub tells an observer: how the hub and its work and backups stand, and what the owner has been reading in one library, private books left out and titles only if the owner allowed them.
_Avoid_: Status (that is what the owner's computers are told), feed, statistics

**Automatic sync**:
A computer syncing its library with a hub by itself, off until switched on for that hub: a little after a change once the window is left alone, on a timer, and when the hub is back in reach; never on battery or a metered connection, nor while another sync runs. A sync that is refused stops it, said once, until the person sees to it (`HubAutoSync`).
_Avoid_: Background sync, live sync, continuous sync

**Snapshot**:
A library as it stood at one moment, kept so it can be gone back to: encrypted, read-only, and one of a series. Only snapshots count as copies of a library; a synced library does not, since a sync carries a mistake to every computer.
_Avoid_: Backup (for a single copy), sync, mirror, replica

**Moment snapshot**:
A snapshot taken just before something that changes much at once (a sync, an import, a tidy, a restore, an upgrade, a bulk change by an agent) or when the person asks, kept a short while and then thinned like the others.
_Avoid_: Checkpoint, restore point, undo

**Thinning**:
Letting older snapshots go by the one fixed rule of what is kept, the same on every computer, hub and destination: every one of 14 days, then one a day, a week, a month, and one of every year for good. Nobody chooses which.
_Avoid_: Prune (restic's word for giving the room back), cleanup, rotation, expiry

**Forgetting a snapshot**:
Letting snapshots go that the person chose, one by one or all those of a library or a computer, after being shown what would go and saying so. Nothing brings a forgotten snapshot back.
_Avoid_: Prune, delete a backup, thinning (for this)

**Unfinished forget**:
A forgotten snapshot still kept at a destination that couldn't be reached when it was forgotten. Kept over a restart, said in the snapshots' status, and forgotten there by the nightly run once it is reached.
_Avoid_: Pending deletion, retry queue

**Library diff**:
What changed in a library between two snapshots, or a snapshot and now, told as the person sees the library: books added or removed, details before and after, notes, highlights and ink, graph facts, notebook pages. Not a list of changed files.
_Avoid_: Changelog, file diff, delta

**Destination**:
Where a hub keeps its snapshots: a second disk of the hub, another computer over SFTP, a storage service, or another of the person's hubs. Three copies on two kinds of medium with one away from home count as backed up.
_Avoid_: Target, remote, repository (restic's word for what is kept there)

**Store**:
What a hub keeps for another of the person's computers or hubs that has it as a destination: that one's snapshots, which this hub keeps and can't read, named by whose they are and their name there. Only the owner removes one, whole; unlinking or forgetting its computer leaves it, as a lost computer's store is what its restore needs.
_Avoid_: Backup (for this), bucket, share, repository (restic's word)
