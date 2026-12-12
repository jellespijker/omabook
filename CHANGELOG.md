# Changelog

What each release of Omabook brought. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
`project(omabook VERSION ...)` in `CMakeLists.txt`. What a person sees in the
window is also in the app's own *What's new* (`src/whatsnew.cpp`); keep the two
in step.

Every change that someone using Omabook would notice leaves its line, with its
issue number, in `changes/<issue>.md`, not here: `bin/release-notes <version>`
moves those lines under the release's version.

## [Unreleased]

## [0.14.2] - 2026-12-13

A fix for the package Omarchy builds: it is now rebuilt whenever a library Omabook links changes version, not only Qt. Nothing changes in the window. The library keeps the format of 0.14.0.

### Fixed

- Omarchy's Omabook package is rebuilt when a library Omabook uses changes version, so an update to one of them (the barcode reader's, PDF's, archives') can no longer leave Omabook unable to start (#462).

## [0.14.1] - 2026-12-12

Omabook as a Flatpak. Each release now also has a Flatpak bundle, for distributions other than Arch: it takes its runtime from Flathub, keeps the library where the package does, has restic inside, and runs the optional programs (Calibre, the voices, speech to text, the AI agents) on the computer when it has them. A card no longer comes up for a page that is gone, and a crash report tells a signal sent from outside apart from a crash of Omabook's own. The library keeps the format of 0.14.0.

### Added

- Omabook also comes as a Flatpak, a bundle on each release, for distributions other than Arch. It uses the same library as the package, and has restic inside (#459).

### Fixed

- Closing a book, or changing its layout, while the pointer rests on marked words no longer brings up a card for a page that is gone (#449).
- A crash report now says when another process sent the signal that ended Omabook, so a signal sent from outside is told apart from a crash of Omabook's own (#450).

## [0.14.0] - 2026-12-11

Scans from more than photos. A whole cabinet goes in from a video panned along it: its spines are read in a few sharp frames, a book seen in several counted once, and only those frames kept (at most 40 frames a video; a longer one is refused before anything is read or sent; videos are read with ffmpeg). Books held up to the computer's camera one by one are read for their barcodes and scanned together when the camera closes. And a hub serves a page a phone's browser opens, with a key one of your computers has the hub make, where photos are taken and read as one scan that reaches your computers with their next sync; each photo is made smaller and written anew, without where it was taken, before the hub keeps it. A phone's photos are read for spines with the hub's own AI for seeing pictures, which is set on the hub itself for now. The library keeps the format of 0.13.1. Upgrade the hub to 0.14.0 to send it photos from a phone.

### Added

- Scan a whole cabinet from a video panned along it: `omabook scan start cabinet.mp4 --spines`, the tool `scan_start`, or the video dropped on the window or picked with *Scan Spines…*. A few sharp frames are read as photos, far enough apart that the shelf moved; a book seen in more than one of them is counted once, and only those frames are kept with the scan, without what the camera wrote in them. With `--spot`, every frame shows the video's spot. A video is read in 40 frames at most: a longer pan is refused before anything is read, to be split or panned faster. Videos are read with ffmpeg. (#387)
- Scan books with the computer's camera: `Shift+M` shows what it sees, and you hold books up one by one, the barcode toward it. Each book read is listed as it is read, once however long it is held up; when you are done they are scanned as one scan, as photos of back covers are, and what could not be settled waits in the review list. Only the frames a book was read in are kept, made smaller and written anew like a photo. Where there is no camera it says so. (#388)
- Send photos from your phone to the hub for a scan: the hub serves a page your phone's browser opens, no app needed, where photos are taken a shelf at a time, each in the spot chosen, and read together for barcodes or spines into one scan, which reaches your computers with their next sync. Its address holds a key that `omabook hub phone --new-key` (or the MCP tool `hub_phone_key`) has the hub make and `--revoke` takes away; each photo is made smaller and loses where it was taken before the hub keeps it. (#390)

## [0.13.1] - 2026-12-10

Snapshots you choose to forget, and the graph looked up in a reference work. Snapshots go only by thinning or by your choice: chosen ones are forgotten here and at every destination that keeps a copy, from the command line or the Snapshots dialog, after a dry run that says what would go; a library no longer in use can be forgotten whole, and its snapshots are thinned each night meanwhile; a hub's own snapshots and the stores it keeps for your other computers are listed and forgotten from a linked computer. A plugin can be a reference work, such as a fan wiki, that a book's graph is looked up in: what a page says is told from the chapter it cites, and where a name has several pages you choose which, in the window or with `omabook graph lookup`. A graph build no longer lets a person filed as an idea swallow that person, nor lays names that are none. The library keeps the format of 0.13.0. Upgrade the hub too to forget its snapshots or remove its stores from a linked computer.

### Added

- `omabook snapshot forget <id…>` forgets the snapshots you choose on this computer: it shows what would go first (`--json` for agents) and forgets them only with `--yes`, giving back the room only they took. An id that matches no snapshot or more than one is refused, the newest snapshot of a library in use always stays, and a forget asked while a snapshot is being taken waits for it, saying so (#434).
- The dry run of `omabook snapshot forget` says roughly how much room forgetting gives back at each place, as restic's own dry run tells it (`freed` in its `--json`); a place that can't be reached says nothing of it (#434, #435).
- `omabook snapshot forget` forgets the chosen snapshots at every destination that holds a copy too, matched there by their library and time; the dry run lists each place and what would go there. A destination that can't be reached keeps them as an unfinished forget, kept over a restart, said by `omabook snapshot status` (`unfinished_forgets` in its `--json`), and forgotten there by the nightly run once it is reached (#435).
- A destination named `here` is a destination like any other: forgetting no longer mistakes it for this computer. When a destination is forgotten while a forget there was still to do, the nightly run says that what it keeps stays there, rather than dropping it unseen (#435).
- `omabook snapshot forget --library <folder>` forgets every snapshot of a library no longer in use, here and at every destination that holds a copy, after the same dry run. It is refused, saying why, while the library is one of this computer's or a hub this computer is linked to keeps it for your computers (#436).
- Which libraries are in use is decided the same way everywhere, on the command line and in the Snapshots dialog, by `--library` and by the hub: this computer's libraries and those a hub you are linked to keeps for your other computers. Snapshots now say which library they are to your hubs, so a library whose folder is gone from this computer is still known to be in use elsewhere; one whose snapshots are from before that is refused by `--library` while a hub is linked, and forgotten by its ids instead. A hub that can't be asked is said with its own reason (#436).
- `omabook snapshot destination forget <name>` asks whether to forget the snapshots kept at the destination first, showing them; it leaves them unless you say yes, and says that without the destination's recovery key what stays there can't be opened. `--forget-snapshots` and `--leave-snapshots` answer beforehand, for scripts. `remove` still works as before, and asks too (#437).
- Removing a destination in the Snapshots dialog asks what the command line asks: it shows what is kept there and roughly the room it takes, leaves it unless you choose to forget it there too, and says that only the destination's recovery key opens what stays (#437).
- The owner's computers can forget the hub's own snapshots over the hub session (`snapshots-forget`, a dry run unless it says otherwise); the hub's daemon does the forget, its nightly run finishes one a destination wasn't reached for, and the hub report says how many are still to go where (`backups.unfinished_forgets`).
- `omabook snapshot forget <id…> --hub` (or `--hub=<host>`) forgets the hub's own snapshots from your computer, after the same dry run, printed as this computer's are. `omabook hub status` says the hub's forgets still to do at a destination it couldn't reach, and the hub's `snapshots` answer lists them (`unfinished_forgets`).
- `omabook hub stores [<host>]` lists the snapshots a hub keeps for your other computers and hubs, each with its size and when it was last written; `--remove <computer>/<name>` says what removing one whole would take away, and with `--yes` removes it. The hub's page of computers shows them too, and removes one after asking, by the keys as well: Up and Down go on past the computers to them, Delete asks, Enter removes. Only your own linked computers can see or remove them, and nothing removes one by itself: taking a computer off the hub leaves its snapshots there.
- `omabook hub stores --json` gives each store's `store` name (`<computer>/<name>`) beside its computer and name, as `--remove` takes it (#439).
- The Snapshots dialog forgets the snapshots you choose: tick them in the list (or press Space on one), see what would go on this computer and at each destination, and confirm after the warning that nothing brings a forgotten snapshot back. A forget a destination couldn't take yet is shown there until the nightly run finishes it.
- A plugin can be a reference work: a work about the books it covers, such as a fan wiki, which Omabook looks the graph's things up in as a book's graph is built and when it is brought up to date. What the reference work says (another name, that two things are the same, an event's date or order) is kept at the chapter it cites and told only once you have read that far; `omabook graph node <id> --timeline` and the graph_node tool show the page each such claim came from, as a link to check; two things it says are one stay two, joined by "same as", and a book's own date comes before the reference work's. A thing found by another name of a page, not its title, is that page's only from the chapter that cites the name. Omabook makes every request itself, to the host the plugin names, with only the thing's name in it; a plugin that is a reference work may not use `http`, and switched off it is asked nothing. Wikidata's dating of real events runs the same way, as before (#442).
- When a reference work finds several pages of a name, nothing is placed until you say which it is: `omabook graph lookup` lists what waits and takes your choice (`--pick <id>`) or `--refuse`, as do the MCP tools `reference_waiting` and `reference_choose` (#442).
- Where a reference work found several pages by a thing's name, the thing's details in the graph show them, each with its page to open: choose the one it is, or say it is none of them, as `omabook graph lookup --pick` and `--refuse` do. Nothing of those pages is placed until you say (#451).
- In the graph, another name of a thing, a "same as" relation and an event's "before" or "after" that a reference work's page placed say which page it was, with a link to check it, from the chapter the page cites and not before (#451).

### Fixed

- The snapshots of a library no longer on this computer or on the hub are thinned each night like any other's, so they no longer grow without end; the newest are kept, never all forgotten (#430).
- A person or a thing of a story that a graph build once put down as an idea no longer swallows that person: named later as a character (or an item, a place, a group), the idea is folded into a node of the right kind, which keeps the idea's name among its others. Before, every later mention went into the idea, so main characters went missing from a book's people even after rebuilding it (#452).
- A graph build no longer lays names that are no names: punctuation or numbers alone, a time, a link, a piece of markup, or a word of the answer's own form such as "kind" or "edge", as a thing or as another name of one (#452).

## [0.13.0] - 2026-12-09

A shelf, scanned. Photos of books dropped on the window become paper copies: their barcodes are read, or, with an AI that can see set up, the titles on a shelf's spines, as printed, with a catalog's description and cover only where exactly one work agrees. Copies stand in the spot the photo shows, a spot scanned again gains no duplicates, and what a scan could not settle waits in a review list, each beside its piece of the photo, until it is corrected, dismissed or answered. A hub keeps a scan's photos too, for computers that sync only through it; upgrade the hub to 0.13.0 for that. Besides: a plugin's importer can put a new version of a book's file in place of the one that came in, the graph of several books is built a few at a time when the AI is hosted, and one character met across the series of one author or one world, such as Hoid, is one node in the graph. The library keeps the format of 0.12.1; a scan's tables gain two columns when 0.13.0 first opens it.

### Added

- A photo of a shelf can be read for the titles on the books' spines: `omabook scan start shelf.jpg --spines` (`spines` in the tool `scan_start`) shows it to the model chosen for seeing pictures, your own AI server unless you allowed a hosted one for it, in tiles of about a quarter of a shelf at the photo's own resolution. A title read whole becomes a paper copy of the library's book of that title and author, whose details stay as they are, or else of a new book with the title and author as printed, in no collection. A catalog adds a description, cover and language only where exactly one work it knows agrees with both, and never an ISBN, year or publisher. A spine with no title read, or only part of one, waits for you (#385)
- Each spine that was added says whether it was added as read or with a catalog's details, and `omabook scan findings <scan> --added-as read` or `--added-as catalog` (`added_as` in the tool `scan_findings`) lists either kind to check (#385)
- The shelves a scan of spines saw are offered as spots, and none is made unasked: `omabook scan shelf <finding> --name "Shelf 2"` (the tool `scan_shelf_spot`) makes the shelf that finding was seen on a spot inside the photo's spot, and the copies seen on it stand there (#385)
- A scan's photos can be given the spot they show (`omabook scan start <photo>... --spot "Study > Shelf 1"`, or `spot` in the tool `scan_start`), and the paper copies the scan adds stand there. Scanning the same spot again adds no second copy of a book that has one there; the same book twice in one photo is still two copies, and photos of one spot that overlap give each book once (#399)
- A barcode of a book that has a copy there without an ISBN completes that copy with the ISBN read, and a copy that stood in no spot stands there from then on (#399)
- A book whose copies stand elsewhere waits as "moved, or a second copy?", and is answered with `omabook scan moved` or `omabook scan second` (the tool `scan_finding_answer`). The copies recorded there that the scan did not see are listed as not seen, and left where they are (#399)
- Scans in the window: photos of books dropped on the window, or picked with *Scan Photos…* (`Shift+V`), are read for their barcodes as `omabook scan start` reads them, and how it went is said. What a scan could not add by itself waits in the review list (`Z`), each finding beside its piece of the photo: type its ISBN or its title and press *Add* (*Add the Title as Typed* asks no catalog), or *Dismiss* it. One whose book has a copy standing elsewhere says where, and is answered *It Moved Here* (that copy now stands in the photo's spot) or *A Second Copy*. What you leave waits for another day. A paper copy a scan made has *Show Me Where* in the book's details, which shows the photo it was seen in, dimmed but for the place it was seen. All of it is reached by the keyboard and named for a screen reader (#400)
- A hub keeps the photos of your scans too, and passes them on only to your own computers, never to an observer or anyone else's: a computer that syncs only through a hub now gets a scan with its photos, not just its findings. Each photo goes once (#416).
- A plugin's importer can put a new version of a book's file in place of the one that came in, as Calibre's file type plugins do at import: its answer gives `file`, a file of its own of the same format, and the file that came in goes to the trash. It needs the new `books` permission, which the plugin manager shows before the plugin is approved; a file of another format, from outside the plugin's folder or that is no book is refused, and the plugin is told why (#429)
- Building the knowledge graph of several books (`omabook graph build 1 2 3`, `--read`, `--query`, and Build the graph in the window) works on a few books at once when the AI is hosted, and on one at a time when it runs on this computer. Set how many in the settings, with `omabook graph jobs <n|auto>`, or for one run with `--jobs <n>`.
- One character across the series of a universe: building a book's knowledge graph now shows the model the characters and items of the same author's other series, and of books with the same `world:<name>` tag, that the text names, and joins one only when the model says it is the same person or thing. Hoid in Mistborn and in Stormlight is one node, under all his names; a character of an unrelated story still stays its own.

### Fixed

- In a short window, the highlights pane's "No highlights yet" now scrolls into view instead of being cut off.

## [0.12.1] - 2026-12-09

Where paper books stand, and a hub set up from home. A paper copy can stand in a spot of your own (a room, a cabinet, a shelf, a box), found again with `spot:`; a hub's AI, libraries, background work and backups are set from a linked computer, and work that keeps failing stops and says why; what was read on an e-reader (KOReader, a Kobo, a Kindle) is brought back into the library; and a lent copy that is not coming back can be written off. The library stays in the same format as in 0.12.0. Upgrade the hub too to set it up from a linked computer: a hub of 0.12.0 says what it can't do yet.

### Added

- A hub's AI is set from a linked computer: provider, server address, model and key, with a Test that runs on the hub, in the Hubs panel (*AI…*) or with `omabook hub ai`. Allowing the work to go to someone else's computer says first how many books wait and about how much would be sent, and asks. Only the owner's computers may, each change is recorded with the computer that made it, and keys are never shown back (#329)
- A hub's background work that keeps failing for the same reason, such as an AI server it can't reach, stops after three books instead of failing them all one by one. The shelf, the Hubs panel and `omabook hub status` say why, once, with what to do; *Try Again* or `omabook hub retry` takes it up again, and the hub tries one book every six hours. A book that fails three times for a reason of its own is left alone until then (#329)
- The rest of a hub is set up from a linked computer too, in the Hubs panel (*Libraries…*, *Work…*, *Backups…*) or with `omabook hub libraries|work|backups`: its libraries (make one, set one aside, keep it again), its background work (on or off, which libraries, a pause, what waits, and a yes before more books go to someone else's computer), and its backups (set up, the nightly hour, destinations, and a book put back from a snapshot after asking). A recovery key is shown once and kept nowhere on the way, each change is recorded with the computer that made it, and a hub of an older version says what it can't do yet (#329)
- A paper copy can stand in a spot: a tree of your own, of any depth and with any names (Study › Left cabinet › Shelf 2, a box in the attic). `omabook spots` lists them by their paths and `omabook spots add "Study > Left cabinet"` adds one, with each above it that is missing; `omabook copies set 3 --spot "Left cabinet"` puts a copy there, by the spot's path, the end of it or its id, and `--spot ""` takes it out. The tools `spots_list` and `spot_add` do the same for an agent, and `copy_add` and `copy_set` take a `spot` (#396).
- A book's copies say where each stands, in `omabook copies`, the tool `copies_list` and the book's details in the window, where a copy's dialog offers the spots there are and adds a new one. A copy with no edition and no note is called by its spot (#396).
- Spots and where each copy stands travel between your own computers, and never into a space you share or publish (#396).
- A spot can be renamed, moved with every spot and copy in it, and removed: `omabook spots rename "Left cabinet" "Glass cabinet"`, `omabook spots move "Glass cabinet" --in Attic` (`--top` to the top), `omabook spots remove Study`. A spot never goes into itself or a spot inside it, and removing one removes no copy: its copies and spots go to the spot above it, or, from the top, its copies to no spot. The tools `spot_rename`, `spot_move` and `spot_remove` do the same for an agent, and in the window a copy's dialog opens the spots to rename, move or remove them (#397).
- `spot:Study` finds the books with a paper copy in Study or in any spot inside it, in the window's search, `omabook list`, `omabook search` and the tool `books_search`. A collection's rule refuses it, as spots are yours alone (#397).
- A spot renamed, moved or removed is so on your other computers after a sync, also when the other put a copy meanwhile in a spot since removed: it stands in the spot above (#397).
- A lent copy that is not coming back can be written off in the window: Not coming back, beside Returned in a paper book's details, on the copy's library card and in the book's menu (`Shift+X`), says what it will do to the book and asks first, on today or the day typed, and then ends the loan as written off and removes the copy. The card stays with the book, stamped NOT RETURNED, and a book whose only copy it was stays in the library: as an ebook when it has a file, else on the wishlist (#407).
- A lent copy that is not coming back can be written off: `omabook loans writeoff <loan>` (`--on` a day, today when not given) ends the loan as written off and removes the copy from the library in one go. The loan stays in the history and on the copy's library card, stamped NOT RETURNED, and a book whose last copy it was stays in the library: as its file when it has one, else on the wishlist, so that it can be bought again. What it did to the book is said, and in `--json` as `book_after`. Agents have the tool `loan_write_off` (#408).
- Take back from an e-reader what was read on it (#422): `omabook device take <folder>`, and the MCP tool `device_take`, bring the highlights, notes and bookmarks made in KOReader into the library, on their passages, with the place each book was read to when it is later than the library's, and mark a book finished there as read. Each book is found by its file, or else by its title and authors; nothing is taken twice, one removed since isn't brought back, and the books that aren't in the library are named. `--dry-run` says what would come.
- Taking back from an e-reader (`omabook device take`, `device_take`) reads a Kobo's own reader too (#423): the highlights, notes and dog-ears made in it, how far each book was read and whether it was finished, from its database, which is only read. A database that can't be read is named, and what KOReader keeps on the same Kobo is taken all the same.
- Bring Back from the e-reader in Phones and e-readers (#425): with an e-reader mounted at the folder given there, one button brings the highlights, notes, bookmarks and places made on it into the library, as `omabook device take` does, and says how many books it brought back to and how many it couldn't. The help's page on other devices says how.
- Taking back from an e-reader (`omabook device take`, `device_take`) reads a Kindle's clippings too (#426): the highlights and notes in `documents/My Clippings.txt`, a note joined to the highlight it is on, found by their words in the book with that title and authors. Headers in English, German, Dutch, French and Spanish are read; dates only in English.

### Fixed

- The pen, the mouse and a finger no longer stop answering, now and then, on a page's ink, a chapter's free ink or the pen's gestures over the page: where each of them writes is now worked out in the app itself, not by a script Qt could lose (#360).

## [0.12.0] - 2026-12-04

Paper books. A book can have several paper copies beside its files, each with its own edition, ISBN and note, on all your own computers and in no space you share or publish; a copy can be lent, and the library keeps a card of who had it. Paper books come in by typing an ISBN or from a photo of back covers, whose barcodes are read, from the command line or an agent; reading the spines on a photo of a shelf, and a review of a scan in the window, are for a later release. Omabook now needs the `zxing-cpp` package. The library is brought to a newer format when 0.12.0 first opens it, every book marked paper getting one copy; upgrade all your computers and the hub to 0.12.0 before you sync them again.

### Added

- A paper copy you lend is recorded as a loan: `omabook loans lend <copy> <name>` notes who has it, since when (`--on`), where it was handed over (`--note`) and when it is due back (`--due`), and `omabook loans` lists what is still out and what is overdue as of a day (`--as-of`; `--all` with the loans that ended; `--json` also says how much of each book is out). A copy that is out can't be lent a second time. `omabook copies remove <copy>` and the tool `copy_remove` refuse a copy that is lent out and say who has it, unless told to go ahead (`--lent`, `lent`); the loan is kept either way, as it is when two books are merged. Loans and borrowers' names are on all your own computers after a sync, and in no space you share or publish (#374).
- Loans can be kept up from the command line and by an agent: `omabook loans return <loan>` records that a lent copy came back (`--on` an earlier day), `loans correct <loan>` puts right who borrowed it, the days and the note, `loans remove <loan>` takes one entered by mistake out of the history, `loans borrowers` lists the names lent to, and `loans rename <name> <new name>` renames a borrower on all their loans, merging two names into one. `omabook loans lend <name> --book <book>` lends a book's one copy at home, and says which copies there are when there is more than one. `omabook loans` lists one book's loans (`--book`) or one person's (`--borrower`). With `--json`, a refused loan says why as `{"error", "code"}`. The same is there for agents as the tools `loans_list`, `loan_lend`, `loan_return`, `loan_correct`, `loan_remove`, `loan_borrowers` and `loan_borrower_rename` (#375).
- Lend a paper copy from the window: Lend, in a paper book's details and its menu (Shift+L), asks who borrows it (completing from the names you lent to before), the day (today unless you say otherwise), where it was handed over and when it is due back, and which copy only when more than one is at home. Returned (Shift+G) takes a copy back, today or on an earlier day. While a book is out its pill says "Lent out" and since when, "1 of 2 lent out" when only some copies are, or "Overdue" and the day it was due, in the warning colour; the spines, the carousel and the list say the same, and never who has it. `is:lent` in the search, and "Lent out" in the shelf's filter, show the books that are out (#376).
- A paper book's details show a library card for each copy, as an old lending library kept one: who had it, a stamp for the day it was lent and one for the day it came back, an overdue loan stamped in red and one that never came back stamped NOT RETURNED. A copy that is gone keeps its card when it was lent. The card looks the same in every theme, is written in your desktop's monospace font and language, with days the way your language writes them, and a screen reader reads every row. Lend and Returned under a card lend that copy and take it back (#377).
- Loans (Shift+Z, and in the library's menu) lists every loan of your paper books: the book, which copy when it has more than one, who has it, since when, where it was handed over, when it is due back (overdue said in words and in the warning colour) and, with the ended loans switched on, when it came back. It opens on what is still out; a heading sorts by its column. Choose one borrower to see what they have and had, and rename them there: every loan follows, and a name already in use becomes the same person. A line takes you to its book on the shelf (#378).
- A paper book can be added by typing its ISBN: `omabook isbn <isbn>` looks it up with the metadata plugins that are on and adds it as a new book with one paper copy, in no collection, or as another paper copy of the book when the library has it already, as a file or on paper. `--dry-run` shows what was found and what would be added, and adds nothing. An ISBN-10 or ISBN-13 is taken, with or without hyphens; one whose check digit is wrong is refused. Agents have `isbn_lookup` and `isbn_add` (#380).
- A photo of back covers can be scanned for its barcodes: `omabook scan start <photo>...` reads every ISBN in the photos, looks each up with the metadata plugins that are on, and adds one a catalog knows as a paper copy, of the book when the library has it already, else of a new book in no collection. An ISBN no catalog knows waits as a finding of the scan, and a barcode that is no book's (a price sticker, anything not starting with 978 or 979) is passed over. The photos are kept with the scan in the library's folder, made smaller and written anew, so that where and when they were taken and with which camera is gone. `omabook scan list` lists the scans and `omabook scan show <scan>` a scan's photos and findings, each with where in its photo it was seen. Agents have `scan_start`, `scans_list` and `scan_show`. Omabook now needs the `zxing-cpp` package, which reads the barcodes (#382).
- Seeing pictures is an AI capability of its own, with a row on the AI page (Settings): its own server and model (the AI server unless you give another) or Gemini, its own Test, and its own "allow a hosted service". A photo goes only to your own servers unless you allow a hosted one for seeing pictures, whatever you allowed for answers or handwriting, and never with the AI Off; where nothing can see pictures it says why. Nothing uses it yet: reading the books on a photo of your shelves builds on it. `omabook info --json` and the MCP server's `info` list it as `pictures` (#384).
- Collections can be suggested for the books of one scan: `omabook collections sort --scan <scan>` proposes, for the books that came from that scan and are not yet placed, collections there are or new ones, as the sort of the whole library does, and applies none until you pick them with `--pick` or `--apply`. A scan that is not there, or that brought in no books, is refused and nothing is asked of the AI. Agents give `collections_sort` a `scan` (#386).
- A book can have several paper copies beside its files: `omabook copies <book>` lists them, `omabook copies add <book>` and `omabook copies remove <copy>` add and remove one, and agents have `copies_list`, `copy_add` and `copy_remove`. Every book that was marked paper has one copy; a book is paper for as long as it has a copy, and one whose last copy is removed stays in the library, on the wishlist when it has no file either (#393).
- A book's paper copies are on all your own computers: a copy you add on one is there on the others after a sync, each the same copy everywhere, and in no space you share or publish. A copy you remove stays removed, the last one too; before, a computer that still called the book paper brought it back. Merging two books keeps the copies of both on every computer. A computer on an older Omabook still sees which books are paper, and what it marks paper gets one copy (#394).
- Each paper copy can carry its own ISBN, edition, year, publisher and a note: `omabook copies add <book> --edition 6th --note signed` adds one with them, `omabook copies set <copy> --note "grandfather's"` changes them (an option given empty takes that away), and agents have the same on `copy_add` and the new `copy_set`. A copy is called by its edition, or else its note, or else "Copy 2" by the order the copies were added; `omabook copies <book>` and `copies_list` say that name. What a copy carries is on all your own computers after a sync, the later change winning (#395).
- A book's details in the window list its paper copies, where a single copy is added, changed and removed; Shift+K adds a copy of the selected book. The Paper mark on a cover says how many there are when there are several: "Paper × 2" (#395).
- `omabook isbn` writes the ISBN you typed on the paper copy it makes, with the year and publisher the catalog gave, and a scan of barcodes does the same. A book is found by the ISBN of one of its copies, under whatever title it has (#395).
- A scan's findings can be settled, on the day of the scan or any later one: `omabook scan findings <scan>` lists them, all or those that are `--state waiting`, `added` or `dismissed`. `omabook scan correct <finding> --isbn <isbn>` says what a waiting finding is by its ISBN, which is looked up as `omabook isbn` looks one up; `--title <title>`, with `--author <name>` when you know it, takes the library's own book of that title when it has one, and else asks the metadata plugins that are on, whose answer is taken only when they know one book by it. A sure answer adds the paper copy, of the library's book or of a new one in no collection; otherwise the finding waits on and says why (no catalog knows it, none could be asked, or they know several books by that title). `--as-typed` asks no catalog: a title the library has not becomes a new book exactly as typed, for a book no catalog knows. `omabook scan dismiss <finding>...` says a finding is nothing to add, and `omabook scan close <scan>` dismisses whatever still waits. A scan is open for as long as a finding waits; a closed scan is kept, and `omabook scan show <scan>` lists the books that came from it, each with its copies. Agents have `scan_findings`, `scan_finding_correct`, `scan_finding_dismiss` and `scan_close` (#398).
- A scan is on all your own computers: a scan made on one, with its findings and its photos, is on the others after a sync, and in no space you share or publish. A finding you settle on one computer (corrected into a paper copy, or dismissed) is settled on the others, and each finding that made a paper copy names that copy there too. The photos go as files beside the change log, each checked against what the scan says it holds when it arrives; a hub keeps the scans but not yet their photos (#401).
- Removing a book with a paper copy lent out is refused and says who has it: `omabook remove <book>` and the tool `book_remove` go ahead only when told to (`--lent`, `lent`), and the window's Remove names the loan before you confirm. The loans are kept either way, open until they are ended (#404).

### Changed

- "No paper copy" said of a book (`omabook set --paper no`, the tools' `paper: false`) no longer removes copies that carry details of their own, nor a copy that is lent out: it is refused and says why, and each copy is removed by itself. In the window the "On my shelf" tick is only for a book with no copy, which it gives its first; a book that has copies has them listed in its details instead (#395).
- `omabook isbn` of an ISBN the book already has a copy with adds nothing and says so; `--another` (`another: true` for `isbn_add`) adds a second copy of the same edition. A new book added by its ISBN keeps the year and publisher on its copy, not among its own details (#395).

### Fixed

- A script plugin's `omabook.library.remove(id)` no longer removes a book of its own that has a paper copy lent out: it throws, saying who has the copy, unless the plugin passes `{lent: true}`. The loans are kept either way, as with `omabook remove` and the window's Remove (#405).
- `is:lent` finds the books with a copy lent out in `omabook list` and in an agent's `books_search` too, not only in the window's search. A collection's rule refuses it, as it refuses `knows:` and `notes:`: a rule holds the same books for everyone who opens the library, and who has your books stays on your own computers (#406).
- A shelf filtered to "Lent out" and made into a collection ("Use the shelf's search and filters") gave the rule `is:wishlist`, which holds other books; it now gives `is:lent` (#409).
- The collection dialog says "The rule finds 1 book." in English, not "The rule find 1 books." (#410).
- A loan is put right or taken out of the history in the window: press its row on a library card, or choose its line in the Loans view and Correct…; the Loans view takes a loan back too (Returned), and goes to the book from Go to the book or a second press. A copy lent on two computers while they were apart has both loans shown, on its card, in the take-back dialog and in the Loans view, and each is taken back on its own (#411).
- The lend, take-back and correct forms start on today as your desktop writes a day (10-03-2026 in Dutch) and take a day typed so, as well as 2026-03-10 (#411).
- A lent book's spine says it in a word (Lent out, Overdue, 1 of 2 out), not by its label's colour and outline alone (#411).
- The Loans view has a copy column only when a loan in it is of a book with more than one copy (#411).
- `omabook loans --json` lists under `books` only the books of the loans it lists, by `--book` and `--borrower` too; a book refused for lending is named by its title (#411).
- The window no longer tells you to run a command when a loan can't be found, and says when no library is open rather than that a copy or a borrower is none; why `is:lent` is no collection's rule is said in your language (#411).
- Going to a book the search hid (from the Loans view, say) leaves that book selected on the shelf, instead of moving the selection back to the book that was selected before (#413).
- In a narrow details pane, a long caption of the button that adds a paper copy (German "Weiteres Exemplar hinzufügen") wraps onto two lines instead of pushing the book's title, authors and shelf past the pane's edge (#417).
- In a small window, the Loans dialog's buttons for the chosen loan share one wrapping row with Close, so Close stays inside the dialog in German too (#417).

## [0.11.0] - 2026-12-01

A smaller and quicker Omabook. Measured against 0.9.1 on a made-up library of 1,500 books, with the window drawn off screen: an idle window holds about half as much memory of its own, starting it takes about half the processor time (1.86 to 1.95 times less), its peak memory is about 1.45 times lower, and the file list a sync starts with is made about 3.5 times faster, for about 4% more memory at that step; other commands are 1.1 to 1.35 times quicker. A real library on a real screen was not measured, and numbers there will differ. There is nothing to set up: the library stays in the same format as in 0.9.0, and 0.11.0 syncs with 0.9.x and 0.10.0. Coming from 0.9.x, read what 0.10.0 says first: relation notes changed there.

### Changed

- Opening a library and reading its books takes less time: every command and the window no longer read all books a second time when nothing moved.
- A sync starts sooner: what it says of each book is read once for all of them, and a cover is only read again when its file changed.
- The window needs less memory for a large library: each book is kept once, and what the shelf shows of it is made when it is shown.
- Shelf covers need less memory: each is read at the size the screen shows it in.
- A window left open keeps less memory: what covers and pages took is given back to the system when they are let go of.
- The window opens sooner and needs less memory: its dialogs are made when you first open them.
- The window opens sooner: books are only made ready for plugins when one is installed.
- The window opens sooner: the reading statistics are only counted at start when a goal is set.

### Fixed

- Stopping the window with `pkill`, Ctrl+C in its terminal or a hang-up now quits it as usual, so a book open then is closed and plugins hear of it. The same signal a second time ends it at once.

## [0.10.0] - 2026-12-01

A hub can now be watched without being trusted with your library, and relation notes keep to your place in the books they came from. A home automation system, or anything else you give a key, can read one report of the hub's health and your reading over ssh, and nothing else; there are none until you add one.

**Some relation notes you see today go quiet for a while.** A note kept before this release that another book said has no place recorded, so Omabook can't tell whether it would spoil that book: it shows again once you have read far enough in it. Notes lost before this release don't come back.

**Update all your computers and hubs.** The library stays in the same format as in 0.9.0, and 0.9.x and 0.10.0 sync with each other, but one still on an older release shows notes as before, may keep a different shelf or rating after a tie, and may not say what its plugins keep private, which observers rely on. A sync now stops, naming the plugin, if what a plugin keeps private can't be noted, such as a broken `plugin.json`: fix or remove that plugin and sync again. A hub in a container needs the new image; take `pids_limit` and check `TZ` from the new `compose.yaml`.

### Added

- A hub can have observers, such as a home automation system: each reads one report over ssh, with a key of its own that runs nothing else. It says how the hub, its work and its backups stand, and your reading in one library (current book's progress, books being read, time today and this year, streak, books finished and the year's goal). Add one on a linked computer with `omabook hub observer add <key>`, with `list` and `remove` beside it; titles and the current book's cover go only with `--titles`, and private books are left out of every figure. `hub forget` names the observers the forgotten computer had added, and `omabook hub observer list` and `remove` also run on the hub itself. A hub in a container needs the new image, and its `TZ` set to your time zone. Update Omabook on every computer that syncs with the hub: an older one may not say what its plugins keep private (#335).
- A sync, with a hub or another computer, now stops with the plugin's name when what a plugin keeps private can't be noted in the library, such as a `plugin.json` that can't be read, so such books don't go as any other (#335).

### Fixed

- A relation's notes are kept with the place each was said at, other books' notes and later passages' included, and the window, the command line, the MCP tools, plugins and the chronology show only the latest note you have read up to, never one from further on or from a book you haven't reached.
- A note kept before places were (another book's, or one built by an older Omabook) shows once you have read far enough for it to be no spoiler.
- A note written by hand without a place no longer replaces the note of an earlier place, and shared and published collections no longer carry what other books and top-level collections noted of a relation.
- Two computers or hubs that happened to record a book's shelf, stars or finished day at the very same moment no longer keep different ones for good: each field ends the same everywhere. Libraries this had already set apart agree again at their next syncs once all of them run this version.

## [0.9.1] - 2026-11-30

A small release of two fixes, both worth a look. A window left open for hours could grow to several gigabytes: a sync now holds far less of the change log at once, and the memory background work used is given back to the system when it ends. On a made-up library of 1,500 books and about 90,000 changes, a sync's peak fell from 344–378 MB to 173–182 MB, with 57–69 MB kept after it instead of all of it; this was not measured on a real library or in a live window, and the roughly 700 MB that one real window still held after its free memory was given back by hand is not explained. And an agent over MCP now writes only new files, or into a folder, in your home folder or the temporary folder, never over a file and never in a hidden one. So what you may have asked of an agent before, such as an export or a book copied to a mounted drive or an e-reader, or a space folder there, is now yours to run from the command line, which works as before, and a second invite or snapshot needs a new name or place. This keeps those tools from writing something that runs, but is no sandbox for an agent that can also run a shell or edit your files. There is nothing to set up, your library stays in the same format as in 0.9.0, and computers and hubs on 0.9.0 and 0.9.1 sync with each other; update a hub too, to have it keep less memory. Coming from 0.8.1 or older, read what 0.9.0 says first: the library's format changed there.

### Fixed

- A window left open keeps far less memory, where it could grow to several gigabytes: a sync holds the change log in far less memory, and what a sync or another long job in the background used is given back to the system when it ends (#349).

### Security

- An agent over MCP could write outside Omabook's folders where what is written runs, such as autostart entries, systemd user units and shell start files, and `annotations_export` and `graph_export` wrote over any file. MCP tools now write only a new file, or into a folder, in your home folder or the temporary folder: never over a file that is there, never a hidden file or folder or where one leads. This holds for `space_invite` and `collection_share` too, so a second invite or snapshot needs a new name or place, and a space folder, export or copy on a mounted drive is now the command line's to do. A library Omabook knows is still switched to wherever it is; `sync_run` with `create` takes a folder named from the home folder there; and `book_convert` takes only a format as `to`, which could name any place. The command line works as before, and `omabook spaces invite` has `--keep` to leave a file that is there alone (#346).

## [0.9.0] - 2026-11-30

Books made before can catch up with newer AI features, real events a book only names get their dates, and building a knowledge graph now also describes how the book is written. Fixes close ways a model could be told what lies past your place, and an agent over MCP could write into Omabook's own folders.

**The library's format changes, to 48.** Omabook brings each library up to date the first time it opens it, after keeping a copy in the library's `.backups/` folder (and taking a snapshot first, where snapshots are set up); a library it can't copy is left as it was. An older Omabook can't open an upgraded library: going back means putting that copy back as `omabook.db`, and losing what changed since. Update all your computers and hubs together. A computer and a hub whose formats differ refuse to sync, saying which one to update. Two computers syncing with each other over ssh are not refused, but the one still on an older release doesn't use all that is new and can still make the mistake with relation notes that this release fixes. Notes of relations that were already in your graphs can't be checked, so a model is told them only once you have read as far as that book's graph had been built.

Two things are on until you switch them off, in the settings or from a terminal. Building a graph also describes the tone, voice, tension, pace, turns and tropes of the chapters you have read, which takes a few more AI requests, counted in the estimate (`omabook graph style with-graph off`; a hub follows its own setting). And as a graph is built, or a book brought up to date, the names of real events are sent to [Wikidata](https://www.wikidata.org) to date them, with the languages they are searched in and then the ids it answers with, never the book's text (`omabook chronology lookup off`; a hub looks nothing up). Books built before are not sent by themselves: Omabook offers the update and waits for your yes.

Release packages are now signed; the key is in `share/omabook/omabook-repo.asc`.

### Added

- Release packages and a pacman repository are signed with the key in `share/omabook/omabook-repo.asc` (fingerprint BDF4 BA38 4629 45B4 A8D8 857C 8709 0DF8 1504 E05B), so that pacman can check what it installs (#21).
- Books processed before an AI feature learned something new can be brought up to date: Omabook says which
  are behind and what they would gain, offers it once after such an update, and shows how many books, requests
  and tokens it takes before anything is sent. In the window (the book's details, its graph, the shelf's
  command menu) and with `omabook ai behind` and `omabook ai update`; it runs beside the window, can be
  stopped and goes on where it stopped, never past where you are, and leaves what you added, changed, merged
  or removed by hand as it is. A book brought up to date on one computer isn't processed again on another
  that synced it (#318).
- `omabook graph build --again` no longer brings back what you removed, or replaces what you wrote by hand
  (#318).
- An event of real history that a book only names is dated in the chronology and on the real history timeline, though the book gives no date: its name is looked up in Wikidata as the graph is built, as far as you have read. The date is marked as looked up and its page there is yours to open; where several events go by the name and the text doesn't tell which, you are asked and nothing is placed (#321).
- Only the event's name is sent to Wikidata. Switch looking up off in the settings or with `omabook chronology lookup off` (#321).
- `omabook chronology lookup` dates one event or a book's, and takes your word on which it is; books built before are brought up to date as for other newer AI features (#321).

### Changed

- How a book is written is now described as its knowledge graph is built: while you read, with
  `graph build`, for a shelf of books and on a hub, the model for quick work also says each read chapter's
  tone, voice, tension, pace, turns and tropes, never past where you are. It takes a few more AI requests,
  which the estimate counts; a description that fails leaves the graph as built and is asked for again by
  the next build. Switch it off in the settings, or with `omabook graph style with-graph off`, to build the
  graph alone. Books built before are not sent by themselves: they are listed as behind (`omabook ai behind`,
  *Update with Newer AI…*), offered once, and described when you say so. *Describe Again* describes the
  chapters you read anew (#342).

### Fixed

- What the knowledge graph learned of a book past your place in it is no longer sent to a model with another book: not when a graph is built or books are connected (also by a hub), nor with a question, a catch-up, who is who or a suggestion about the whole library (#332).
- A passage further on in a book no longer replaces a relation's note while the relation keeps its earlier
  place, so a note is not told before your reader's place in the book. Notes already in your graphs can't be
  checked: they are kept, but a model is told them only once you have read as far as the book's graph had been
  built. The library's format goes up by one for it, to 48 (a copy is kept first) (#341).
- `Shift+H` always answers: it has the selected book, or the one you are reading, described, stops that, or
  says why it can't and what to do; for a book described as far as you have read, pressing it again
  describes it anew. While a description runs and its book's details aren't in view, a line says so (#343).

### Security

- An agent over MCP can no longer write into Omabook's own folders (settings, plugins, mods, views, data and
  cache): with a plugin that asks for no permission it could write a mod, which runs without asking, or
  overwrite any file by passing an option among the words searched for in `catalog_export` (#338).
- A plugin search says that it shows what `plugin.json` asks for, not "nothing beyond the library" of a plugin
  whose QML will ask for its interface when installed (#338).

## [0.8.1] - 2026-11-29

A plugin with a panel or a view of its own, written by hand or newly installed, now waits for your approval before it runs: what it shows in the window can do all the window can, using the network and approving plugins included. Plugins that already ran under 0.8.0, Storyteller and Notebooks among them, are allowed without a question and keep working. This closes the way a plugin nobody approved could approve itself or another from its panel, but approval is still no sandbox: a plugin whose interface you approved can do all the window can, an update from where it came from keeps what it was given, your own mods ask nothing, and whoever can run a shell or write your files can approve too. Besides that, asking for help or the version now writes nothing, and plugins hear whether a book is private and that it was closed when you quit. There is nothing to set up, your library stays in the same format, and computers and hubs on 0.6.0 to 0.8.0 keep syncing as before.

### Added

- A plugin hears whether the book being read is of a kind a plugin keeps private: `book.opened`, `page.turned`, `book.closed`, `reader.selected` and `reader.current()` carry `private`.
- A book still open when Omabook quits is closed first, so plugins get its `book.closed`, with a few seconds to pass it on.

### Fixed

- Asking for help or the version writes nothing: `omabook plugin enable --help` no longer approves what the plugins in the folder ask for, and no help, `--version` or `omabook help` writes config.json, the log, reports, a library (with `--create`), a snapshot or the file manager's view.
- `omabook folio --help` prints what it takes instead of doing it.

### Security

- A plugin with QML files of its own (a panel or a view) now waits for your approval too, as asking for its own interface: what runs in the window can do all the window can, such as using the network and approving plugins, so a plugin asking for no permission could approve another from its panel. Panels and views are `.qml` files of the plugin's folder, outside `data/` and not hidden. Plugins that already ran keep working, Storyteller and Notebooks among them, and `plugin_write` (also over MCP) takes a plugin's approval of its interface away again (#331).
- Still not covered: a plugin whose interface you approved can do all the window can, approving included; plugins with QML files that ran before this release were allowed their interface without asking; an update from where a plugin came from keeps what it was given; your own mods (`~/.config/omabook/mods`) run in the window without asking; `plugin_write` leaves a plugin its other permissions, so the script it writes may use them; and whoever can run a shell or write your files can approve too (#331).

## [0.8.0] - 2026-11-29

Plugins can do more: mark words in the book you are reading and say something on them, ask which language Omabook speaks, and be tried on a throwaway library and tested by their own examples. Barbarian Units, which shows old measures in metric, is listed to try. A plugin written into the plugin folder now waits for your approval before it gets the permissions it asks for; this guards against mistakes more than against intent, since a plugin's own panel can still approve from inside the window (#331). Reports change too: in a build given an address to send them to, they are now on unless you turn them off, and each run is counted, not only faults. You are told first, the run that tells you sends nothing, and if you said Don't Send they stay off. There is nothing to set up, your library stays in the same format, and computers and hubs on 0.6.0 to 0.7.1 keep syncing as before.

### Added

- Plugins can mark words in a book and say something on them (`omabook.marks`, in the plugin scripting reference): the words get a dotted line in the reader, and pointing at them, tapping them or selecting them with the keyboard shows the text with the plugin's name, beside what the knowledge graph knows of them. The book is not changed, the marks stay on this computer, and Shift+U hides them (#313).
- `omabook plugin test <name>` runs the examples a plugin ships in its `tests.json` (what to run and what it must answer, input it must leave alone included), each on a throwaway library, says each failure with expected and actual, and exits 1 on any; agents have the MCP tool `plugin_test`, and the scripting reference tells them a plugin isn't done without examples that pass (#314).
- `omabook plugin check` warns, with file and line, of regular expressions that look fine and never match in a script plugin: lookbehind, `\p{...}` and named groups (#317).
- Barbarian Units is listed among the plugins to try (`omabook plugin add barbarian-units`, not reviewed yet): it marks old and imperial measures in the book you are reading and shows them in metric, asks for no permissions and needs Omabook 0.8.0. It has a page in the documentation (#319).
- A plugin can ask which language Omabook speaks (`omabook.ui.language()`), to say its forms in it (#323).

### Changed

- Agents try plugins on a throwaway library: the MCP tool `plugin_run` runs on made-up books, with the plugin's data folder and your settings left alone, unless it is asked for your library; `plugin_check` and `plugin_write` check there too, and `omabook plugin run --scratch` does the same from the command line (#315).
- docs/privacy.md says that Sentry would work out a country, region and city from a sender's address and that Omabook's project removes it; a report now carries a place that names none, so that Sentry has no reason to look one up (#325).
- Reports are now on unless you turn them off, in a build given an address to send them to, and each start is reported too, not only faults: the release, when the run started, how long it lasted, whether it ended well, crashed or logged an error, and the install's random id, so that the maintainer sees how many people use Omabook and how soon a release reaches them. The window and the MCP server are counted each run, commands at most once a day. A note in the window, or once in a terminal, says so first, and the run that tells you sends nothing. If you said Don't Send, they stay off; every way of turning them off still works, and now stops the counting and the id too (#326).
- A crash report now carries the names of Omabook's own functions on the stack, so that a crash in a build whose debug symbols were never uploaded can be read too: words of the program's source code, looked up by the next start of the same build, beside the addresses it already sent. The program is somewhat larger for keeping them. The releases also give Sentry the debug symbols of Qt and the system libraries (#327).

### Fixed

- A plugin's form: radio buttons stand beside their words; Tab leaves a text area and reaches the buttons; Ctrl+Enter sends the form; the scroll bar no longer covers fields; a tick's help shows with the keyboard on it and after a long press; what was filled in is kept when Escape leaves the form; screen readers are told what each field is; and choices to tick can stand in named groups (#320).
- A click on an entry of a menu or list that pops up no longer also reaches what is under it. Picking a command from a book's right-click menu, such as its chronology, details or removing it, could select the book under the menu and run on that one instead (#322).
- A margin note removed elsewhere while you edit it on its card now always shows what you typed, to copy, instead of sometimes saying nothing (#324).
- In a plugin's form, the arrow keys move between radio buttons, which are one Tab stop; the rows are tighter under a mouse; and the warning and a focused field's label read in themes with faint colours (#330).

### Security

- A plugin written into the plugin folder no longer starts with whatever its `plugin.json` asks for: one that asks for a permission, or for one more than you approved, stays off until you approve it in the plugin manager or with `omabook plugin enable <name> --yes`. A program plugin counts as asking for one. The MCP tools can't approve, also not by installing or updating a plugin (`plugin_update` no longer takes `approve`), and `omabook plugin install` and `add` switch such a plugin on only with `--yes`. Plugins you already had keep working, and so do those you install in the window (#316).
- This guards against mistakes more than against intent: a plugin's own panel can still approve from inside the window (#331), and whoever can write your files can approve too (#316).

## [0.7.1] - 2026-11-29

A small fix: in a narrow window, long captions in the settings are no longer cut off. There is nothing to set up, your library stays in the same format, and computers and hubs on 0.6.0 or 0.7.0 keep syncing as before.

### Fixed

- In a narrow window, the long captions of the check boxes in the settings wrap onto a second line instead of being cut off (#310).

## [0.7.0] - 2026-11-29

Omabook can now report its crashes and serious errors, in a build that was given an address to send them to. This release was given none, so it sends nothing, sets nothing up and asks nothing: the settings and `omabook reports` say so. When a later build can send reports, it says what one holds and waits for your answer first; a report never holds book text, titles, file names, notes, names or paths, and `docs/privacy.md` lists everything it does hold. There is nothing to set up, your library stays in the same format, and this computer and a hub still on 0.6.0 keep syncing as before.

### Added

- Crash and error reports of the window, the commands and the MCP server, in a build given an address in Sentry's EU region to send them to; any other build sends nothing and sets nothing up. Reports hold versions, where it crashed and the program's own technical words, never book text, titles, file names, notes, questions, names, paths or addresses (#16, #17).
- `omabook reports` says whether reports are sent, turns them on and off, shows exactly what the last one held (`--show-last`) and renews the install's random id (`--reset-id`); `OMABOOK_NO_REPORTS=1`, `DO_NOT_TRACK=1` and `"reports": false` turn them off too (#16).
- Where a build can send crash reports, the first window says what one holds and asks, with Send Reports and Don't Send as equal buttons, and nothing is sent before the answer; the settings have the switch, the last report and a new install id. `omabook help reports`, the README and docs/privacy.md say what is sent and what never is (#18).

## [0.6.0] - 2026-11-28

Omabook now shows how a book is written: a book's details, and an author's page in the knowledge graph, tell of sentences, dialogue, point of view and reading level, counted on your computer without AI and only as far as you have read, with the AI adding tone and tension when you ask. Plugins can show and draw the pages of a PDF, `--screenshot-view` takes a picture of one view of the window, and a relation you wrote by hand in a collection's knowledge graph reaches your other computers in that collection, with its note. There is nothing to set up, and your library stays in the same format. Update your computers and your hubs together: relations written and synced before arrive right at the next sync after both ends are updated. No hub image was published for 0.5.4, so a hub goes from 0.5.3 to 0.6.0. An update of a plugin that newly asks for the `files` permission, to read PDFs, waits for your yes.

### Added

- Style profiles: a book's details, and an author's page in the graph, show how it is written, never past where you have read: sentence and paragraph length, dialogue, point of view and tense, vocabulary, reading level, scene and summary and chapter length, measured on your computer without AI (#176).
- Describe with AI, in a book's details, has the model for quick work add the tone, voice, pace, tension curve, turns and tropes of the chapters you have read, in set words that name nothing of the book (#176).
- `omabook graph style` and the MCP tools `style_book`, `style_author` and `style_describe` read, measure and describe style profiles; plugins have `omabook.library.style` and `omabook.library.authorStyle` (#176).
- `omabook --screenshot <file> --screenshot-view <view>` takes a picture of one of the window's views (graph, chronology, settings, settings/ai, a plugin's view as `<plugin>/<view>` and more), offscreen too (#205).
- Plugins can read and draw a PDF's pages, with the `files` permission: `omabook.pdf.info` says each page's size, `omabook.pdf.render` draws one as a PNG, the `PdfPage` item shows one in a plugin's view, sharp at any zoom, and `omabook.pdf.copyBook` copies a library book's PDF into the plugin's own folder (#304).

### Fixed

- The hub's container, stopped or updated, no longer now and then ends the hub before it has let go of its libraries (#308).
- A relation written by hand in a collection's knowledge graph reaches your other computers in that collection, with its note, also one with an author, series or tag the other computer had nothing of yet, or between two of them. Relations synced before arrive right at the next sync (#306).
- A relation or a fact removed and written again stays when the change log is read anew or synced, and one removed a second time stays removed (#306).

## [0.5.4] - 2026-11-28

Mostly fixes, and one change to look at: `--library` no longer makes a library where there is none, so a script or an agent that starts one this way has to add `--create`, and so does `omabook sync <computer>:<folder>` into a folder without a library. Searching now finds a book without its accents typed, a change made elsewhere is said before you save over it, a name you gave a thing in one collection's knowledge graph syncs to that collection, and a hub's container comes back after an update. Update your computers and your hubs together, before you sync: a computer still on 0.5.3 does not take `--create` from a sync, so such a sync with it fails (without `--create` it makes the folder as before), and one still on 0.5.3 can't start a library on an updated computer, so make it there first with `omabook list --library <folder> --create`. A hub with Tailscale SSH on can't be linked to: run `tailscale set --ssh=false` on it, or reach it by an address its sshd answers on.

### Changed

- A folder named with `--library` that holds no library is refused, so a mistyped name no longer makes a new, empty library there; `--create` starts one: `omabook list --library <folder> --create`. The window says the library isn't there and offers to start one, and the MCP server says so. `omabook sync <computer>:<folder>` into a folder without a library needs `--create` too (`create` over MCP), and an empty `folder` given to `library_switch` is refused rather than taken for the folder the server runs in (#248).

### Fixed

- Saving a book with an empty title says that a book needs a title, instead of doing nothing or keeping the old one without a word (#235).
- Searching the library finds a book without its accents typed: "uber" finds "Über", in the window and with `omabook search` and `omabook list` (#236).
- A language is found under one code: books from Calibre and files with three-letter codes come in with two ("eng" as "en"), and `lang:en`, `lang:eng` and the shelf's language filter find both, books you already have included (#237).
- A picture after a heading starts on a line of its own instead of being drawn beside the heading (#238).
- A picture a book doesn't hold shows its description instead of nothing (#238).
- `omabook serve`, run while another Omabook serves already, no longer prints a token that is refused: where it can't know the other's token (without a keyring, or beside a hub) it says so (#239).
- Without a keyring, `omabook serve` says that its token changes at each start (#239).
- `omabook snapshot restore --book` takes a book's number too, a removed book's as the snapshot has it (#240).
- A snapshot repository that isn't there and a password that doesn't open it are said in plain words, not as restic's JSON, in the command line and the Snapshots panel (#240).
- A command's usage line names the command (#241).
- `omabook export` of a book whose file is gone from the library says so, instead of blaming the destination (#241).
- `omabook open` of a number the library has no book of says so in the window, and of a file that isn't there says there is no such file (#241).
- Two imports of the same Calibre library at the same time add each highlight, note and bookmark once (#246).
- Changing a collection, a thing of the knowledge graph or a margin note that a sync, a command or an agent changed meanwhile says so before anything is saved over it, with the other change there to take, as the book dialog does. One removed meanwhile is said, and what you typed stays there to copy (#249).
- While `config.json` can't be read, the other libraries' folders in the file manager Folio are left where they are (`omabook folio libraries` could take them away), and a library's knowledge graph stays laid out as it was, also where you keep it as one for the whole library (#250).
- Linking to a hub on a computer with Tailscale SSH on says why it can't work and what to do, and leaves the hub's `authorized_keys` as it was, instead of failing with "The hub takes no request called hello" (#252).
- A thing renamed by hand in the knowledge graph of one top-level collection is now called so on your other computer too after a sync, there in that collection alone. A summary or another name written there by hand stays in that collection as well, instead of reaching every collection on the other computer. Renames a sync had already brought over show at the next sync after updating both computers (#305).
- Renaming a thing back to a name it had before, or saying the same of it again, no longer records it as removed in the change log (#305).
- The hub's container no longer restarts again and again after an update with "the library is kept by the hub": a hold left behind by a hub that has stopped is now told from a running one by the lock on its file, not by a process number another program may have by then, and the hub lets go of its libraries as it is stopped (#307).
- A command run in another container that shares a hub's libraries is now kept out of them while that hub runs, whatever the two containers' process numbers are (#307).

## [0.5.3] - 2026-11-28

Mostly fixes, many of them keeping your books safe: nothing is deleted where no trash folder can be made, a tidy keeps what only the folded copy had, a library that can't be written to, is on a full disk or was started over an older one's folders loses nothing in silence, and a sync keeps the details you changed and carries a book you added again. A hub takes your computers again after they were paired, and snapshots open on a new computer with their recovery key. Install it on every computer, and the hub, before you sync. If you use a hub, then run `omabook hub status <hub>` once on a computer that is still linked, before you link another.

### Fixed

- In a low or narrow window the edit dialog now keeps why Save did not save in sight, beside its buttons: that the book was changed elsewhere meanwhile, with Take the Other Changes, or that the number in the series is no number. Before, they were below the part of the dialog in view, and pressing Save again wrote over the other change unseen (#257).
- Reports of books that did not come in wait until you close them: a file refused when Omabook was opened on it, books of a Calibre library that were left out, and a book that was added but can't be read here. `omabook open` on a folder says all that went wrong, not only the first thing (#258).
- A library whose database can only be read is said to be read-only, as a read-only folder is, instead of opening and quietly keeping no bookmarks, notes or reading places. A bookmark or margin note the library does not take is said not to be kept, and the note's words go to the clipboard. A book is not moved to the trash while its removal cannot be recorded (#259).
- `omabook find` says why a read-only or damaged library can't be opened, instead of saying that the library has no such book (#260).
- When the library's drive goes away while a book is being read, the reader says that the library can't be found, with the way back, instead of showing blank chapters (#261).
- A mail port that can't be one is said in the Phones and e-readers panel only, no longer under every book's details, and goes once a valid port is entered (#262).
- A book's or annotation's number that is no number, such as `abc` or `1.5`, is said to be no number instead of being taken for 0 (#263).
- `omabook set --series-index ""` (an unset variable of a script) is refused like an empty rating; `--series-index 0` takes the number away (#263).
- Damaged Kindle, Word, OpenDocument, DjVu, rich text and plain text files are refused with the reason instead of being added without a word. A comic none of whose pictures can be shown is added with a note, and opening it says so instead of showing blank pages; so is a Word file protected by a password (#264).
- A book's spreads follow the language the library says it is in, so a text file or a mistagged EPUB set to Arabic has its first page on the right. A comic marked as a right-to-left manga reads that way (#265).
- A message that waits to be closed can be closed with Escape (#266).
- A folder of Markdown files can be added as a book by a relative path, with or without a slash at its end (#267).
- Settings and Filter stay one click or tap away at every width: where the header has no room for them in words, they stand there as drawings, on a touchscreen too. With a mouse, which had no Settings button at any width, a gear at the end of the header opens them. On a touchscreen the other buttons now give way one at a time as the window narrows (#268).
- On a touchscreen the reader's button at the bottom right has a ground and an edge of its own: it is easy to see over a white PDF page or a comic, and the words of a narrow page no longer show through it (#269).
- Find in book no longer says "200 places" as if that were all of them: where the text has more, it says so, and Show All lists every one (#270).
- Shift+N writes a margin note on words already selected with the keyboard (V), instead of doing nothing (#271).
- A book's stars can be set from the keyboard in the edit dialog: Tab reaches them, Left and Right take one off or add one, and 0 to 5 set that many (#272).
- Importing a Calibre library again after an import that was cut off no longer brings the highlights, notes and bookmarks of the books already imported a second time (#273).
- On a computer without a keyring, `omabook koreader serve-as` and `login` say the password can't be kept and fail, instead of saying KOReader can log in; `omabook serve --koreader` says when KOReader's sync has no password (#274).
- With a `config.json` that can't be read, the MCP tools that run a command, such as `reading_format_set` and `reading_site_disconnect`, fail and say the change wasn't saved, instead of reporting success (#275).
- A reading place, bookmark or highlight from Calibre that is past the book's last section comes in at the last section (#276).
- A Calibre import names each part of `metadata.db` that can't be read, such as its authors or highlights, instead of bringing the books without them in silence; books imported before keep their shelf, stars, finished day and place (#277).
- `omabook add --json` on a Calibre library lists the books that weren't imported, each with why, and `calibre import --json` names each of them once under `not_imported` (#278).
- A library on a full disk is said to be on a full disk, with what to do, instead of "disk I/O error", and so is a book there is no room to add. A book is not removed while its removal cannot be recorded (#279).
- A library started in a folder that holds an older library's books no longer writes over their files: a new book gets a folder of its own, and a file in the way of one is left as it is (#281).
- An empty `omabook.db` where there was a library is said to be that, with how to restore it, instead of becoming a new library with no books (#281).
- `omabook snapshot restore <id> --book` for a copy a tidy folded away says that it is no longer in the library and how to have it back, instead of "Nothing to put back"; a title two books of the snapshot have is followed by their ids and which of them left the library (#282).
- Tidy no longer drops what only the folded copy of a book had: its description, tags, publisher, ISBN, series and other details move to the copy that is kept. Where the two copies say different things, tidy names what would not be kept, leaves the pair unticked, and `tidy --apply` leaves it for you to pick by its number (#282).
- The window's Tidy takes a moment snapshot first where snapshots are set up, and changes nothing when none can be taken. A copy with no file is no longer listed as "()" (#282).
- A hub takes its owner's computers again after pairing changed who they are (#283): a computer unlinked and linked again, or another computer synced with one of yours, was refused as someone else's. Update the hub and the computers, then run `omabook hub status <hub>` on a computer that is still linked, once, before linking the others. A computer that never synced with one of yours is still refused: sync it with a linked one first (`omabook sync <computer>`), which the refusal now says.
- Adding a file on a second computer no longer replaces the details you changed for that book on another (#284): what an import reads from a file now counts as older than anything typed, so the next sync gives the new copy your details. Where two imports of one file differ and nobody typed anything, the sync leaves both and lists the book as undecided. Update the computer you add files on; books it imported before the update keep the time they were imported at.
- Where no trash folder can be made, on a disk or share whose top folder you can't write, Omabook no longer deletes files while saying they went to the trash. Removing a book, folding a duplicate in a tidy, a removal arriving by sync and moving a library to the trash are refused there, say why, and leave everything where it was. To delete a book there for good, delete its folder yourself, then remove it (#285).
- `omabook add` refuses a cover or a `--meta` file it can't read, a number in the series that is none and a `--to` that is no book's number, instead of adding the book without them or naming book 0 (#286).
- The day a book was finished has to be a date, such as 2026-03-01: the command line, the MCP tool and the edit dialog refuse anything else (#286).
- KOReader's progress sync, served by Omabook or a hub, refuses a place without a percentage from 0 to 1 instead of setting the book back to its start (#287).
- The BibTeX catalog writes `&`, `%`, `$`, `#`, `_`, `~`, `^` and backslashes as LaTeX takes them, and a book whose title and author are in another script gets a key such as `book9` instead of `-9` (#288).
- A script plugin that can't load, such as one whose script doesn't parse, is not installed or switched on: `omabook plugin install` and `enable`, `omabook plugins enable` and the MCP tools say why and fail. A plugin whose name is written as a path is not installed (#289).
- A book you removed and added again syncs again (#290): where it was removed and added again, on the computer that removed it or on one the removal had reached, the next syncs carry it to the hub and your other computers, also for books already stuck that way, unless the library has tidied its change log since. Update the hub and your computers.
- A sync no longer says both libraries are in step when a book was removed on one side and kept on the other because it was changed or added there since (#290): `omabook sync`, its dry run and the window name or count those books (`kept_here`, `kept_there` in `--json`).
- A sync with a hub now takes a moment snapshot of your library first, once snapshots are set up, whether you start it with `omabook hub sync`, with Sync Now in the window or automatic sync does (#291), as `omabook sync` did; a sync that can't take one says so and goes on.
- Snapshots kept on a second disk, or anywhere else, open on a new computer with their recovery key (#292): `omabook snapshot setup --repository <where> --recovery-key`, or the recovery key field in the Snapshots panel. `omabook snapshot list` names the libraries whose snapshots are there, and nothing that was there when you opened them is thinned from this computer. A destination has a recovery key of its own.
- A dry run of a sync says how many bookmarks and highlights, and collections, it would update on each side, instead of saying both libraries are in step (#293).
- A hub with no library yet says so, and how to make one, instead of "The hub keeps no library called ." (#294); `omabook hub status` and the Hubs panel say it too. On a linked computer, `omabook hub computers` lists its hub's computers. Update the hub.
- A sync cut off because the hub stopped now says the session with the hub ended, instead of that there is no room on it, and a hub that starts again clears the half-sent files such a sync left (#295). Update the hub and your computers.
- With the snapshots' password missing, Omabook says so and how to give it back, instead of that snapshots were never set up, and a sync that goes on without a snapshot says why (#296). Until the password is back, a hub takes no sync and a library in an older format is left as it is, as whenever a snapshot can't be taken.
- After a book is put back from a snapshot, or that is undone, "What changed" is compared again, instead of showing the old differences and offering to put the book back once more (#297).
- The Snapshots panel's filter shows its choices whole: "All snapshots" is no longer cut off (#298).

## [0.5.2.3] - 2026-11-28

0.5.2.2 kept a hub from emptying collections, but a book you put back in one afterwards was taken out again at the next sync. This version keeps it in, and puts right the collections you refilled the first time it opens your library. Install it on every computer, and the hub, before you sync.

### Fixed

- A book put back in a collection after another computer, or a hub, took it out stays in at the next sync, instead of being taken out again on every computer. Collections refilled after #280 are put right the first time a library is opened with this version (#300).

## [0.5.2.2] - 2026-11-27

A hub's first sync with a computer no longer empties its collections. If a hub sync emptied yours, put the books back from a backup of the library taken before it, with `omabook collections include`, before you sync again.

### Fixed

- A computer's first sync with a hub no longer takes every book out of every collection. The hub is sent a library's collections before their books, and it logged each book it didn't have yet as taken out, which then emptied the collections on every computer that synced with it. Collections emptied this way can be filled again from a backup of the library, with `omabook collections include` (#280).

## [0.5.2.1] - 2026-11-27

### Fixed

- A file that is no book is no longer added (#226): an empty one, one that is damaged or cut short, a text file named `.pdf` or `.cbz`, or a comic without pictures is refused with the reason, whether it is added in the window, opened from the file manager, added with `omabook add`, by an agent or by a plugin. A book protected by DRM or a password is added with a note that it can't be read here.
- A library that is read-only or whose database is damaged now says so, with what to do (the permissions, or restoring from a snapshot or a copy in `.backups`), instead of saying another program is setting it up (#227). Commands that read a book, such as `omabook text`, give that reason instead of saying there is no such book, and `omabook snapshot list` lists the snapshots of a library that can't be opened.
- A book removed while you read it, by the command line, an agent, a sync or the window itself, now says that it was removed and that its files went to the trash, with the way back to the library, instead of turning blank (#229).
- Bookmarking it, removing a margin note in it or changing its layout no longer says it was done when the book is gone (#229).
- A number that is none no longer becomes 0: a series number, rating or reading place typed or given as `three` or `abc` is refused and nothing changes, at the command line, in the book's edit window, over MCP and from a plugin (#230).
- A reading place, bookmark or annotation can no longer be put past a book's last section (#230).
- Options such as `--limit`, `--pick`, `--upto`, `--port` and `-n`, and a mail or serving port typed into the settings, say so when they are given something that is no number, instead of acting on 0 or a default (#230).
- A line of preformatted text too long for the page, such as a long line of code, wraps onto the next in both layouts instead of being cut off; the listing's own lines and indents stay as they are (#231).
- A right-to-left book (by its pages' direction, else its language) reads right to left whatever language the window is in: the first page of a spread is on the right, Left, a swipe or a tap on the left edge goes forward, and the margin notes stand at the left (#232).
- The message at the bottom of the window goes by itself after the time it takes to read it, and no longer stays over the page or the shelf (it is held while the pointer rests on it). What went wrong while adding books, syncing or tidying stays, with a button to close it, until you open or close a book (#233).
- The hub's container image is published again, for x86_64 and aarch64: the aarch64 build started from the x86_64 Arch Linux image, which failed and kept 0.5.2's image from being published (#253).
- A computer whose ssh agent holds the key that links it to a hub (gnome-keyring's agent takes in every key in `~/.ssh`) reaches the hub again after `omabook hub add`, instead of every request being answered by that key with "This key links a computer to the hub and does nothing else": Omabook's own key for the hub is offered without the agent (#254).
- A book whose details were written into its EPUB keeps its id and the file it came in as when a sync sends it to another computer or a hub, or fetches it from one. Before, the hub took it as a book of its own, and your next computer to sync with the hub would have got it twice (#255).

## [0.5.2] - 2026-11-27

The hub serves your phones and e-readers itself, set up in the Hubs panel, and comes as a container image for a NAS or a Raspberry Pi. A computer can sync with more than one hub, a book's graph is built once among them, and one hub can keep another's snapshots. A library on a drive that isn't there, or a `config.json` with a mistake in it, is no longer replaced, and adding a book or a file no longer writes over or repeats what is there.

### Added

- The hub serves your phones and e-readers itself (#193): the OPDS catalog and KOReader's progress sync of one of its libraries, always on, so the books are there with no computer awake. Set it up from a computer in the Hubs panel (Phones…): where it may be reached (off until chosen; the hub only, your tailnet, or your home network), its port, the library, and KOReader's name and password; the panel then shows the hub's address, the catalog's password and the QR codes to scan. What KOReader sends is written by the hub's one writer and reaches your computers by the normal sync. The choices are the hub's own (its `config.json`, its secrets), served again whenever the hub starts, and a reach it can't take yet, such as the tailnet before Tailscale is up, is tried again every minute.
- The hub comes as a container image for x86_64 and aarch64 (`ghcr.io/jellespijker/omabook-hub`), for a NAS or a Raspberry Pi: the hub's daemon, restic and an sshd that runs nothing but the hub's commands, as a user of its own, with a Compose file to start from (#195).
- More than one hub: a computer linked to several syncs with each through the sync guard, and the hubs don't fight. The same library on two hubs ends the same, what automatic sync brings from one hub goes on to the others (and never back), a hub out of reach holds up none of the others, and each is tried again as the network comes back (#196).
- A book's graph is built once with several hubs: the first hub to take a book up claims it in the library, and another hub that learns of the claim leaves the book to it and gets the graph by the sync (#196).
- Another of your hubs as a destination of the snapshots: `omabook snapshot destination add <name> hub:<host>`, reached over the session with that hub, never a shell. It keeps them encrypted and can't read them, the checks reach it, and it counts as the copy away from home (#196).
- A computer knows when your hub has built a book's knowledge graph, or is building it, and doesn't build it again with its own AI as you read; the graph's count says "built on" the hub. Asking for the graph by hand still builds it, and a hub that hasn't got on with a book for half a day is waited for no longer (#219).

### Fixed

- Adding a file to a book no longer silently writes over the file the book has of that format (#220): `omabook add <file> --to <book>` and the MCP tool `book_add_format` refuse and change nothing. To replace it, add `--replace` (`"replace": true`): the old file goes to the trash. An empty file is refused for a book that has a file. `omabook convert` puts a file of the format it makes in the trash before the new one takes its place.
- A library that isn't there (a drive not connected, a share not mounted, a folder moved away, also while the window is open) is no longer replaced by a new, empty one (#221). The window says so and offers to try again, choose another or start an empty library there; commands and the MCP server say so and fail. While `config.json` can't be read, which library is yours isn't known, so none is made anywhere unless you ask. A new library is still made on the first start, in a folder `--library` names that Omabook has not known, in a folder you choose, and with `omabook libraries --use <folder> --create`.
- A `config.json` that can't be read (a trailing comma after a hand edit) is no longer silently replaced by the defaults at the next change, which lost every setting (#222). The file is left exactly as it is, and the window, the command line, `omabook logs` and `config.error` beside it say why, with the line of the mistake. Until it is fixed, a window that is open keeps the settings it had; anything started meanwhile uses the defaults with AI off, so nothing goes to a hosted model by default, and updates no plugin by itself. A command or MCP tool that would change a setting fails and says it wasn't saved. The same now holds for the plugins' `sources.json` and a plugin's own `settings.json`.
- Saving a book's details in the window writes only what you changed there: what the command line, an agent or a sync changed while the dialog was open stays. A field changed on both sides is named first and saved over only when you save again, or you take the other change; a book removed meanwhile is said instead of dropping your edits without a word (#223).
- A collection, a thing in the knowledge graph and a margin note likewise keep what was changed elsewhere while you had them open and didn't change it yourself (#223).
- Importing a Calibre library no longer passes anything over in silence. A book Omabook can't take (no file in Calibre, files that are gone or can't be read, or only formats it doesn't take) is counted and named with the reason, by the window, the command line (`skipped` and `left_out` with `--json`; the exit code is 1) and the log (`omabook logs`). So are a format or cover that didn't come with a book, and a library that can't be read to its end (#224).
- Adding a folder with symbolic links that lead back into it no longer repeats every book, or goes on without end (#225): links to folders and files are still followed, and each real folder is looked into once and each book added once.
- Adding the same book several times at once (from a file manager, the window, commands, an agent or a watched folder) makes one book, and the others say it is in the library already, instead of one entry each (#228).
- An empty library folder (`--library "$UNSET"`, `libraries --use ""`) is refused, rather than taken to be the folder omabook runs in (#234).
- With several hubs, a book's shelf, stars, finished day or paper copy that one computer passes on from one hub to another keeps the time it was changed at, so it no longer wins over a newer change made elsewhere meanwhile, and the reading place read furthest holds (#243).
- Asking your hub how its snapshots stand no longer writes over what it last found in them, so `omabook hub status` and the Hubs panel don't go back to an older listing (#245).
- A hub run by `systemctl --user` is found over ssh on a computer whose ssh sessions have no `XDG_RUNTIME_DIR`, so `omabook hub status` there and the computers linked to it reach it, instead of saying no hub is running (#251).

## [0.5.1.1] - 2026-11-26

0.5.1 as it was meant to be: its package was never built, because Qt 6.12.1, new on Arch that day, refused one line of it.

### Fixed

- In a narrow Hubs panel a hub's buttons wrap onto more lines instead of pushing its name and details past the edge, as they did in German (#242).
- Omabook builds again with Qt 6.12.1 (#244).

## [0.5.1] - 2026-11-26

Omabook syncs with its hub by itself, once switched on for it, and the hub builds a new book's knowledge graph in the background, for your computers to get by the next sync. The plugins' files, Notebooks' recordings among them, go through the hub too, to your own computers only, and a hub's library syncs only with the one it is paired with, paired from the Hubs panel. A sync no longer refuses a computer whose clock is behind, or one given a new name. The package suggests `upower` and `networkmanager`, for automatic sync to wait on battery and on a metered connection.

### Added

- A computer can sync with its hub by itself, off until switched on for that hub in the Hubs panel ("Sync by itself", or O) or with `omabook hub sync <hub> --auto on|off` (#191). Once on, it syncs a little after a change once the window has been left alone for two minutes, every quarter of an hour, and as soon as the hub is back in reach; never while another sync runs, and it waits while this computer is on battery (as UPower says) or on a metered connection (as NetworkManager says). A sync the hub or the sync guard refuses isn't tried again: the panel shows it in red with what to do, the desktop is told once, and automatic sync with that hub stays stopped until a sync by hand goes through or it is switched off and on. With the window closed too, once allowed in the panel or with `omabook hub sync --background on`: a systemd user service of the person's own, `omabook-hubsync.service`.
- The hub builds the knowledge graph of each new book in the background (#192), whole, on its schedule, one book at a time, with the quick model of its own settings (`config.json` in the hub's state folder, as a computer's is; it starts local, and nothing goes to someone else's computer unless hosted is allowed there for quick work). The graph reaches your computers by the normal sync, placed where each thing was learned, so nothing past your place shows. `omabook hub status` and the Hubs panel say which book it is working on and how far it got, and `omabook hub cancel` or the panel's Cancel Work (or C, #190) stops it, keeping nothing of that book's job. A job done is never done again; one that failed is tried again an hour on.
- A sync with the hub carries the plugins' files too, as a sync between two computers does (#212): Notebooks' recordings, Storyteller's stories and the rest of each plugin's data folder go to the hub, which keeps every plugin's for its library (installed there or not) and gives them to your other computers. The hub writes them only through its daemon, after its moment snapshot, and gives them, as it takes them, only for a library of your own computers, so a private notebook stays yours. A sync never empties a plugin's file that has something in it: it keeps it and says so.
- The Hubs panel pairs a library the hub's isn't paired with (#217): where a sync or its preview was refused for that, Pair (or A) asks first, naming the hub's library and this computer's, then syncs them paired, as `omabook hub sync <hub>:<library> --pair` does, or shows what that sync would do. The refusal is said in the window's language.

### Changed

- A library the hub's library isn't paired with syncs nothing with it, either way (#214): no books, details, change log or plugins' files go to it or come from it. The sync is refused as it begins, before anything is read or written, saying how to pair the two once they are one library: `omabook hub sync <hub>:<library> --pair`. The Hubs panel and `--json` say the same. A library new on the hub is paired by its first sync, as two computers are, and a paired library syncs as before.

### Fixed

- A reading place read later on a computer whose clock is behind the other's is no longer refused by the sync as going back to one read earlier: the sync guard orders reading places as the change log does, never by the computers' clocks (#211).
- A sync with a computer whose Omabook is from before the sync guard says that its side was not checked, in what `omabook sync` prints (and `"unchecked_there"` in `--json`) and in the window. A hub syncs with no such computer, and a computer with no such hub: each refuses before anything is written, saying which Omabook to update (#211).
- A computer renamed (`hostnamectl`) since it last synced is no longer refused by the others as a copy of itself, which only `omabook identity --new-device` could get past: each side now also says the machine it runs on, by its machine id hashed with the library's device id (never in clear), so the same machine under a new host name syncs on, and the sync says it is known by its new name from then on (`"computers_renamed"` in `--json`). A copy of a computer's library on another machine is refused even under the same host name. A computer without a machine id (a container) is known by its host name, as before (#215).

## [0.5.0.2] - 2026-11-23

0.5.0.1 as it was meant to be: its package was never built, because one of its tests failed now and then on a fast machine.

### Fixed

- A test of the repair 0.5.0.1 brings no longer fails when two of its changes fall in the same second; Omabook itself is unchanged (#218).

## [0.5.0.1] - 2026-11-23

### Fixed

- A sync no longer plans to clear a detail both computers have, such as an ISBN, and refuses for it, nor lists a book as differing with no time to say which details are newer, after the upgrade to 0.5.0. A computer that joined another's library had its own changes of a book read in the wrong order, so it didn't write as its own what it took of the book; it does now, and the library is brought up to date once more to write what it missed (#216).

## [0.5.0] - 2026-11-23

Omabook gets a hub: a computer that is always on keeps your libraries without a window, linked to your other computers over your own ssh by a key that opens nothing but Omabook, and synced with them from the Hubs panel. The library has snapshots to go back to, made with restic: every night on a hub and just before anything that changes much, copied to a second disk and to a place away from home, each showing what changed since, with a book, a notebook or the whole library put back; a backup that is old, failed or missing warns. This upgrade takes a moment snapshot first, where snapshots are set up, and then repairs, once, the books a computer got by a sync with an earlier Omabook, so a change made to them, and their details, reach your other computers again; a sync is now checked on both computers before it writes. The package now needs `restic`, suggests `rclone`, and brings the hub's systemd units.

### Added

- A hub's daemon (#179): `omabook hub run` keeps the libraries in a folder chosen once (`--libraries <folder>`) without a window, always on, as their only writer. Everything else on the hub asks it over a local socket, one request at a time, so two computers writing at once take turns; another program that opens a library the hub keeps is refused, and may again once the hub has stopped. `omabook hub session` is what a computer's key will run on the hub, one JSON request a line in and one answer a line out, and `omabook hub status` asks the running hub what it keeps.
- The hub's systemd units come with the package (#179), one for a person's own user and one for a user of its own (`omabook-hub.service`): started again whenever it stops, its state in its own folder, its secrets in systemd's credentials or a file only it may read (never a keyring), and what it says in the journal.
- Link a computer to its person's hub (#180): `omabook hub add <host>` makes the computer a key of its own and installs it on the hub over your ssh, where it opens nothing but Omabook's hub session, never a shell, a terminal or a forwarded port. Only the hub owner's computers are taken: the first one linked names its owner (`omabook identity`). `omabook hub remove <host>` takes the key off again, `omabook hub computers [<host>]` lists the hub's computers, and `omabook hub status <host>` asks the hub what it keeps. On the hub, `omabook hub forget <computer>` takes one's key away. No password is ever asked for or sent.
- Snapshots of the library, made with restic: encrypted, each keeping only what changed, the database copied whole while no one writes, with the books, the settings and the plugins' data. `omabook snapshot setup` makes the place for them and shows the recovery key once; `omabook snapshot now` takes one, `omabook snapshot list` lists them, and `omabook snapshot nightly` takes the night's and thins the older ones (every one of 14 days, then 7 daily, 4 weekly, 12 monthly, and one of every year). A sync, an import or a tidy that changes something takes a moment snapshot first, when something changed since the last one (#181).
- Snapshots go to a second disk and to a place away from home too: `omabook snapshot destination add <name> <where>` makes a restic repository there (a folder on another disk, or sftp:, rest:, s3:, b2:, rclone:) with a recovery key of its own, and the snapshots are copied there every night and thinned as they are at home, by `omabook snapshot nightly` or the hub's daemon. A disk that isn't plugged in is named, and the others are copied all the same; `list` says how each last copy went and whether three copies, on two kinds of medium, one away from home, hold. What a place needs to be reached (`--credential`) is kept as a secret, never with the choices (#182).
- The library diff: `omabook snapshot diff <snapshot> [<snapshot>]` tells what changed in the library from one snapshot to another, or to now, as you see the library: books added and removed, a book's details before and after (title, authors, ISBN, series, description, publisher, identifiers...), and how many notes, highlights, bookmarks and ink pages and things of the knowledge graph came, went or changed. With `--json` for a program (#183).
- Going back to a snapshot: `omabook snapshot restore <snapshot> --to <folder>` restores the whole library into a new folder, never over the one in use; `--book <title or id>` puts one book's details or annotations (`--details`, `--annotations`) back into the library, after showing what changes and asking, with a moment snapshot first to undo it with. Annotations and ink strokes made since stay. A hub does the same through its one writer (#183).
- A backup is never old unnoticed: `omabook snapshot status` says, for each place the snapshots are kept, when the newest was taken and when they were last checked, and warns, saying what to do, when the newest is over two days old, a nightly snapshot or a check failed, their password is missing, a second disk isn't there or a disk is nearly full, or three copies on two kinds of medium with one away from home no longer hold. `omabook snapshot check` has restic check them (with `--read-data`, reading them back too); a warning that comes is shown as a desktop notification, once, and again a week on while it stands (#184).
- The hub checks its snapshots every week and reads them back every month (all of a disk's, a twelfth of a place away's), says each new warning in its journal, and `omabook hub status` shows them (#184).
- A Snapshots panel (#185), from Shift+B, the library's menu or the settings: what `omabook snapshot status` warns of first, in red, with what to do; where they are kept and the newest in each place; **Snapshot Now**; the list of them with a filter, a moment snapshot named by what it came before. Each shows what changed since, against now or another snapshot: the books added, removed and changed, detail by detail, and the annotations and the knowledge graph counted. A book changed since is put back as the snapshot has it, its details or its annotations, after showing what that changes and asking; a moment snapshot is taken first, and Undo goes back to it. The whole library is restored into a new folder only, never over the one in use, and can be opened from there. Snapshots not set up yet are set up here, the recovery key shown once; destinations are added (a second disk, or a place away from home with its credentials), tested and taken off.
- A sync is checked before anything is written (#187): it is planned on both computers first, and refused, with nothing changed on either, when it would lose a book the other still has, empty a field that had a value (a title, an author, an ISBN, a description, a tag, a shelf, stars, a cover), remove an identifier the dry run doesn't announce or one that is the book's own, give a book paired by an identifier another book's title, authors, ISBN or identifiers without a rename agreed to, take a reading place read earlier than the one it has, or move a bookmark to another book. It names the books and why; `omabook sync <computer> --accept "<title>"` lets one book's change through, and `--dry-run` lists the same. After a sync both computers are compared with what it announced, and anything else it did is said.
- Sync a computer with its hub, by hand (#188): `omabook sync <hub>` (or `omabook hub sync`, with the one hub this computer is linked to) is the sync two computers do, through the hub's session, never a shell; `--dry-run` shows first what it would do, on either side, and changes nothing. The hub writes only through its daemon, and takes a moment snapshot first. The window's Sync goes through the hub when the computer it names is one. A computer and a hub whose libraries are of different formats don't sync, and say which Omabook to update. Computers still sync with each other directly, as before.
- The Hubs panel (#189), from the settings, the library's menu and Shift+Y: each hub this computer is linked to, whether it can be reached, its Omabook, its libraries, the computers linked to it, and what is wrong with its snapshots, in red, with what to do. Link a hub by saying where it is, then yes to what linking does there: it signs in once over your own ssh (Omabook never asks for a password, nor sends one) and installs a key of this computer's own that opens only the hub's session. Unlink takes the key off again, and the hub's other computers can be taken off it, after asking. Sync Now syncs the library with the hub (#188), and Preview first says what a sync would do, changing nothing. Keyboard, mouse and touch.
- `omabook hub forget <host> <computer>` takes another of your computers off the hub from this one, through the hub's session (#189).
- A library brought up to date by a newer Omabook takes a moment snapshot first, where snapshots are set up, and is left as it was when none can be taken, on a hub and on a computer alike; without snapshots it is brought up to date with its copy in `.backups`, as before, and says so (#208).
- An agent's change to more than 10 books at once, through the MCP tools (`tidy_apply`, `collection_put`, `collections_sort_apply`) or the commands it runs (`collections include`, `exclude` or `follow`, `collections sort --apply`, `embed`), takes a moment snapshot first, and the tool's answer gives its id as the undo; one that can't be taken is noted, and the change goes on (#208).
- A library restored whole from a snapshot (`omabook snapshot restore <snapshot> --to <folder>`) is given a device id of its own, and says so: it syncs as a computer of its own, never as the one it came from (#209).
- A sync refuses, before it writes anything on either computer, a library with this library's device id, or with the device id of another of your computers: a copy of one. It says what to do: `omabook identity --new-device` gives a copy a device id of its own (#209).
- `omabook snapshot restore <snapshot> --notebook <title or id>` puts a notebook of the Notebooks plugin back as the snapshot has it, with its pages and what is on them, and `--page <id>` one page: shown first and asked, with a moment snapshot to undo it with. Pages, strokes and text removed or changed since come back; what was made since stays (#209).

### Fixed

- A change to a book's details on a computer that got the book from a sync now reaches the other computer (#210). Before, a new title, authors, ISBN, series, description, publisher or tags made there stayed there, for books on paper and books with files alike, and a cleared field never reached the sync's check (`--accept`) either. A title changed there could even look to the other computer like a book with no author, description or ISBN, and the sync was refused.
- A book a computer got from a sync now goes on whole to a third computer (#210): one on paper no longer fails with "A book needs a title", and one with a file no longer arrives without its title and details. A later change to its details made where it came from now follows it there too.
- Books a computer got by a sync with an earlier Omabook now pass on a change made there, and reach a third computer with all their details: the library is brought up to date once, writing what it took of them as its own, and nothing else changes (#213).
- A book's shelf, stars or finished day changed on one computer now reaches the other, where before a sync only filled in what the other lacked (#213). A cleared one still comes back from a computer that has it, as a removed identifier does.

## [0.4.1.1] - 2026-11-26

### Fixed

- Omabook builds again with Qt 6.12.1 (#244).

## [0.4.1] - 2026-11-22

Timelines branch, for alternate history and the worlds that go another way. Phones and e-readers connect by a QR code, and the library is served with the window closed too. Each use of AI can fall back to a second server when its own can't be reached, and finds a model on Ollama's library or Hugging Face; a book's graph builds again with a model on Ollama. The package suggests `tailscale`, for the address by this computer's name on the tailnet.

### Added

- Timelines that branch (#171): a timeline can branch off another at an event, the same up to it and its own after it. Alternate history is a branch of real history, so a novel in which the war ends otherwise no longer mixes its events in with real history; an alternative universe, a reboot or a Storyteller story's branch is a branch of its world's or its story's timeline, and a branch can branch again. The events before the split show on both, and the chronology draws the branch beside its parent from the split on, the split marked and named, never before you have read it. When the AI reads an alternate history or a world that goes otherwise, it only proposes the branch: the chronology asks you to take it or not, and until then its events stay in their book's own order. By hand, `omabook chronology timeline branch <name> --from <timeline> --at <event>` and `timeline accept|refuse <branch>`, and over MCP `chronology_timeline_branch` and `chronology_timeline_decide`; plugins have `omabook.graph.timeline` and `omabook.graph.branch`. Branches go to your other computers and into spaces like the rest of the chronology.
- A fallback for each AI capability, used only when its server can't be reached at all, never when it answers with an error (#174). Meaning, handwriting, speech to text and reading aloud fall back to this computer by themselves (Ollama at localhost, voxtype or whisper.cpp, Piper or speech-dispatcher), or to another server chosen in their row, with its address, key and model. Answers fall back only where you choose a fallback for them, and say who answered. Quick work waits for its server instead: the knowledge graph catches up once the server is back, and nothing is lost. A fallback that is someone else's computer needs its own allowance, and nothing falls back with the AI off. Meaning's fallback is always asked for the same model, so a book indexed on one server is searched on either. While a fallback is in use, the row and Find say so ("the server can't be reached"); a server that doesn't answer is tried for a second at most and then left alone for half a minute, so nothing hangs, and Omabook goes back to it by itself once it answers. Each row's fallback has its own Test, and plugins see in `ai.status` whether the fallback answered (`fallback`, `first`).
- Find a model for any AI capability beyond what its server has (#175): "Find a Model…" in each row of the AI page, and where a missing model is reported, searches Ollama's library and Hugging Face for models that can do it (vision models for handwriting, embedding models for meaning, any that talk for answers and quick work; for speech, whisper.cpp's models and Piper's voices). Each shows its download size, the memory it needs and whether that fits this computer's free memory and graphics card (or that it can't be told for a server elsewhere), its licence, and whether it runs on someone else's computer. One press installs it onto the capability's Ollama server (Hugging Face's GGUF models as `hf.co/…`), or downloads a speech model where whisper.cpp and Piper keep theirs, chooses it, and tests it once. Nothing is searched until you search, only the words you typed and the kind of model go out, never a book or a note, and with the AI off nothing is searched. A model that runs on Ollama's computers is installed only where hosted is allowed for that capability.
- A Phones and e-readers panel (#177), from the settings and the library's menu (Shift+D): whether the library is served, by whom (this window, the background service, or `omabook serve` in a terminal), where (this computer only, the home network, or the tailnet), on which port and how many devices asked lately; the catalog's address (by this computer's name on the tailnet as well as by its number), the user name and the password, each with a Copy button, and QR codes to scan: of the address, and of the address with the password in it for an app that takes none. It names the apps that read it and where each adds a catalog: KOReader (on Android, Kobo, PocketBook and Kindle), Librera and Moon+ Reader. KOReader's sync server address comes as a QR code too, and the whole library or one collection can be served.
- Serving with the window closed (#177): a switch sets up a systemd user service of your own (`omabook-serve.service`, no administrator needed) that serves from login on, and the window leaves serving to it.
- `omabook serve` while the window (or the background service) serves already says so (#177) and prints where devices find it, instead of failing with "address already in use"; a port taken by another program names that program.

### Fixed

- Building a book's graph with a model on an Ollama server finds things again (#204): Omabook now asks Ollama by its own API, giving each request the room it needs (Ollama's default of a few thousand tokens cut a section down to its last pages, instructions and all, so the model wrote about the book instead of the JSON asked for) and holding the model to the answer's shape. An answer cut off where the room ran out is asked again with twice as much. A thinking model's thinking is left out, as before.
- An Ollama (or other OpenAI-compatible) server's address works with or without `/v1` at the end (#204), for answers, quick work and the server Find asks by meaning.

## [0.4.0] - 2026-11-22

Omabook listens: notes dictated, questions asked by voice and answered aloud, what to do said while reading, and recordings written out to read and search. Ink goes in the margins and between the lines of every book, the margin folds away to dots, and each row of the AI page can be tested and finds a missing model. The package now needs `qt6-websockets`, and `ffmpeg` for recordings in other formats than WAV and Opus.

### Added

- Dictate notes (#148): a margin note's microphone, held while you speak or pressed once to start and again to stop, by mouse, finger or pen, writes out what you say where the cursor is (in place of what is selected); Ctrl+M held in the field does the same, and Escape stops it. It goes through speech to text as you chose it on the AI page, voxtype first, to a hosted service only where you allowed one for speech to text, and not at all with the AI turned off. It listens only once you press it, and the top of the window says that it listens, with Stop. What you said is kept in memory, never in the library, and gone once it is written out. Where voxtype is installed, the AI page's Speech to text row can choose voxtype's own dictation instead (`voxtype record start`/`stop`), which types what you say into the note. A plugin's view gets the same microphone for its own text fields (`DictationButton` under `import Omabook`), and every text field takes voxtype's system-wide typing as it is typed.
- Ask by voice, and hear the answer (#149): the reading companion and "ask about your library" have the same microphone beside their question. Hold it, or Ctrl+M in the question, by mouse, finger or pen, and say what you want to know: it is asked when you let go, and the answer is shown and read aloud by the voice chosen for text to speech, the bar over the page naming the AI that reads. Asking again stops it at once, as do Escape, Shift+R and the bar's ✕; a book being read aloud waits. "Read aloud" hears the last answer again. The companion is still sent the book only as far as you have read, and with the AI turned off there is nothing to ask.
- Say what to do while you read (#150): hold Ctrl+M on the page (or press it once to start and again to stop), or Speak in the bar by mouse, finger or pen, and say "next chapter", "previous page", "highlight this" (the selected words), "read aloud", "stop", "go to chapter 5", "what does this word mean" (the selected one, or the one said, asked of the companion and its answer read aloud), and most of what the reading keys do, in English, German, French, Dutch or Spanish, whichever the window is in. A small grammar on this computer understands it; only what the grammar doesn't know is asked of the AI for quick work, sent nothing but the words said, hosted only where you allowed hosted for quick work. What isn't understood is said so. It listens only once you press it, the top of the window says "Listening for what to do" with Stop, Escape lets go of what was said, and with the AI off nothing listens. The key is `reader.voice` in keys.json.
- Recordings written out (#151): an MP3, M4B, M4A, Ogg, Opus, FLAC or WAV added to the library is a book once it is written out through speech to text, as chosen on the AI page (voxtype first, a hosted way only where it is allowed, nothing with the AI Off): Write Out in its details, or Shift+E, writes it out in the background five minutes at a time, shown at the top of the window with a Stop. Stopped, it goes on from where it was; written out, it reads as its transcript in chapters of ten minutes, and the shelf's search finds it by what is said in it. Plugins write out their own recordings in one call (`omabook.recognize.transcript`), kept and resumed the same way.
- Free ink on flowing books (#152): with D, write and draw anywhere in the side margins and between the lines of an EPUB, a FictionBook, Markdown or a text, with a pen, the mouse or (as chosen in the bar) a finger, as on a PDF's pages. Each stroke stays with the line beside it when the type, the window or the layout changes, drawn at that line's height; ink in a margin stays in the margin, and where the margin is too narrow for it (large type) it is drawn smaller until there is room. It is undone a pause of the pen at a time, listed by chapter under Highlights, synced and carried into spaces. The writing bar now has a highlighter and a lasso too, on a PDF's and a comic's pages as well. The first ink is drawn in the text's own colour, so it reads on a dark theme.
- Fold the margin notes away (#167): Shift+E, the small button at the margin's edge, or the Aa panel folds the margin column away for every book, kept across books and restarts, and the text takes its room, which with large type is real width. A dot beside each line with a margin note, typed or handwritten, someone else's note or ink in the margin stands for them, in the note's colour, one dot with a count where a line has several; a click, a finger's tap or the pen opens the line's note on its card beside the words, to read, edit or write on, and Escape or a tap elsewhere closes it, the margin still folded. Tab goes through the dots and Enter opens one, and a screen reader names each by its note's first words. Where the window has no room for the margin column at all, the same dots stand beside the lines.
- Each row of the AI page its own (#170): handwriting can be read by a server of its own (its address, its key in the keyring and its model, in the Handwriting row; `recognition.ink_url`), such as Ollama on another computer, and keeps the AI server where none is given, so today's setup carries on as it was. Under every row a line says what Omabook uses it for (quick work builds the knowledge graph, tidies the library, finds a book's details, suggests the companion's questions and understands the voice commands Omabook doesn't know itself; answers are the companion, catch-ups and asking about your library; and so on), and the knowledge graph's Build says it is the model for quick work that reads. Each row has a Test (or T on the row), which sends one small real request through exactly that row's provider, server, key and model: a two-word reply, a tiny drawn word read back, a short clip heard, a sentence said, or one vector. It shows what came back and how long it took, or why not: no route, a refused key, the model not found, no answer in time, hosted not allowed. A test that would go to someone else's computer where the row doesn't allow it asks first, and allows nothing after it; with the AI off there is no Test.
- A missing AI model is found or downloaded (#172): where a capability's model isn't on its server, Omabook looks at what the server has and offers one that can do it (on Ollama by what `/api/show` says each does, such as a model that reads pictures for handwriting, else by its family), or else a small, well-known one with its size (nomic-embed-text for meaning, qwen2.5vl:3b for handwriting, llama3.2 for answers), downloaded onto the Ollama server with one press, its progress shown, and then chosen for that capability. Find's pane says why indexing by meaning couldn't start or stopped (no such model, the server away, its key refused, hosted not allowed), with what to do, where Index once did nothing visible; the AI page's rows offer the same once their Test finds the model missing, asking the row's own server (handwriting's own, where it has one), and plugins are told it in `ai.status`'s `remedy` and do it with `ai.remedy`.

### Changed

- Two people whose annotations are shown beside yours are never in one colour (#161): their colours, made from who they are, could fall on the same one or two alike, and now stand well apart, the same on every computer.
- OpenAI's voices read on after OpenAI shuts down its speech API on 2027-01-06 (#169): once OpenAI says its model there is gone, the same sentence is read by its successor, gpt-realtime-2.1-mini, over OpenAI's Realtime API, and so is every one after it; a model of the Realtime API (`gpt-realtime-…`) chosen on the AI page reads there at once. Its voices are those the Realtime API has, at up to one and a half times their pace; as before, only where hosted is allowed for text to speech, never with the AI turned off, and "Hear It" and Stop work as they did. Omabook now needs `qt6-websockets`.

### Fixed

- Syncing a reading site while the window writes to the library no longer leaves a book out with "database is locked" (#161): each write now waits its turn.
- A sync settles a book's cover whichever computer starts it (#168): of a book with a cover on one computer and none on the other, the one without takes it, whatever the times say, and a dry run from either computer lists the book alike, as one whose details are the same on both lists it from neither. A cover given to the computer asked is now listed among the details it takes.
- Sound follows the desktop's output and input as they change (#173): switch to headphones, a Bluetooth speaker or a monitor's speakers, or unplug the one in use, and reading aloud, Hear It, spoken answers, voice previews, plugins' sound and recordings played back move to the new default as they play, going on where they were; dictation, voice commands and plugins' recordings go on listening on the new default microphone.
- Two parts of Omabook writing the library at once no longer leave one with "The library is busy" (#200): the window, a sync, the reading statistics, an AI job or a plugin each wait their turn, in the order they came, and a command beside the window waits as long. Only one kept waiting over two minutes gives up, and says another is writing for too long.

## [0.3.2] - 2026-11-22

0.3.1's one-time library upgrade could take a book's own identifiers away; this one keeps them. Upgrade to 0.3.2, not 0.3.1.

### Fixed

- Bringing a library up to date, and a sync, no longer remove a book's own identifiers as another's (#166): an ISBN equal to the book's own, and a Goodreads id or Calibre uuid first recorded on a book of its title, stay with it, whichever book an older Omabook gave them to first. One whose book can't be told is kept and named. And `--unlink` finds a link by the title a book has on this computer, also when this computer's log still has the wrong title an older Omabook gave it.

### Changed

- OpenAI's voices keep reading when OpenAI retires the model chosen for them (#162): a model OpenAI answers is retired or unknown gives way to the default, gpt-4o-mini-tts, from the same sentence, and the AI page's Text to speech row says OpenAI retired it, until another is chosen. Should OpenAI retire the default too (it shuts down every model of its speech API on 2027-01-06, and its successor, gpt-realtime-2.1-mini, is only on its Realtime API), reading aloud stops saying that OpenAI retired the model, rather than with an HTTP status.

## [0.3.1] - 2026-11-22

### Fixed

- Two books an older Omabook took for one gain nothing of each other any more (#164): a sync that unlinks them (`--unlink`) no longer gives one the other's identifiers, such as its ISBN, and a book paired by an identifier never takes the other side's identifiers, nor is a second copy of it given the other's title. An identifier a book already got of a book kept apart from it is removed, once as the library is brought up to date and at each sync, and named.
- A margin note written on the right-hand page of two side by side is kept (#165). The first note in a book makes room for the margin column, which can leave one page where there were two; the note was then written on a page no longer shown and lost, or had no field to type in. The page with its words now stays in sight while it is written, and the note is kept on its passage.

## [0.3.0] - 2026-11-22

### Added

- Recordings are written out by voxtype on this computer where it is installed (#146), the speech to text Omarchy ships for dictation, then by whisper.cpp, then by your transcription server; nothing leaves the computer unless you allowed a hosted server for speech and the plugin asked for it. voxtype gives the text without each word's moment, and the transcript says so (`timed`). A transcription server or whisper.cpp you chose before stays first. On Omarchy without voxtype, the settings offer to install it, with its model, in a terminal.
- Gemini through its own API, with a key of your own (#145): it can answer and do the quick work (streamed), read your handwriting, write out recordings (each word with its moment, by Gemini's transcription model), read aloud with Gemini's voices, and index books by their meaning. Choose it in any row of the AI page and give its key there once; the key is kept in the keyring. Gemini is someone else's computer, so each capability uses it only once you allow a hosted service for that one.
- Reading aloud has more voices to choose from (#147): besides Piper and speech-dispatcher on this computer and a server of your own, OpenAI's voices with its API key, and Gemini's. Choose one in the AI page's Text to speech row, with its voice and speed, which each keeps for itself, and hear a sentence with Hear It. Choosing another while a book is read goes on from the same sentence. OpenAI's and Gemini's are someone else's computers, so they read only once you allow a hosted service for text to speech, and never with the AI off; a voice on this computer still reads then.
- A plugin reading aloud is shown as a book read aloud is (#147): the bar over the page, or over the shelf, names the plugin, and Shift+R or the bar's stop stops it.
- Plugins may use all six AI capabilities through `omabook.ai` (#143): `ai.speak` reads aloud with the voice you chose, `ai.embed` makes embeddings, and `ai.status({capability})` says of each whether it may be used and why not. A plugin sends your ink, recordings, notes or what it reads aloud to someone else's computer only when it asks for that and you allowed it for that capability; with the AI Off nothing is asked of any model, and only a voice on this computer reads.

### Changed

- Each use of AI is a capability of its own (#143, ADR 0008): answers, the quick model, handwriting, speech to text, reading aloud and embeddings, each with its provider and its own say over whether a hosted one may be used. Allowing Claude to answer allows nothing for handwriting or recordings. Your current choices carry over unchanged; only a new install starts local, answering from Omarchy's local models or Ollama until you choose a hosted one. `omabook info --json` says per capability whether it is available and why not.
- AI has a page of its own in Settings (#144): a row per capability (answers, quick work, handwriting, speech to text, text to speech, meaning), each with its provider and model, whether it may use a hosted service, and, when it can't be used, why and what to do. Choosing a hosted AI no longer allows hosted by itself: you allow it in that row, for that capability alone. Speech can be kept to voxtype or whisper.cpp alone, and its row says when what writes out recordings gives no word timestamps, and offers to install voxtype on Omarchy. The old AI part of the Settings dialog is gone; Settings says who answers and leads to the page.
- The library's format stays at 43 (#158): updating from 0.2.2 changes nothing in it, and from 0.2.1 or before the first opening brings it up to 43, as 0.2.2 does, keeping a copy of it first in `.backups` in the library's folder.

### Fixed

- Two different books an older Omabook took for one, when it had already given one the other's title, can be kept apart (#160): `omabook sync <computer> --unlink "<title>"`, with either book's title, and a dry run's renames say how. A book you renamed on purpose stays paired.
- A book whose details are the same on both computers is no longer listed as given or taken at every sync (#160), and nothing of it is written.
- A page of a PDF turned just as the pages are laid out anew stays turned (#159): with End, an arrow or a tap while a busy computer counts the pages and sets two side by side, or as the layout changes, the reader went back to the page it was on before.
- What lies ahead in a book stays hidden in its graph after going back to its very start (#159): with the reading place at none of the way, the graph took the book for one not begun and showed everything, even past where it was ever read.

## [0.2.2] - 2026-11-21

### Fixed

- A sync pairs a book across computers by its global id once paired, and never by a shared identifier alone (#158): a book without a file is paired the first time only by a valid ISBN, a Goodreads id or a Calibre uuid that no other book has, and only when the titles agree. A sync never changes a book's title, authors or ISBN by itself: the dry run lists it as a rename, and `--accept-renames` or `--details` does it. In 0.2.1 and before, books that shared an identifier that wasn't theirs alone (a Calibre column kept as an identifier, the same ISBN on two different books, one picked up from an earlier mix-up) could be given each other's details.
- Links an older Omabook recorded between different books are dropped once at upgrade, and listed (#158). Details already given to the wrong book aren't put back: correct them by hand on one computer, then sync.

## [0.2.1] - 2026-11-21

### Added

- Read aloud on a computer with no voice offers to install one (#156), on Omarchy the way its own apps do, in a terminal that asks for the password: speech-dispatcher with espeak-ng from Arch's packages, or Piper's natural voice for the book's language from the AUR. Once the terminal is closed the book is read from where it was asked. The Aa panel offers the same.

### Changed

- The Notebooks plugin is in Omabook's list of plugins (#155): find it by its name in the plugins, or `omabook plugin add notebooks`, as Storyteller is.

### Fixed

- A finger's tap on a margin note, its mark in the text or a note's mark on a PDF's page opens the note and nothing else (#141): it no longer turns the page as well, where the note is at the page's edge, nor shows or hides the bar. Nor does a tap on a note's Done or Remove, which closes the note under the finger.
- The pen presses what lies over the page (#141): the selection's menu, the ☰ button, a pane or a popup over it take the pen as they take a finger, where before the pen wrote or drew a gesture on the page under them.
- A sync never gives one book's details to another (#154): books to read from Goodreads were paired by what the last Goodreads sync brought (the same "to-read" for every one of them), so a sync could rename a book after another and take its ISBN away. Such bookkeeping names no book now, and the pairings it made before are no longer followed.
- `omabook set --meta` leaves the details its file doesn't name as they are (#154); before, a file without an ISBN cleared the book's. `"isbn": ""` still clears it.
- A book one computer holds twice (a Goodreads entry without a file and the book's file, with the same ISBN) and the other once settles in one sync (#154): its details are decided once and given to both copies, the copies' covers no longer go back and forth, and a dry run lists the book once, the same from either side.
- A finger's tap on a margin note's Done closes the note and nothing else (#141): the page heard the tap too, and turned or showed its bar.

## [0.2.0.2] - 2026-11-21

### Fixed

- A margin note opens on its card again where the window has no room for the margin column beside the pages (large type, a laptop's screen): asked for from the selection's menu or with Shift+N, it closed at once, unwritten (#157).

## [0.2.0.1] - 2026-11-21

0.2.0 was tagged but its package never built; this is the first release of 0.2.0, with this fix.

### Fixed

- Reading a PDF aloud keeps a sentence whole when it runs over a line, and a word hyphenated at a line's end whole (#73): a line break ended a sentence before, so a voice stopped in the middle of one.

## [0.2.0] - 2026-11-21

### Added

- Find a book's text by what it means, not only its words (#72): "where do they cross the river?" finds where they waded over the ford. Find (/) offers to index the book, saying first where its text goes, and then lists what the words mean after what holds them, up to where you are unless you tick *Past where I am*; *Cancel* stops the indexing. The text is cut in short stretches, each embedded by the embedding model of your own server (Ollama's `nomic-embed-text` on this computer unless config.json's `meaning` names another server or model) and kept in the library, and made again when the book's file changes; nothing goes to a hosted server unless *Index books by their meaning on hosted servers too* is on in *Settings*, and then you are told. Only the books you ask for are indexed, or every one by a setting. `omabook meaning index|update|search <book|all> [--collection c] [--whole]|forget|use` and the MCP tools `meaning_search`, `meaning_index` and `meaning_status` do the same, the whole library within one top-level collection. The library's format goes up by one for it (a copy is kept first).
- Read a book aloud (#73): R reads from the top of the page with a voice on this computer, Piper (piper-tts and a piper-voices-* voice) or else speech-dispatcher, and nothing is sent anywhere. The sentence being read is marked on the page, the page follows it and the next chapter or page opens by itself, so the place is kept as you listen; R pauses and goes on, [ and ] go a sentence back or on, Shift+R stops, and the bar over the page does the same with a finger or the mouse. How fast and in which voice is in the Aa panel. A server of the OpenAI-compatible API that reads aloud (`/audio/speech`) can do it instead when chosen in config.json's `read_aloud`: only one's own unless hosted ones are allowed, and never while the AI is off.
- E-readers and phones (#71): Omabook serves the library, or one collection, as an OPDS catalog that e-reader and phone apps (KOReader, Moon+ Reader, Librera, Thorium) browse and download from, read-only and only with its password, never a book a plugin keeps private; and it serves KOReader's progress sync, so KOReader keeps its reading place in step with the library's, matched by the hash KOReader names a file by. Both are off until chosen in the settings under *E-readers and phones*, where it also says where it listens: on this computer, on the tailnet, or (with a warning) on every network. Omabook also syncs reading places with a KOReader sync server elsewhere (`omabook koreader login`, `koreader sync`, or *Sync Reading Places Now*), sends a book to the e-reader mounted over USB in a format it reads (Kobo, Kindle, PocketBook; converted with Calibre when needed) or by mail to a Kindle (*Send to …*, *Mail to Kindle*, `omabook send`), browses other OPDS catalogs (`omabook opds`), and serves from the command line (`omabook serve --reach tailnet`).
- A book's details written into its EPUB (#74), so other apps and e-readers show them: its title, authors, series (as Calibre writes it, and as an EPUB 3 collection), identifiers, tags, description, language, publisher, date and cover go into the package document of the library's own copy, of EPUB 2 and EPUB 3, and the rest of the file stays byte for byte as it was. Ask for it when saving the details (*Write the details into the book's EPUB too*), with `omabook embed <id>` (`--all`, and the MCP server's `book_embed_details`), or at every edit with *Write a book's details into its EPUB whenever they are edited* in the settings (`"write_details"` in config.json). The file you added is never touched; the library's copy is written beside itself, checked, and put in place in one step, and the copy as it came in is kept to put back (*Put the File Back*, `omabook embed <id> --restore`). Your other computers still know the file by the hash it came in with, so a sync doesn't take it for another book. The library's format goes up by one for it (a copy is kept first).
- Others' annotations go by names and are drawn everywhere (#124): a member of a shared space chooses the name the others see (`omabook spaces name <space> <name>`, MCP `space_name`; one line of at most 64 characters), others' book ink is drawn over the pages of a PDF or a comic in their colour, as far as you have read, their handwritten notes show their ink, and where the window has no room for the margin column their notes are marked in the text and open on a card.
- The search finds a plugin's own books by their words (#136): what a notebook's recognised ink and transcripts say is found by the shelf's search, `omabook list` and `search`, and a plugin's `library.search`, as a book's title is. The words are read on each computer from the book's file through its plugin, again whenever the file changes, and kept beside the library (its format goes up by one, a copy kept first), never in what goes to other computers or into a shared collection. For plugins, `omabook.graph.bookNode(id)` gives a book's own node in the graph (made when it isn't there), `graph.find` takes `tenant` (a top-level collection) or `book` to search the graph as that collection's readers see it, and `graph.unsee(id, book)` takes away that a thing was met in a book, on your other computers too. A plugin can't ask to let one of its private books go into a shared collection: only you do, when you publish.
- A plugin hears when its data came from elsewhere (#126): after a sync with another computer, a pairing or anything else that brings in what it keeps in the change log (`omabook.log`), it is told `log.changed` with `{entities: {entity: [id, ...]}}`, once a sync is done, of its own things alone and never of its own writes; its open view is handed the same as `logChanged(entities)`, so a notebook open on one computer shows the page written on the other.
- A plugin's own kind of book opens in the plugin's view (#125): a plugin that keeps books of its own on the shelf (a notebook) says so with `"formats": [{"extension", "name", "view"}]` in plugin.json or `omabook.format.register({name, extensions, view})`, and opening such a book, by key, click or touch, from search, the command line or the recent books, shows that view with the book (`args.book`) in place of the reader. With its plugin switched off, the book stays on the shelf and it and the reader say which plugin opens it and to switch it on under *Plugins*.
- A lasso for ink (#129): an `InkSurface` has a third tool, `InkSurface.Lasso`. A path drawn with the pen, the mouse or a finger selects the strokes it goes around (those with most of their points inside), shown in a box in `selection.color`, which a plugin sets to the theme's. Drag the selection to move it, or move it with the arrows (with Shift, ten pixels); Delete takes it away, Ctrl+C, Ctrl+X and Ctrl+V copy, cut and paste it, between surfaces too, Ctrl+A selects every stroke and Escape none, and `selection.recolor(color)` gives it another ink. Each is one step of undo and goes out as one ink batch: the strokes removed, and added again as new ones where they went, so that every computer takes it as it takes an eraser's.
- A plugin's files (#131): `omabook.files.writeBytes` and `files.write` keep pictures and sounds under the plugin's `data/` folder as bytes (an ArrayBuffer, a typed array, or base64), and `files.readBytes` and `files.readBase64` read them back; a file holds at most 64 MB and the folder 1 GB (`files.usage()`). `omabook.ui.pickFile({kinds, multiple})` asks you for a file with the desktop's own dialog, and `omabook.ui.clipboard` (the new `clipboard` permission) reads and writes text and pictures, both only right after you did something of that plugin's: ran one of its commands or used its view. Everything under a plugin's `data/` folder now goes to your other computers at a sync, as books do: each file once, by its content, where that plugin is installed too, and a file it removes is removed there; its `settings.json` and what is over the limits stay where they are, and none of it goes into a shared space. `omabook plugin run <name> <what> -` reads the JSON from standard input, for more than a command line holds.
- A plugin can keep its books private (#127): with `"private": ["omanotebook"]` in its plugin.json, its books (a notebook) stay in your own collections and go to your other computers, but nothing of them goes into a shared or published space, also when a collection's rule takes them in, until you let one go. Publishing says which stay out and why, and *Share it…* asks once more before one goes; *Keep it private* undoes it, and a space you publish then takes it back. `omabook spaces private` lists them, `omabook spaces private <book> share|keep` chooses, and `collections share` and `spaces create|sync` say what was kept out. Once said, a kind stays private after its plugin is removed.
- A plugin is told why it can't have recognition (#133): `omabook.recognize.status(kind, {hosted})` answers `{available, why, message}`, `why` a code (`ai-off`, `no-server`, `hosted-not-allowed`, `hosted-not-chosen`, `no-model` once the server was asked and lacks a model that reads handwriting or transcribes), and `recognize.available(kind, {hosted})` stays true or false and now takes `hosted`. An `InkSurface` says where each stroke is (`bounds()`, `boundsOf(id)`), and its `selection` which strokes the lasso holds (`ids`, and `strokes()` as `recognize.ink` takes them; `select(ids)`), so a plugin never reads the strokes' bytes itself.
- A highlighter for ink (#130): an `InkSurface` with `pressure: false` draws its `penWidth` all along, however hard the pen presses, and one with `highlighter: true` lays its colour on once, so a see-through stroke is no darker where it crosses or folds over itself. Both are kept with each stroke, so it looks the same on every computer, in book ink and in a notebook; strokes of before read as they did. A stroke drawn as a highlighter is not read by an Omabook older than this one.
- A plugin writes beside the book being read (#137): `omabook.reader.selection()` answers the words selected in the reader as a passage of the book (`{book, global_id, passage, confidence}`), told as `reader.selected` when it changes; `omabook.passages.make(book, place)` makes a passage at a place (the words that start there, or those chosen near it) and `passages.find(book, passage)` finds one again in another edition, as Omabook finds a highlight's words; every book a plugin is told of carries `global_id`, the same on every computer, and `omabook.library.byGlobalId(id)` finds it; `omabook.library.sharedIn(id)` says the shared and published spaces a book goes into; and an `InkSurface` batch too large for one write of the change log comes as several, those that add strokes first.
- What a plugin needs for recordings (#135): `omabook plugin run --test-microphone tone|silence|<file.wav> --allow-microphone` records and plays back with a stand-in microphone and speakers and the yes to recording given beforehand, in a scratch library only (`--library`, none of your own); an `InkSurface` hides strokes or draws them in a colour of their own by id (`hiddenStrokes`, `emphasizedStrokes`, `emphasisColor`); `omabook.files.onDemand(path)` has large files (recordings) go to your other computers only when a plugin opens them there (`files.status`, `files.fetch`); and `omabook.ui.notify(text, {action, run})` says something briefly at the bottom of the window, with a button.
- Exports and the AI for plugins (#138): `omabook.ui.saveFile({name, kinds, bytes | text})` saves what a plugin made where you choose, with the desktop's own save dialog, only right after you did something of that plugin's, and keeps nothing of it in the plugin's folder. `omabook.pdf.create()` draws a PDF for it (pages of a size, paths with their width, colour and transparency, text in the app's or the reader's font, pictures), written by Omabook. `omabook.ai.status({hosted})` tells a plugin whether the AI you chose is your own (this computer, your tailnet, an address you marked as yours) or someone else's, and why it can't ask (`ai-off`, `no-server`, `hosted-not-chosen`); `ai.ask(prompt, {hosted: false})` then never sends anything to someone else's. Links to a place in a book, `omabook://book/<id>/section/<n>` (a book's `global_id`, which plugins are now given), open Omabook there, from Markdown, a note or a browser, in the window already open when there is one.

### Changed

- A book's generated id has one shape everywhere (#128): `omabook list --json` (and `show`, `search`, the MCP server) gives `generated`, the plugin that made the book (`""` for yours), as plugin events and `omabook.library` always did, and `identifiers` on every book; `identifiers.generated` still says it, so scripts that read it keep working.
- The first opening after updating to 0.2.0 brings a library from format 39 up to 42, one step at a time (formats 40 to 42), keeping a copy of it first in `.backups` in the library's folder, as for every format change. An Omabook from before 0.2.0 no longer opens the library, but it does open that copy (#72, #74, #136).

### Fixed

- A plugin's script is no longer stopped for a busy computer (#139): its five seconds are the time it worked, not the time on the clock, so waiting for a processor or on a slow call doesn't count; one that holds on without working is still stopped after a minute.
- A plugin's file dialog that was closed without choosing a file now answers `null` (#138), where `omabook.ui.pickFile` waited for good and kept the plugin from asking again.
- With the AI set to *Off*, nothing is asked of any server (#133): handwriting and speech are no longer sent to the AI server's address (by default Ollama on this computer) nor to whisper.cpp, a book's text is no longer embedded for search by meaning, and `omabook.recognize.available` says false.

## [0.1.10.3] - 2026-11-21

0.1.10.2 was tagged but its package never built; this is the first release of its fix.

### Fixed

- A finger selects more than one word (#140): a long press still selects the word under it, and now shows a handle at each end of it; dragging either grows or shrinks the selection a whole word at a time, across lines, and held at the foot or head of the page scrolls on or turns the page. Moving the finger on after the long press, without lifting it, grows the selection too, and so does the pen held still and then moved (unless D is on). Highlights and margin notes of more than one word can now be made by touch, in every book with words and on a PDF's pages; the menu comes back beside the words, clear of the handles, and in a right-to-left text the handles change sides.
- A long press beside a line or between paragraphs selects nothing, rather than the nearest word, which could be on another line or out of sight (#140).

## [0.1.10.1] - 2026-11-21

### Fixed

- A finger writes on the pages of a PDF or a comic (#134): with D on, a finger moved the page and drew nothing. Now one finger writes and draws until a pen has been used, two fingers scroll and zoom, and once a pen is used a finger scrolls, so a palm doesn't scribble. *Write with a finger* in the writing bar makes it automatic, on or off, and the choice is kept; a handwritten margin note being edited does the same.

## [0.1.10] - 2026-11-21

### Added

- Others' annotations (#85): a space can carry the highlights, margin notes and ink in its books, its new *annotations* part, off until switched on (`omabook spaces annotations <space> on`, `spaces create --parts annotations`, `share --with annotations`, the MCP server's `space_annotations`). Whoever the space reaches sees each other person's beside their own, as far as they have read the book and never further: their highlights fainter under the words with a dotted line, their notes in the margin column under their name, each person in a colour of their own. *Highlights* (Shift+B) switches them off one person at a time or all at once. Their words are shown as plain text, and what is larger than a space takes is left out. A margin note, yours or theirs, can be kept as a fact of a thing in the book's graph, learned where the note is (*Keep as a fact* on the card, `omabook annotations <book> --fact <note> --thing <name>`, `annotation_to_fact`); `omabook annotations <book> --others` and `annotations_others` list theirs.
- Book ink (#83): on the pages of a PDF or a comic, D (or *Write* in the bar, or the menu) lets you write and draw on the page itself with a pen, or the mouse; a finger still scrolls and zooms, and a palm is ignored while the pen is near. The bar above the page picks the pen or the eraser and one of four inks, and the pen's other end erases. The ink stays where you put it at every zoom and in every layout, is undone and redone a pause of the pen at a time (Ctrl+Z, Ctrl+Shift+Z), on whichever page it was, and Shift+D puts it away to read the pages as they were. Each page with ink is listed under *Highlights* (Shift+B) with the part of the page it covers, to go there or erase it. It is kept in the change log, a few bytes a point, and goes to your other computers at a sync, where what each of them wrote on a page is all kept.
- Highlights and margin notes on the pages of a PDF and a comic (#115): select a PDF's words as in any book to highlight them or write a note on them (Shift+N, or *Write a margin note* in the menu); a comic's pages are pictures, so there you drag over a panel with the mouse, press and hold it with a finger, or press V and move the part with the arrows (Shift makes it larger or smaller), and choose a colour or *Write a margin note*. A note is marked on the page and opens on a card beside it; E goes through those on the pages in sight. A highlight on a panel is listed under *Highlights* (Shift+B) with that part of the page. Notes and highlights on a PDF's words are found again by their words in another edition, those on a panel by their page, and all go to your other computers. The library's format goes up by one for them (a copy is kept first).
- Search in your notes (#115): Find (/) finds the words in your highlights, margin notes and bookmarks as well as in the book, listed first, and `notes:` in front looks only there; in the library, `notes:harbour` finds the books whose notes, highlights, bookmarks or ink hold the word (`omabook search` too). Where a model is chosen to read handwriting (config.json's `recognition.ink_model`), the book ink on a page is read once the pen rests, by your own servers only and never a hosted one, and found by its words.
- A plugin can record and play sound (#79): `omabook.audio.record({file, onLevel, onStopped})`, with the `microphone` permission, records from the microphone (through PipeWire) into an Opus file under the plugin's `data/` folder, about 4 KB a second of speech and sound for hours, written a second at a time so a recording cut short keeps all but its last second. It says the moment it began, pauses and resumes (each stretch with its own start, so a moment in it is a moment of the day), and how loud it is for a meter. The first time a plugin records you are asked in the window, and while it records a red mark at the top of the window says which plugin, for how long and how loud, with *Stop*. `omabook.audio.play(file, {at, onPosition, onEnded})` plays one from anywhere in it, seeks while it plays, and says where it is ten times a second; `omabook.audio.info(file)` says how long one is. Omabook now needs `qt6-multimedia` and `opus`.
- A plugin can have a view of its own (#77): `omabook.ui.view({id, title, source, key})` shows a QML file of its folder in place of the shelf, or beside the page while a book is open, where it is a pane you drag wider or narrower and lies over the page in a narrow window. Its key, and its entry in the shelf's and the page's ⋯, open it and put it away; so can its own item on the shelf, or the plugin (`omabook.ui.showView`, `closeView`). Backspace goes back within it and then out, Escape closes it, and the plugin's commands for its view work while it has the keyboard, all in the help under *Plugin views*. Its header has the way back, its title and a ⋯ for a mouse and a finger, in your theme, and it can hold an `InkSurface` to write on. A book opened from it is read over it, and closing the book comes back to it.
- Margin notes by hand (#90): with a pen, write on the text (anything that isn't a highlight's line, loop, bar or scribble) or in the margin column beside it, and a margin note is written on the line there, its ink what you wrote. Where there is a margin column the note stands in it beside its line and the pen goes on writing on it; in a narrower window it opens on a card beside the line. The pen's other end erases; a click or a tap on the note shows its tools: undo and redo (Ctrl+Z, Ctrl+Shift+Z), the eraser (X), and its words (W). The ink is kept as strokes and goes with the book to your other computers, where it is found again by its words in a new edition, or listed among the lost notes, as a typed note is. Once the pen rests, the handwriting is read by the vision model of your AI server, on this computer or your tailnet only, unless you ask for its words on a note and allow hosted servers under *Settings*; what is read is searched by *Find in this book*, which now finds margin notes too, typed and handwritten. Erasing a note's last stroke removes it.
- Reading statistics and a goal for the year (#68). `Shift+R` on the shelf (or its list of commands, or the goal beside the number of books) shows a year's reading: the time read, the days read on and in a row, the books finished and how much was read in whole books, by month as bars of the time or of the books, and as a table; every year's beside it; and each book's, when it was begun and finished and how many days and hours that took. For the whole library or one collection. Set a goal of books or of hours there, or with `omabook stats goal 24 books`: the shelf shows how far it is beside the number of books, quietly, and your other computers take it at the next sync. The time is counted while a book is open in the reader, the time away from it (five minutes and more without moving) left out, from this version on; the rest is worked out from what the library already knew. `omabook stats [--year y] [--collection c] [--book id] [--json]` and the `reading_stats` and `reading_goal_set` tools say the same. All of it is counted on your computer; nothing is sent. The library's format goes up by one for the time (a copy is kept first).
- Annotations go in and out (#86): Calibre's highlights now come across in their colours, and a note on one as a margin note on the same words, all found by their words when the book is first opened (a highlight brought in before brings its note the next import). `omabook annotations <book|all>` lists a book's highlights, margin notes, bookmarks and pages with ink, adds a highlight or note on words of the book (`--add highlight --section 2 --words "…"`), changes one's note, colour or name, removes one, and exports them: `--export markdown`, `--export readwise` (the CSV Readwise imports), and for a PDF book `--export pdf --output copy.pdf`, a copy with them written in as standard PDF annotations other PDF readers show (highlights in their colours, notes, book ink). Agents have the same as the MCP tools `annotations_list`, `annotation_add`, `annotation_change`, `annotation_remove` and `annotations_export`. The reading companion, `omabook ask` and `ask_book` are given your highlights and notes up to where you are, never past it, so you can ask what you highlighted about something; like handwriting and speech, they go only to your own AI servers unless you allow hosted servers in the settings.

### Changed

- The first opening after updating to 0.1.10 brings a library from format 36 up to 39, one step at a time (formats 37 to 39), keeping a copy of it first in `.backups` in the library's folder, as for every format change. An Omabook from before 0.1.10 no longer opens the library, but it does open that copy (#118, #115, #68).

### Fixed

- Why a book can't be opened, a catalog can't be reached or a file can't be added is said in the desktop's language in the window (Dutch, German, French, Spanish), not in English. Commands keep English for scripts; `--translated` says it in the desktop's language (#70).
- Why the AI couldn't answer (a server out of reach, a key refused, a limit reached, a model it doesn't have) and which model answered in place of a refused one are said in the desktop's language in the window too; a server past its rate limit or quota is no longer asked again on another model because its message mentions one (#119).
- On a desktop whose locale is C or C.UTF-8 the shelf, its groups and filters, annotation exports and the graph's lists sort names as they do in a language (numbers by value, case ignored), and a comic's pages come in order, rather than in byte order (#121).
- A sentence that counts one says it in the singular on the command line: "1 second", not "1 seconds" (#119).
- What a newer Omabook writes that this one doesn't know yet (a reading goal from a later version, say) is no longer lost at a sync: it is kept in the change log, shown nowhere, sent on to your other computers and kept through compaction, and once Omabook is updated it shows, taken in the first time the library is opened (after the copy an update keeps). Until now it was left out and never came, even after updating (#118). The library's format goes up by one for it (a copy is kept first).

## [0.1.9.1] - 2026-11-20

### Fixed

- Under fingers the contents pane stays inside its edge: its selected chapter, its scroll bar and *Close* no longer run over the page and the book's title beside it in a narrow window; the *Contents* and *Highlights* tabs shorten instead (#122).

## [0.1.9] - 2026-11-20

### Added

- Handwriting and speech can be recognised, for plugins first (#84): `omabook.recognize.ink(strokes)` reads ink through a vision model on your AI server (the ink drawn as a picture), and `omabook.recognize.audio(file)` writes out a recording, each word with its moment, through the server's OpenAI-compatible transcription service (a whisper server), else whisper.cpp on this computer. It runs in the background, one at a time, can be cancelled, and waits while the server can't be reached; what was recognised is kept in the change log by the hash of what was written or said and the model, so your other computers find it without asking again. Nothing goes beyond this computer and your tailnet unless you allow hosted servers under *Settings* (*Recognise handwriting and speech on hosted servers too*) and the plugin asks for it, such as for one notebook. config.json's `recognition` names the models and servers.
- A plugin can let you write and draw with a pen (#78): an `InkSurface` in its panel (`import Omabook`) draws a line as wide as you press, erases with the pen's other end (or the eraser, for a pen without one), whole strokes or the parts it goes over, and ignores your palm while the pen is near; a finger draws until a pen has been seen and scrolls after, and a mouse draws too. Undo and redo go a stroke, or an eraser's sweep, at a time. The strokes are data, a few bytes a point, sent once the pen pauses as one batch that `omabook.log.add` keeps (a notebook's page), and drawn back with `load` and `apply`; a page of thousands of strokes draws within a frame.
- A plugin can keep data of its own in the change log (ADR 0002, #76): `omabook.log.set(entity, id, fields)`, `omabook.log.add(entity, id, set, items, removed)` and `omabook.log.remove(entity, id, set, keys)` write it, signed as you, and `omabook.log.read(entity, id)` and `omabook.log.list(entity)` read it back. It goes to your other computers at a sync and merges there: of a field the later stays, and what two computers added to a set (the strokes of a page) is all kept, with an erasing, or a page torn out, going too. It is never a book, a collection or the graph, stays on your computers (no space takes it yet), is compacted like the rest, and is never sent to an Omabook from before, which would leave it out. A write of more than 64 KiB, or of more than 1000 items, throws; what comes over such limits from elsewhere is refused and said in the sync's summary. `omabook.log(...)` writes the plugin's log as before. The library's format goes up by one for it (a copy is kept first).
- Justified text is hyphenated by the book's language: a long word is broken at the end of a line where its language's rules allow, as LibreOffice breaks it, so justified lines are no longer filled with wide gaps. It uses the hyphenation dictionaries LibreOffice uses (`hyphen-en`, `hyphen-de`, `hyphen-nl` and the other `hyphen-*` packages); a language without one is set as before. *Hyphenate* in the *Aa* panel (the `hyphenation` reading-format option, for every book, a collection or one book) turns it off. The hyphens are only on the page: selected and copied text, search, the graph's marks and the places in a chapter are as they are without them (#69).
- Highlights in five colours (#81): select words (drag, a long press, or V and the arrows) and pick a colour in the menu beside them, or press 1 to 5 while selecting; with a pen, a line under words, a loop round them or a bar beside lines in the margin highlights them in the colour in use, and a scribble over a highlight takes it away. A click or a tap on one colours it anew or removes it. Each colour is readable on light and dark themes and has a line of its own under the words (solid, dashed, dotted…) for readers who tell colours apart less well. *Highlights* beside the page (Shift+B, beside *Contents*) lists the book's highlights in its order, one colour alone if you like, under the names you give the colours ("yellow = important"), with those no longer found in this edition to place again on selected words, and copies them as Markdown. They show in EPUB, FictionBook, Markdown and text books and on a PDF's pages (drag over a PDF's words to select them), travel to your other computers with their colour, and `omabook bookmarks <book> --color <colour or its name>` lists one colour's. Bookmarks no longer list highlights under the contents. The library's format goes up by one for the colour (a copy is kept first).
- A highlight keeps the words it is on, with a few before and after, and is found again by them when the book's file changes: a new edition, a typo fixed, a paragraph put in. One whose words are gone from the book is kept as a lost annotation, for the reader to place again or remove; `omabook bookmarks <book> --lost` lists them. Highlights from Calibre and earlier libraries are found by their words the first time their book is opened, and passages travel between one's own computers with the rest of the annotation (#80).
- Margin notes: select words and write a note on them (Shift+N, or *Write a margin note* in the menu beside the selection). Where the window has room, notes stand in a margin column beside the text, each at the height of its words, stacked where words are close, and stay beside them as the window or the type changes; the column is part of the page's layout, so it never moves the text while you write. In a narrower window, or under fingers, a mark where the words end opens the note on a card. E goes through the notes on the page from the keyboard: Enter edits one where it stands, Delete removes it, and a note left without words is removed. Notes go to your other computers at a sync and are found again by their words in a new edition; those whose words are gone are listed at the foot of the page, to be placed on other words or removed (#82).

### Changed

- The first opening after updating to 0.1.9 brings a library from format 32 up to 36, one step at a time (formats 33 to 36), keeping a copy of it first in `.backups` in the library's folder, as for every format change. An Omabook from before 0.1.9 no longer opens the library, but it does open that copy (#76, #110, #80, #81).

### Fixed

- A book without a cover that the search found by what you know of it no longer has its title run under its author line on the shelf: the title keeps above the author and the band that says what found it (#113).
- The graph's *Between books* view says when it shows part of what there is: "300 of 1,240 connections between books" in its header, with a note over the picture. The connections between the most connected things of the collection's graph come first, rather than the latest, and *Show More Connections* (also under Filter) shows 300 more at a time, up to 900 (#91).
- A thing renamed by hand in the graph of one top-level collection, an author or a theme two collections share, is called so in that collection's graph alone: the others keep the name their books gave it, or one of their own, and the name it had stays one of its names. Search and `knows:` find it there by its new name. With *Knowledge graph: one for the whole library*, a rename is its name everywhere (#110).

## [0.1.8.1] - 2026-11-20

0.1.8 was tagged but its package never built; this is the first release of what 0.1.8 brought.

### Fixed

- A relation of no book between a thing of a top-level collection's graph and one that every collection sees (put in by hand before collections had graphs of their own, or a plugin's world) is seen again in that collection's graph, and counts there in the order of the graph's window. Such relations were in no collection's graph once one of their ends was met in a book: Storyteller's plan lost a person's ties to the rest of the cast as soon as a chapter mentioned that person (#112).
- A plugin's world (Storyteller's story world and plan) is read and written whole, whatever top-level collections the books its things were met in are in: a sequel or a branch, whose world was met in the first story's book too, can go on when the two books are in different collections, and a plugin is told of the worlds of every collection, not only of the one with the most books. On the command line, `omabook graph show`, `find` and `add` with `--scope` read and add to a world without `--collection`, and `omabook graph scopes` without it lists the worlds of every collection (#112).

## [0.1.8] - 2026-11-20

### Fixed

- A book whose details are the same on two computers is no longer reported as taken at every sync from one of them: the details taken keep their time to the clock's count within a second, as the other computer's log says it, so a cover set in a second the clock ticked in more than once is newer there no more. And both computers compare a book's details as their logs say them, so a book is undecided from both sides or from neither (#106).
- A book's graph, its spoiler cut and the graph palette's list of books no longer read the whole knowledge graph for each book: the palette's list took over a second on a library of 1,500 books, and ten times that on one of 15,000 (#99).
- The graph centred on a thing in a large library counts what is around it at once: four steps out took over a second on a library of 1,500 books, and now takes a few hundredths of one (#100).
- An answer from a model that wraps it in HTML-like tags (`<panel>…</panel>`, `<div>`s, a stray `<span>`) is shown without them: in the reading companion, the library's answers, `omabook ask` and the MCP tools that answer questions, whichever AI answers. Markdown stays as it is, and so does a tag written in a code span or a code block. The companion and the librarian are also told to answer in plain text or Markdown (#105).
- What is written by hand on a thing two top-level collections share, a summary, another name or a relation, is seen only in the collection's graph it was written in, and a relation two collections' books both tell keeps each book's note: one collection's book or hand no longer changes what the other reads of it. A book in two top-level collections is offered the things of the other books of both to connect to, each connection seen only where both its ends are (#109).

### Changed

- Searching the knowledge graph by its words looks them up in an index of the graph instead of reading every thing: the AI's context for a question of the whole library, the graph window's search and the MCP tool `graph_find`. A word finds a thing by the start of one of its words, case and accents aside (`mara` finds *Mára*, in Cyrillic and Greek as well), and no longer by a piece from inside one (`enn` no longer finds *Venn*). What `knows:` searches in is brought up to date by reading again only what changed, not the whole graph after every change, and `omabook search` reads only what its words can find (#102).
- The graph's window shows one top-level collection's graph at a time, or that of the books in no collection (*Unfiled*), never all of them together: its name at the top lists the others with how many books each holds, as `C` does, and `PgDown` and `PgUp` go to the next and the previous. The chronology opened from the graph shows the same one and switches the same way, the one shown last is shown again, a book's graph opens in a collection the book is in, and *Filter* offers only the collections inside the one shown. With *Knowledge graph: one for the whole library* in the settings, which now says what each choice means, there is one graph and nothing to switch (#96).
- The graph's window opens quicker on a large library: it shows a collection's most connected things first by how many relations each has there, which the library now keeps as the graph changes rather than counting for every thing each time it opens, five times quicker on a library of 15,000 books (#101).
- The first opening of a large library after an update, which takes all of it into the change log, is about four times quicker: 23 s in place of 102 for a library of 15,000 books. Each statement it runs for every book, thing and relation is prepared once, a commit waits for the disk only at checkpoints of the write-ahead log, and a large library keeps what the database planner knows of its tables up to date as it closes (#104).
- The first opening after updating to 0.1.8 brings a library from format 23 up to 31, one step at a time (formats 24 to 31), keeping a copy of it first in `.backups` in the library's folder, as for every format change. An Omabook from before 0.1.8 no longer opens the library, but it does open that copy (#94, #95, #99, #101, #102, #103, #109).
- Syncing a large library is quicker: each sync reads of the change log only what the other computer lacks, and what it says it holds, not all of it each time; and the log another computer brings in when it is paired is compacted in that same sync, of what both have seen, so it no longer sits beside the snapshot that says the same (#103).
- The knowledge graph keeps, for each thing, fact and relation, which top-level collections see it: those of the books it came from, a book in two collections in both, and a theme or an author two collections' books share once, seen from both, with each fact only where its book is. It is worked out once as a library is brought up to date (a copy kept first), kept as the graph grows and as books go into collections, and taken by your other computers from what a sync already carries. Nothing shown changes yet. The setting that links the whole library is now *Knowledge graph: one for the whole library, not one per top-level collection* (`"graph_one_tenant"` in `config.json`; `"graph_across_collections"` from before still says so) (#94).
- Moving a book to another top-level collection, taking it out of one, or removing a collection moves what the book taught with it: its facts and relations go to its new collections, and a thing only it taught leaves the old one, while what other books share stays. It takes a moment however large the library, and your other computers work out the same from the collections a sync carries (#97).
- Each top-level collection now has a knowledge graph of its own, and nothing of another shows in it: the graph window, search and `knows:`, the reading companion, *Ask about your library* and the suggestions, the command line and the MCP tools, export, the chronology, scripts and the graphs someone shared each read one collection's graph (books in none have one of their own, Unfiled). A theme or an author two collections share shows in both, each with only what that collection's books said of it. What you put in by hand, and a question asked of the library, stays in the collection it was made in. `omabook graph`, `ask all` and `suggest` take `--collection`, and the MCP tools `collection`; without it they use the book's, or the library's only one, and otherwise say which there are. The setting *one for the whole library* shows everything as before (#95).

## [0.1.7.1] - 2026-11-20

### Fixed

- A book a plugin made and marked to travel with its world (`file: true` from `omabook.sharing.register`'s `worlds`) now carries its file, also when the space's files switch is off: only that book's file, and only of a book the plugin made, never a person's. It goes as the space's book files do, sealed in a shared space's folder or beside a published space's file, checked against its hash, and comes to a member with the space, at their `omabook spaces sync` or as they import the space's file, when their copy of the book has no file of its own. `omabook graph show --scope` and the window's graph show a world shared with you by its layer's name (`<space>/<scope>`), cut where you are in its book, as a plugin reads it (#107).

## [0.1.7] - 2026-11-20

### Added

- As the AI builds a book's knowledge graph, it notes when the events happen, as far as the book says: a date, a year or a span on the real calendar or the story's own, "around" where the book hedges, or only the book's words for it ("three years before the war"); which events come before or after others, as a flashback tells it, with an order it concluded marked as inferred; and the timeline each event is on: the book's own, its series', a world several books share, and real history for real dates, where books with nothing else in common meet. A series' or a world's timeline is shared only by books on the same side of a library split into top collections. Each is revealed where the book says it, so nothing shows before the reader gets there, and what the model gives that is no time or no order is dropped, never kept. `omabook graph build` (and the MCP tool) counts them under `"chronology"`: the times, orders and placings kept, and how many were dropped; `--again` reads them into the graph of a book built before (#42).
- The AI can be a server that speaks the OpenAI-compatible API: **A server (OpenAI-compatible)** in Settings, `ai_provider: "openai"` with `ai_endpoint` in `config.json`. Omarchy's own local models (`omarchy agent local`, the one running here or one paired from the tailnet, with the key Omarchy keeps, read again for every question), Ollama on this computer or another one, OpenAI with `OPENAI_API_KEY` or a key of your own, or any other by its address (OpenRouter, Groq, LM Studio, llama.cpp, vLLM, ...). Answers stream, the system prompt and the conversation go as they are, and a thinking model's working is never shown, also where a server sends it inside the answer between `<think>` tags. Both model rows list the server's models, kept for each server; Ollama's `…:cloud` models are marked *runs elsewhere* and never used unless picked. A refused model is asked again of the main one, a server that can't be reached says so, and Settings says when `http://` sends the text unencrypted beyond this computer and the tailnet. Keys are kept in the keyring, never in `config.json` or the log. Automatic is unchanged: it never switches to a server by itself. `omabook ai use|models|key` does the same on the command line, and `omabook info --json` says which server and whether a key is set (#32).
- `omabook chronology` tells the events of the books you read in the order they happen in their world, not the order you read them in: of every timeline (a book's own, a series', a world's, real history) its events in order, with each time as the book says it (`1942`, `1939-09-01 – 1945-09-02`, `about 3019 (Third Age)`, “long ago”) and where it was said, which timelines line up, the events no time or order is known of yet, and each contradiction with where every statement in it was said and which was set aside. It is cut where you are in each book; `--upto` cuts one book at a section and `--whole` takes everything, read or not. `<book>`, `--series` and `--collection` choose the books, `--timeline` one timeline, `--from` and `--to` a stretch of time (on `--calendar`, or each timeline's own), with how many of the events are shown; `--json` for scripts, and `--format json|csv|graphml|dot [--output file]` for other tools: CSV one row per placed event with its timeline, rank, time as said, extent and where it was said, GraphML and Graphviz with the order as edges. `omabook graph chronology` is the same command. A library kept apart by its top collections answers a part for each. By hand: `omabook chronology set-when <event> <time>`, `order <event> before|after|during|same <other>`, `place <event> on <timeline>` and `timeline add <name> [--kind world]`, each checked and refused with why, and marked as put in by hand, which wins over what the books say. The MCP tools `chronology`, `chronology_set_when`, `chronology_order`, `chronology_place` and `chronology_timeline_add` do the same for an agent (#45).
- The chronology: when the events of the books happen in their stories, not the order they are read in. **T** on the shelf shows the selected book's, **Shift+T** the open book's, and **T** in the graph that of what it shows (a book, a series, a collection or everything read). One lane for each timeline (a book's own, a series', a world's, real history) under the ruler of its calendar, from centuries down to minutes; lanes that line up are on one axis, by date where the books give one and in order where they don't. A moment is a mark, a span a bar, an event during another sits under it, and *you are here* marks the event you came to last. What has no time or order is listed apart, and an event in a contradiction is ringed, its card saying what was said where and which was followed. A tap on an event shows its card, with **Back to the page** it was revealed on and **Show in the graph**. Filters by timeline, book, series, collection, character, place, group or theme, only what was met in a book, and a stretch of time; zoom and pan with the keys, the wheel, a drag or a pinch. Everything is cut where you are in each book; the graphs of collections you subscribe to are laid in, hollow, and a library split into top collections shows each apart (#44).
- The chronology is described in the README, in a help page of its own (`omabook help chronology`, and under `?` in the window), and in the skill for coding agents (#46).
- Bookmarks travel between your own computers: a sync carries each one made, renamed or removed on either, at the same place in the book, and the highlights and bookmarks taken in from Calibre with them. A sync with an Omabook from before 0.1.7 carries none of them, as before, and sends them once that computer is updated. `omabook bookmarks <book> --rename <bookmark> --as <words>` renames one (#66).
- A space can carry its books' files, when its owner allows: books you own you may share with anyone you allow (#63). Off until switched on, by the owner of a published collection (*The books' files* in the publish dialog, `omabook collections share --with files`, `omabook spaces files <space> on|off`) and by any writer of a shared space (`spaces files`, the MCP tool `space_files`); whoever turns it on is told that the files go to everyone the space reaches, and `omabook spaces` says which spaces carry them. The space names each file by its format, hash and size, never where it lies. A file is fetched only when wanted, when its book is opened in the window or with `omabook spaces fetch <book>` (`space_fetch_file`), taken only when it has that hash, and only for a book with no file: a copy of your own stays as it is. A shared space's folder holds the files sealed with its key beside its batches, under names that say nothing of them, written by whoever has each at their sync; a published space's file has them beside it, in `<name>.omabook-files`, never inside it; a gist carries none, and says so.
- A book the search found by what is known of it says which thing found it on the shelf too, not only in the details: along the foot of its cover in the covers and the carousel, on the book pulled out of the spines, and after its title in the list (*Mara Venn (Character)*), by the name you know it by at your place in the book. A thing of a graph someone shared carries the mark of a shared graph, and says whose to a screen reader (#10).
- A plugin's worlds go with a collection you publish or share (#65). A plugin says what of its own a collection takes with `omabook.sharing.register({worlds(context)})`, asked when the collection is published (`omabook collections share`) or a shared space is founded (`omabook spaces create`); of what it answers only a world (a scope of the graph) the plugin made goes, of a book it made, and only with the graph: never a book by a person, never a scope it didn't name, such as a story's plan. What goes is cut at your place in the book. Whoever gets it sees it as a layer, read-only and cut at their own place: `omabook.graph.layers()` lists them, `whole`, `scopes` and `copyScope` know them. `omabook.spaces.add(space, book)` puts a book the plugin made into a shared space you write, with its world, signed as you at the next sync; it throws for a reader. A world's `file: true` is kept with it for the space's book files (#63). The library's format goes up by one for it (a copy is kept first).

### Changed

- A long press on a book with a finger lists what can be done with it, as a right click does, beside where it was pressed, in every view of the shelf; its details are one of what is listed. Before, holding a book only opened its details, and the list was reached only from the details' *More* (#9).

### Fixed

- The graph of everything read, in a library with more than the 2,000 things the window draws at once, no longer passes them off as all there is: its header says how many there are, `2,000 of 6,965 things · 8,685 of 17,192 relations`, and a word over the picture says the most connected are shown and that finding a thing, centring on one or picking a book under *Filter* reaches the rest. Centred on a thing, past the 400 nearest it says so the same way. `omabook graph show` and `omabook graph node` (and the MCP tools `graph_scope` and `graph_node`) answer a `"total"` of nodes and edges, and a `"cut"` when not all are answered, which the plain output says on its last line; `omabook graph scopes` counts each scope's things without loading them (#64).
- A book whose reading place was set without a percent (`omabook progress <book> --section 3`, or a plugin's book in a format the command hadn't loaded) counts as begun: what you know of it is no longer taken for nothing, in the graph you share and in what a shared graph shows you (#65).
- Adding the very file of a book a subscribed or shared space made a wishlist entry of fills that entry, also when the file's own details differ from the space's (another title, another ISBN), rather than adding the book a second time beside it (#63).

## [0.1.6.1] - 2026-11-19

### Fixed

- `omabook sync --dry-run` between two computers that keep the change log says what a sync would do and keeps nothing on either side: its journal says how many operations *would* be sent and taken, and before the two computers ever synced it no longer reports every operation as refused, which a sync, pairing them first, takes. The details left undecided are counted once per book, not again at the end of a sync that moved books, and only where the words differ: a cover saved apart on each computer, with no time to say which is newer, no longer makes a book undecided, as before 0.1.6; `--details mine` or `theirs` still settles those that differ, cover and all (#59).
- The first command after an update, with a plugin installed, no longer takes two minutes: bringing the library up to date ran the plugins, which opened the library and waited for the lock their own program held, until it gave up and stopped them. A command that only lists books runs no plugin, and a library opened again by the program setting it up is not waited for (#60).
- A copy of a book you removed on one computer, a duplicate of one you kept there, no longer removes the other computer's copy of that book at the first sync after updating to 0.1.6: a book is removed by a sync only when the other computer no longer has it, by its files or, for a book without a file, by its names (an identifier, its ISBN, its title and authors), as before 0.1.6. A computer that lost its copy that way gets the book back at the next sync, with its details and reading, and that removal never travels back to remove the copy that was kept. A book arriving that way is no longer named after its file, without its details (#58).
- Opening a library another program wrote to, or a copy of it put back from a backup, no longer counts as removed the books only another computer had, such as one whose file didn't arrive at the last sync, or one that came after that copy was made; the next sync could remove them there. Only a book this computer had and no longer has is taken as removed; the others are left to the next sync, which brings them (#61).

## [0.1.6] - 2026-11-19

### Added

- `omabook identity` prints your id and its fingerprint: the public half of a key pair made the first time it is asked for and kept in your Omabook data folder (`~/.local/share/omabook/person.key`), readable only by you, which signs what you write (#47, #48). A key an earlier build kept beside the library is moved there once, so a library folder synced elsewhere no longer carries it (#48).
- `omabook identity` also lists your computers paired into your personal space (#48).
- `omabook collections import <file> [--as <name>] [--dry-run]` (and the MCP tool `collection_import`) subscribes to a collection someone shared as an `.omabook-space` file: the shared space is kept read-only beside your library, never merged into it. Its books you have are matched (the same file, an identifier or ISBN, or title and authors, as the tidy finds them), the others become wishlist entries, in a collection of yours of its name or the one you give, with a collection inside it for each of the shared ones; one of that name already there is added to, never emptied. A newer file of the same space brings only what is new, the same file twice changes nothing. Its knowledge graph stays in the space, apart from yours. `omabook collections unsubscribe <name>` (`collection_unsubscribe`) drops the space and keeps your collection. The library's format goes up by one for it (a copy is kept first) (#4).
- Share a collection by link (#7): `omabook collections share <path> --gist` sends its snapshot to a gist through GitHub's command line, `gh`, and prints the link; the gist is secret unless you add `--public`, and sharing again updates the same gist, so the link stays. `omabook collections import <link>` takes a gist's link or id, or a file of a GitHub repository (its page or raw link), and follows it: `omabook collections import --follow [<name>]` checks it for a newer version and shows what it would change (books, collections and the graph's things, facts and relations, new, changed and gone), taking it in only with `--yes`, and then only the operations you don't have yet. Omabook keeps no GitHub account or token of its own: `gh` sends, and reading asks GitHub as plugin installs do. The MCP tools `collection_share` (`gist`, `public`) and `collection_import` (a link, `follow`, `yes`) do the same. The library's format goes up by one for it (a copy is kept first).
- `omabook collections share <path>` (and the MCP tool `collection_share`) publishes a collection as a space others can follow, and with `--output <file>` writes its snapshot, an `.omabook-space` file to give them. It first shows what goes in, counted by kind, and what stays out: the books' files always, and your graph (`--with-graph`), questions, stars and reading (`--with questions,ratings,progress`) unless you switch them on; `--dry-run` shows only that. Of the graph only what you have read goes, nothing past your place in a book, and what you read later follows. The space follows the collection: renamed, books in or out, details changed, the next snapshot says so, and its operations keep their numbers. Switching a part off later takes it back: the next snapshot holds none of it, and those following the space are told to drop it, as they are when the collection is deleted. The library's format goes up by one for it (a copy is kept first) (#3).
- A collection you subscribed to shows its knowledge graph beside yours: in the graph's window and its cards, as marks on the page, in a search by what is known (`knows:`), in `omabook graph show` and the MCP server, and in what the AI is told. Always only as far as you have read each book yourself: nothing of a book you haven't begun or only wish for, more as you read on, and never more for a place asked for further on. What comes from it says whose it is ("From Ada's shared graph"), and none of it is written into your own graph; unsubscribing takes it away (#5).
- `omabook spaces` lists the spaces you are in, with their kind, your role and their members. Shared spaces, several people writing one collection (a household library, a book club): `omabook spaces create <name>` founds one of a collection of yours, `spaces invite <space> <person-id> [--role reader|writer]` makes someone a member and writes an invite only they can open, `spaces join <invite-file>` joins, and `spaces sync <space> --folder <dir>` brings it in step through a folder something else syncs (Syncthing, a mounted share), which holds only sealed batches. Writers change the space by changing their collection of it; readers get every change and can't write; whatever isn't signed by someone who was a writer at its time is refused and said; `spaces remove` removes a member. The space never changes your own books, only your collection of it. MCP tools `spaces_list`, `space_create`, `space_invite`, `space_join`, `space_sync` and `space_remove_member`. The library's format goes up by one for it (a copy is kept first) (#38).
- Publishing and subscribing in the window: **Shift+P**, the ⋯ menu, the list of collections (**C**) and a collection's own dialog publish a collection, saying first what goes in (counted as `collections share` counts it), what never does (the books' files) and each part of yours with its switch, all off until switched on, and asking the name you go by the first time and where to save the `.omabook-space` file, or that it goes as a link too (a gist, secret unless you say so, its link copied for pasting). **Shift+O** or the ⋯ menu picks such a file to subscribe to, one dropped on the window is offered too, and a link can be pasted: before anything is written it says which of its books you have, which become wishlist entries, the collection they go in (its name yours to change) and that its graph stays a layer of its own. A collection a shared space fills is marked as someone else's on its tab and in the list, and its dialog unsubscribes from it, keeping the collection; one followed by its link looks there for updates and says what changed, taking it in only when you say so. "From Ada's shared graph" is translated now, and unsubscribing by a command or an agent while the window runs takes the shared graph out of its search at once (#6).
- `omabook sync` between your own paired computers now carries the shared spaces you are in and the collections you subscribed to: join a space or subscribe on one computer, and after the next sync your other computers are in it too, with the space's key (kept readable only by you), your collection of it, and where a subscription is followed from. What arrives is checked as anything from elsewhere is (a shared space's writes by its members' roles and signatures), and a subscription's graph is shown as far as you have read on each computer. Unsubscribing on one computer unsubscribes the others at their next sync. None of it goes to a computer that isn't you: it is sealed to your key and signed with it, and an Omabook from before gets none of it (#51).
- A page on sharing in the help (`?`, `omabook help sharing`), the README and the skill: publishing a collection as a file or a link, subscribing to one, following it, shared spaces, and keeping your own computers one person, with the spaces and subscriptions a sync carries between them; and plainly what is never shared (the books' files; your graph, questions, stars and reading unless you switch each on; anything outside the collection; your computers' names) and how spoilers are kept. *Other computers* in the help says what a sync leaves out as it is now. What's new for the next release says it too (#8).

### Changed

- Each library keeps global ids, a hybrid logical clock and a change log alongside its tables; `omabook sync` uses the clock across computers whose wall clocks differ and merges book details field by field (#35).
- The first start after updating to this version brings a library up to date about three times faster, and it grows far less: the change log starts with the library as it was written as one snapshot, rather than every detail as a signed change of its own, and the snapshot is kept without an index beside it. On a library made of 1,560 copies of the test samples, from 1.9 MB to 8.7 MB instead of 15 MB, in 4.6 s instead of 13.3 s. While it runs the window says "Bringing your library up to date…", where it used to look frozen, and a command says so on standard error. The library's format goes up by one for it (a copy is kept first) (#54).
- Between two computers with this Omabook, `omabook sync` carries reading places through the change log: the first sync makes their personal spaces one, only the places that changed travel, and the manifest leaves them out. With an older Omabook the sync works as before. A place that arrives this way is no longer counted as a day's reading on the computer it arrives at (#36).
- Between two computers with this Omabook, `omabook sync` also carries books' details and what is said of their reading (shelf, stars, finished day, paper copy, names elsewhere) through the change log: each computer takes what is newer on the other itself, only a cover is still given as a file, and the manifest leaves the details out. Details from before their times were kept stay undecided, as before, until `--details mine` or `--details theirs` (#37).
- The collections go through the change log too between two computers with this Omabook, merged field by field: a collection renamed or moved on one computer is the same one on the other, not a second (#37).
- A book's removal goes through the change log too between two computers with this Omabook: the other computer removes it itself, by the same rule as before (all of it removed, and unchanged there since), and keeps the time it was removed; the manifest leaves removals out (#37).
- The knowledge graph goes through the change log too between two computers with this Omabook, so the manifest a sync asks for now names only each book and its files. A thing known by another name on the other computer is matched once, by the rules the graph sync always used, and stays matched (#37).
- Every change written to the library's change log is signed by you, and a sync between two computers with this Omabook carries the signatures and checks each before taking anything in: a change that is not as it was signed is refused, never applied, and the sync says so. Changes from an older Omabook, which are unsigned, are taken only from your own computers. The library's format goes up by one for it (a copy is kept first) (#48).
- The first sync between two computers with this Omabook pairs them into one personal space with one person: the computer whose id is not kept takes on the other's key, over the same ssh the sync runs on, so all your computers sign as you (#48).
- The library's format goes up by one (a copy is kept first, as for every format change): the change log gains a snapshot per space, so a sync reads the operations that still matter instead of all of them, and those it no longer needs, that every computer of the space has seen, are dropped (#37).

- Compacting the change log now makes the library smaller: the snapshot of a space takes the place of the operations it covers instead of keeping a copy beside them, so of what every computer of the space has seen only what came after the snapshot stays. The library's format goes up by one for it (a copy is kept first) (#2).

### Fixed

- `omabook spaces --help` prints its usage once, as `omabook collections --help` does, with the ellipsis no longer garbled (#52).
- A plugin installed from a folder or a .zip gets the name its repository on GitHub gives it: `omabook plugin install ~/dev/omabook-storyteller` installs `storyteller`, as `omabook plugin add jellespijker/omabook-storyteller` does, so `omabook plugin run storyteller …` works either way. One installed earlier under the folder's name (`omabook-storyteller`) is the one a new install replaces (with `--replace`, or in the window), keeping what it saved in its `data` folder, so it isn't there twice (#20).
- A book a plugin made, synced to another computer, is that plugin's own there too once the plugin runs: a sync still never carries the plugin's mark, but a book whose every file is in a format that plugin reads (a Storyteller `.story`) is claimed by it when it loads and when the book arrives, so Storyteller can continue, fork and branch a story there. A book in a format Omabook reads itself (an EPUB, a PDF) is never any plugin's, nor one two plugins read (#28).
- A book in a plugin's format (a Storyteller story) syncs to a computer where that plugin isn't installed, and from one, instead of failing with "book.story is not a book format Omabook knows": it is kept there with its world (the story's knowledge graph), its details say "Needs the Storyteller plugin to be read here" with a button that installs it, and opening it says how to install it. The plugins' registry says which formats a listed plugin reads. An Omabook from before this one, which can't keep such a book, is skipped with the reason and the plugin to install there (#25).
- Removing a member from a shared space (`omabook spaces remove`, `space_remove_member`) changes the space's key: the new key is handed, sealed, to each member left, in the space itself, so that one who was away takes it at their next sync and reads on, and the one removed can't open what is written after. What they write past what the remover held of them then is refused and said, even when they date it before their removal. Older keys are kept (readable only by you) so what was written before stays readable, an invite hands over all of them, so does `omabook sync` to your other computers, and when two writers remove someone at the same time every member settles on the same key (#49).
- No `QSqlDatabase requires a QCoreApplication` warning after library commands (#31).
- Opening a library from two places at once (the window and a command, or two commands), the first time or the first time after an update, no longer fails with "the library can't be set up" or "a copy of it couldn't be kept first": one sets it up, brought up to date with one copy kept, and the other waits and opens it when it is ready (#11).
- A computer that a sync paired into another person keeps what it was in spaces as the person it was: that person's key is kept (`former-persons/` in your Omabook data folder, readable only by you), so an invite sealed to it still opens; in a shared space where it was a writer it makes you, as you are now, a writer, and goes on writing; where it was a reader it goes on reading; and a collection it shared stays the same space, now yours as you are, so those who follow it take what is new (#50).
- `omabook sync`, the window's sync status and the sync log now report knowledge graph changes taken and sent (#31).
- Knowledge graph sync now settles in a single sync when two libraries call the same thing by different names, without merging separate local things that share another name (#31).

## [0.1.5.2] - 2026-11-16

### Fixed

- A sync carries the knowledge graph: what was noted while reading a book on
  one computer is on the other too, merged with what is known there, each
  fact at the moment it was revealed (#30).

### Added

- A harness that checks every change the same way, whoever makes it: modern
  C++23 (clang-tidy, ast-grep rules), the layers of `src/`, file-size and
  function-complexity budgets, formatting, secret scanning
  (Talisman) and an issue number in every commit message. It runs in the
  agents' edit hooks, on commit, and in CI (#29).

## [0.1.5.1] - 2026-11-16

### Changed

- `omabook plugins enable` and `disable` take a plugin's plain name, and say
  what a name could mean when it is unclear (#27).

### Fixed

- A plugin's mark stays out of a sync, so a story's names arrive and the
  sync settles.

## [0.1.5] - 2026-11-16

### Added

- Pages or scroll: a book is read as pages, each chapter starting on a page of
  its own and a PDF page shown whole, or as one column that runs on from
  chapter to chapter. A turn never shows a line twice.

## [0.1.4.3] - 2026-11-15

### Added

- Sort within one collection: `omabook collections sort <name>`.

### Fixed

- A book is read again when its file moved while it was being reread.

## [0.1.4.2] - 2026-11-15

### Fixed

- Sync takes books without a file (paper books, wishes, reading-site shelves),
  and every book's shelf and stars.
- The README downloads the package before installing it, as pacman wants a
  signature for a link.

## [0.1.4.1] - 2026-11-15

### Fixed

- The page-width tests measure in characters of the reading font, whatever
  fonts the machine has.

## [0.1.4] - 2026-11-15

### Added

- One, two or three pages side by side, with lines as long as read well (66
  characters in your font at your size).
- Back to the moment, without spoilers: the map says when each thing was
  revealed and takes you to that line.
- Your library as a folder in Folio, the file manager.
- Write a story from the shelf, with the Storyteller plugin.
- Collections: named parts of one library, as tabs above the shelf.
- Search what you know, or ask the AI to find books for a question.
- Plugins to try: a list to install from with one click, each checked first.
- Every key a click or a tap away: the ⋯ menus and a book's right-click menu.

## [0.1.3] - 2026-11-15

### Added

- The Aa panel beside the page: font, size, line width, spacing, indent,
  margins and alignment, for every book or only this one.

## [0.1.2] - 2026-11-15

### Added

- Omarchy's themes everywhere, followed as they change, and a theme chooser.
- The graph in the text: the people, places and things the map knows are
  marked on the page.

## [0.1.1]

Not tagged on its own; it shipped in 0.1.2.

### Added

- A knowledge graph for books already read, with what it will cost first.
- Plugins from GitHub that keep themselves up to date.
- Panes as wide as you like.

## [0.1.0] - 2026-11-14

The first release: five views of the shelf, filtering by typing, books on
paper and wishes, a reading companion that can't spoil, tidying the library,
suggestions of what to read next, changing Omabook by asking, plugins and
scripts, sync with other computers, a knowledge graph of what you read,
reading sites (Goodreads, Open Library, Hardcover), and help you can search.

[Unreleased]: https://github.com/jellespijker/omabook/compare/v0.3.0...HEAD
[0.3.2]: https://github.com/jellespijker/omabook/compare/v0.3.1...v0.3.2
[0.3.1]: https://github.com/jellespijker/omabook/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/jellespijker/omabook/compare/v0.2.2...v0.3.0
[0.2.2]: https://github.com/jellespijker/omabook/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/jellespijker/omabook/compare/v0.2.0.2...v0.2.1
[0.2.0.2]: https://github.com/jellespijker/omabook/compare/v0.2.0.1...v0.2.0.2
[0.2.0.1]: https://github.com/jellespijker/omabook/compare/v0.2.0...v0.2.0.1
[0.2.0]: https://github.com/jellespijker/omabook/compare/v0.1.10.3...v0.2.0
[0.1.10.3]: https://github.com/jellespijker/omabook/compare/v0.1.10.1...v0.1.10.3
[0.1.10.1]: https://github.com/jellespijker/omabook/compare/v0.1.10...v0.1.10.1
[0.1.10]: https://github.com/jellespijker/omabook/compare/v0.1.9.1...v0.1.10
[0.1.9.1]: https://github.com/jellespijker/omabook/compare/v0.1.9...v0.1.9.1
[0.1.9]: https://github.com/jellespijker/omabook/compare/v0.1.8.1...v0.1.9
[0.1.8.1]: https://github.com/jellespijker/omabook/compare/v0.1.8...v0.1.8.1
[0.1.8]: https://github.com/jellespijker/omabook/compare/v0.1.7.1...v0.1.8
[0.1.7.1]: https://github.com/jellespijker/omabook/compare/v0.1.7...v0.1.7.1
[0.1.7]: https://github.com/jellespijker/omabook/compare/v0.1.6.1...v0.1.7
[0.1.6.1]: https://github.com/jellespijker/omabook/compare/v0.1.6...v0.1.6.1
[0.1.6]: https://github.com/jellespijker/omabook/compare/v0.1.5.2...v0.1.6
[0.1.5.2]: https://github.com/jellespijker/omabook/compare/v0.1.5.1...v0.1.5.2
[0.1.5.1]: https://github.com/jellespijker/omabook/compare/v0.1.5...v0.1.5.1
[0.1.5]: https://github.com/jellespijker/omabook/compare/v0.1.4.3...v0.1.5
[0.1.4.3]: https://github.com/jellespijker/omabook/compare/v0.1.4.2...v0.1.4.3
[0.1.4.2]: https://github.com/jellespijker/omabook/compare/v0.1.4.1...v0.1.4.2
[0.1.4.1]: https://github.com/jellespijker/omabook/compare/v0.1.4...v0.1.4.1
[0.1.4]: https://github.com/jellespijker/omabook/compare/v0.1.3...v0.1.4
[0.1.3]: https://github.com/jellespijker/omabook/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/jellespijker/omabook/compare/v0.1.0...v0.1.2
[0.1.0]: https://github.com/jellespijker/omabook/releases/tag/v0.1.0
