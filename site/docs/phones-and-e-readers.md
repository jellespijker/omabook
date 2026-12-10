<!-- Phones and e-readers: https://jellespijker.github.io/omabook/docs/phones-and-e-readers.html -->

# Phones and e-readers

Both are off until you choose them. `Shift+D` opens the Phones and e-readers panel: whether the library is served and by whom, where (this computer, your home network or your tailnet), and a QR code a phone scans to connect.

The window need not be open. A switch in the panel sets up a service of your own, `omabook-serve.service`, that serves from login on. A [hub](sync.html) serves its library itself, always on, so the books are there with no computer awake.

## OPDS

Omabook serves the library, or one collection, as an OPDS catalog. KOReader, Moon+ Reader, Librera and Thorium browse and download from it. It is read-only, needs its password, and never offers a book a plugin keeps private.

## KOReader

Omabook also serves KOReader’s progress sync, so KOReader keeps its reading place in step with the library’s, matched by the hash KOReader names a file by. Or sync reading places with a KOReader sync server elsewhere: `omabook koreader login`, `omabook koreader sync`.

## Bring back what you read

Highlights, notes and bookmarks made on an e-reader come back into the library, on their passages, with how far you read and whether you finished. KOReader’s, a Kobo’s own reader and a Kindle’s `My Clippings.txt` are all read. Mount the e-reader and press *Bring Back* in the panel, or:

```
omabook device take /run/media/$USER/KOBOeReader --dry-run
omabook device take /run/media/$USER/Kindle
```

Nothing is taken twice, and a note you removed in the library since isn’t brought back. The books that aren’t in the library are named.

## Send a book

Send a book to an e-reader mounted over USB (Kobo, Kindle, PocketBook), converted with Calibre when needed, or mail it to a Kindle: `omabook send`. `omabook opds` browses other OPDS catalogs. `omabook serve --reach tailnet` serves from the command line.
