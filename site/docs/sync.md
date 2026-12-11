<!-- Sync and sharing: https://jellespijker.github.io/omabook/docs/sync.html -->

# Sync and sharing

## Your own computers

Each computer keeps its own whole library. A sync brings two in step over ssh, so anything ssh reaches works, and with Tailscale that is every computer you own. Name the computer once in Settings and press `Y`, or run:

```
omabook sync laptop
omabook sync laptop --dry-run
```

Each side gets the books it lacks with their details, covers and formats. Shelves, stars and finished days travel with every book, and the knowledge graph is merged rather than copied. The first sync between two computers pairs them into one person, so both sign what they write as you.

## Why not a shared folder?

A library is a live database. Two computers writing it through a network filesystem can corrupt it. With a sync, each database is only written by its own computer, a dropped connection leaves both whole, and every computer reads offline.

## Spaces

A space is a body of data with an owner and a say over who may write it. Yours is the personal space. A collection you publish is a space with one writer. A household library or a book club is a shared space with several. Each is signed, and a member removed is refused from then on. (A tenant is something else: the part of the graph a top-level collection keeps to itself.)

```
omabook identity --export
omabook spaces create "Book club" --collection Club
omabook spaces invite "Book club" <person-id> --role reader --out club.omabook-invite
omabook spaces join club.omabook-invite
```

## Publish a collection

`Shift+P` publishes the collection shown; others subscribe with `Shift+O`. They get a space of their own, never merged into their library. What is never shared stays yours: your own notes and what you chose not to project.

## The hub

The hub is an Omabook without a window that stays on: a home server, a NAS, a Raspberry Pi. It keeps your libraries for your computers, builds new books’ knowledge graphs in the background, serves your phones and e-readers, takes [photos from your phone](paper-books.html) for a scan, and takes encrypted snapshots every night. It is a peer, not a boss: without it, computers sync directly as before.

Link a computer to it over your own ssh. The computer gets a key of its own that opens nothing on the hub but Omabook: no shell, no terminal, no forwarded port. Only the owner’s computers are taken. `Shift+Y` opens the Hubs panel.

```
omabook hub add nas
omabook sync nas --dry-run
omabook hub sync nas --auto on
```

Switched on, a computer syncs with its hub by itself: a little after a change, every quarter of an hour, and as soon as the hub is back in reach, but not on battery or a metered connection. A computer can sync with several hubs, and they don’t fight; a book’s graph is built once among them. The plugins’ files, Notebooks’ recordings among them, go through the hub too, to your own computers only.

### Run one

The package brings the hub’s systemd units. For a NAS or a Raspberry Pi there is a container image for x86_64 and aarch64, `ghcr.io/jellespijker/omabook-hub`, with a Compose file to start from.

### Set it up from home

Everything the hub does is set from a linked computer, in the Hubs panel or with `omabook hub`: its AI, its libraries, its background work and its backups. A Test runs on the hub itself. Before more books go to someone else’s computer, it says how many and asks. Work that keeps failing for the same reason, such as an AI server it can’t reach, stops after three books and says why, once; *Try Again* takes it up.

```
omabook hub ai set nas --provider ollama --address http://gpu-box:11434/v1
omabook hub work nas
omabook hub backups nas
```

### Observers

A home automation system can watch the hub without being trusted with your library. An observer’s key reads one report over ssh and runs nothing else: how the hub, its work and its backups stand, and your reading in one library (progress, time today, streak, the year’s goal). Titles go only when you say so, and private books are in no figure.

```
omabook hub observer add "ssh-ed25519 AAAA..." --library Books nas
omabook hub observer list nas
```

## Snapshots

Snapshots, made with restic, are encrypted and keep only what changed: the database, the books, the settings and the plugins’ data. A hub takes one every night, and every computer takes one just before anything that changes much, such as an upgrade or an agent touching more than ten books. Each is copied to a second disk and to a place away from home (a folder, sftp, S3, B2, rclone, or another of your hubs, which keeps them and can’t read them).

`Shift+B` opens the Snapshots panel. Each snapshot shows what changed since, book by book and detail by detail. Put back the whole library into a new folder, or one book’s details, its notes, or a notebook, after being shown what changes. A backup that is old, failed or missing warns in red, with what to do.

```
omabook snapshot setup
omabook snapshot diff 4f2a
omabook snapshot restore 4f2a --book "Dune" --annotations
omabook snapshot destination add offsite sftp:backup@far-away:/omabook
```

## A sync that loses nothing

A sync is planned on both sides before anything is written, and refused, with nothing changed, when it would lose a book the other still has or empty a field that had a value. `--dry-run` shows what it would do. Two computers that record the same thing at the same moment end the same everywhere.
