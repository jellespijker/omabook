<!-- Paper books: https://jellespijker.github.io/omabook/docs/paper-books.html -->

# Paper books

A book can have paper copies beside its files: the one on your shelf, a signed first edition, the copy that was your grandfather’s. Each copy has its own edition, ISBN, year, publisher and note, stands where you keep it, and can be lent. Copies, spots and loans are on all your own computers after a sync, and in no space you share or publish.

## Copies

A book’s details list its copies. `Shift+K` adds a copy of the selected book, and the cover’s Paper mark says how many there are: *Paper × 2*. A copy is called by its edition, else its note, else its spot. A book whose last copy goes stays in the library, as its file when it has one, else on the wishlist.

```
omabook copies 12
omabook copies add 12 --edition 6th --note signed
omabook copies set 3 --note "grandfather’s"
```

## Add by ISBN

Type an ISBN and Omabook looks it up with the metadata plugins that are on. It becomes a new book with one paper copy, or another copy of the book you already have, as a file or on paper. The copy keeps the ISBN, year and publisher. A wrong check digit is refused.

```
omabook isbn 978-0-14-118776-1 --dry-run
omabook isbn 9780141187761
```

## Scan a photo

Drop photos of books on the window, or press `Shift+V`. Every barcode on the back covers is read and looked up. A price sticker, or any barcode that is not a book’s, is passed over.

Or hold books up to the computer’s camera, `Shift+M`, one at a time with the barcode toward it. Each book is listed as it is read, once however long you hold it up; another book is another copy. Close it when you are done and the books are scanned as one scan, like a photo of their back covers, keeping only the frames a book was read in. The command line has no camera: what such a scan made is listed and settled with `omabook scan` and the scan tools, like any other scan.

A photo of a shelf can be read for the titles on the spines instead (`Shift+J`, or `--spines`). That takes an AI that can see pictures, your own server unless you allowed a hosted one for it. A title read whole becomes a copy of your book of that title and author, or a new book as printed. A catalog adds a description and cover only where exactly one work agrees, never an ISBN, year or publisher.

A whole cabinet goes in from a video: pan slowly along it, then drop the video on the window, pick it with `Shift+J`, or give it to `omabook scan start` with `--spines`. Its spines are read in a few sharp frames, far enough apart that the shelf moved, and a book seen in more than one of them is counted once. Only those frames are kept with the scan. A video is read in 40 frames at most: split a longer pan, or pan faster. Videos are read with ffmpeg.

Photos, and the frames of a video, are made smaller and written anew before they are kept, so where and when they were taken, and with which camera, is gone.

```
omabook scan start back-covers.jpg
omabook scan start shelf.jpg --spines --spot "Study > Shelf 2"
omabook scan start cabinet.mp4 --spines --spot "Study > Left cabinet"
```

### From your phone

A [hub](sync.html) serves a page your phone’s browser opens, no app needed. Take photos there, a shelf at a time if you like, each in the spot you choose; they wait on the hub together until you press *Read the photos*, for barcodes or for spines, and then are one scan. It reaches your computers with their next sync, and what it could not settle waits in the review list as ever. The hub makes each photo smaller and writes it anew before it keeps it, as above, and reads spines with its own AI for seeing pictures.

The page is served where the hub serves your phones and e-readers, so choose that first, in the Hubs panel. Its address holds a key one of your computers has the hub make. Whoever has the address can send the hub photos until you revoke it.

```
omabook hub phone nas --new-key
omabook hub phone nas --revoke
```

## The review list

What a scan could not settle by itself waits in the review list, `Z`, each beside its piece of the photo: an ISBN no catalog knows, a spine read only in part, a title several books share. Type its ISBN or title and press *Add*, or *Dismiss* it. *Add the Title as Typed* asks no catalog, for a book none knows. What you leave waits for another day.

A paper copy a scan made has *Show Me Where* in its details: the photo, dimmed but for where the book was seen.

## Spots

A spot is where a copy stands: a room, a cabinet, a shelf, a box in the attic, as deep as you like. Give a scan’s photos the spot they show and its copies stand there. Scanning the same spot again adds no second copy. A book whose copy stood elsewhere asks: *It Moved Here* or *A Second Copy*?

`spot:Study` in the search finds every book with a copy in the study, or in any spot inside it.

```
omabook spots add "Study > Left cabinet > Shelf 2"
omabook copies set 3 --spot "Shelf 2"
omabook spots move "Left cabinet" --in Attic
```

## Lending

`Shift+L` lends a copy: who borrows it, the day, where it was handed over and when it is due back. `Shift+G` takes it back. While a book is out its spine and pill say *Lent out*, or *Overdue* in the warning colour, never who has it. `is:lent` and the shelf’s filter find what is out.

Each copy keeps a library card, as an old lending library did: who had it, a stamp for the day it went and one for the day it came back. `Shift+Z` lists every loan, by book or by borrower. A copy that is not coming back is written off with `Shift+X`: its card is stamped NOT RETURNED and the book stays, on the wishlist if it was your only copy.

```
omabook loans lend 3 "Sam" --due 2027-01-15
omabook loans --as-of 2027-02-01
omabook loans return 7
```

Removing a book or a copy that is lent out is refused, and says who has it.
