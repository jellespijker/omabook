<!-- Getting started: https://jellespijker.github.io/omabook/docs/getting-started.html -->

# Getting started

Omabook is an ebook library and reader for Omarchy. It runs on Arch and Omarchy (x86_64) and needs Qt 6.

## Install

Each release has a ready-built, signed package for Arch and Omarchy (signed from 0.9.0). Trust the signing key once, after comparing the fingerprint pacman shows with `BDF4 BA38 4629 45B4 A8D8 857C 8709 0DF8 1504 E05B`:

```
curl -LO https://github.com/jellespijker/omabook/releases/download/repo/omabook-repo.asc
sudo pacman-key --add omabook-repo.asc
sudo pacman-key --finger BDF4BA38462945B4A8D8857C87090DF81504E05B
sudo pacman-key --lsign-key BDF4BA38462945B4A8D8857C87090DF81504E05B
```

Add Omabook’s repository to `/etc/pacman.conf`, and updates come with the rest of your system:

```
[omabook]
SigLevel = Required TrustedOnly
Server = https://github.com/jellespijker/omabook/releases/download/repo
```

```
sudo pacman -Syu omabook
```

Open it from the launcher, or run `omabook open`.

## Add books

Press `A` to add books, `Shift+A` to add a folder, or drop files on the window. Books are copied into `~/Books` under `Author/Title (id)/` with their cover beside them and one SQLite file for the rest. The file you added is never touched.

If you have Calibre, Omabook finds its libraries and offers to import them. See [Calibre](calibre.html).

## Read

Press `Space` on a book. EPUB, FictionBook, Markdown, HTML and plain text flow in your own font and the desktop’s colors. PDF and comics are shown page by page. Kindle, Word, OpenDocument, RTF, DjVu and the other formats Calibre knows are converted to EPUB the first time you open them, which needs Calibre’s `ebook-convert`.

[Picture: The shelf as covers with a book's details beside it.]

The shelf.

## Learn the keys

Press `?` for every key as it is bound now, and for short pages on how things work. The tour is a walk through the real window and is always under `?`. In a terminal: `omabook help`.
