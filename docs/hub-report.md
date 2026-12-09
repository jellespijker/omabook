# A hub's observers and their report

An observer is something the owner lets read a hub's report and nothing else, such as a home automation system
([ADR 0019](adr/0019-an-observer-reads-one-report.md)). It is not one of the owner's computers: it can't sync,
manage the hub, or read files, settings, highlights or notes. This page is for whoever writes one.

## Adding one

Update Omabook on every computer that syncs with the hub first: see [What is left out](#what-is-left-out).

1. The observer makes an ed25519 ssh key of its own and shows its public half. The private half never leaves it.
2. On a computer linked to the hub, the owner adds it:

       omabook hub observer add "ssh-ed25519 AAAA..." --library Books [--titles] [<hub>]

   `--library` is the one library whose reading it is told (needed when the hub keeps more than one). Without
   `--titles` no title and no cover goes to it. Adding the same key again changes both choices.
3. The command shows the hub's ssh host key fingerprints. The observer pins one and refuses any other.

`omabook hub observer list` shows the observers and the computer that added each, `omabook hub observer remove
<fingerprint>` removes one. Run on the hub itself, by its user, the same two commands take no host (in the container:
`docker compose exec hub omabook hub observer list`); no key of a computer, an observer or the container's
`OMABOOK_HUB_KEYS` can run them there. An observer stays when the computer that added it is forgotten: `omabook hub
forget` names the observers that computer added. A hub takes at most 16. A key has one role: one that is a linked computer's, or one of the owner's own keys on the hub
(`OMABOOK_HUB_KEYS`, `/keys`, `authorized_keys`), is refused, also one put in `/keys` since the container started, and
an observer's key can't link a computer.

The hub keeps its observers in `observers.json` in its state. While that file is there and can't be read, no observer
is answered, and none is listed, added or removed. Restore it; or delete it together with the lines of
`~/.ssh/authorized_keys` that run `hub observe`, and add the observers again.

A hub whose ssh lets clients in without keys (Tailscale SSH) takes no observer. The observer must reach the hub's own
sshd: the same address and port the linked computers use (port 2222 for the container).

## Asking

Connect over ssh as the hub's user with the observer's key, and ask for no command (or `omabook hub observe`).
Write one line to its input and close it:

- nothing (an empty line), or
- the `reading.current.cover.id` of the cover the observer already has: 64 lower-case hex digits.

The line ends with a newline or with the end of the input, and must arrive within 5 seconds. Anything else is refused.
The answer is one line of JSON, and the command ends.

    printf '%s\n' "$cover_id" | ssh -i key -p 2222 omabook@hub

Ask no more often than once a minute. The hub answers one observer at most 10 times a minute and 2 at once. A report
is made at most every 30 seconds, so figures can be that old. The command is stopped after 60 seconds.

Open a connection for each ask, and close it with the answer. In the container, sshd runs one command at a time on a
connection and closes one with no command after 30 seconds. Its login holds one of an observer's 2 places for as long
as the connection that took it lasts, not only the command, and closes that connection after 90 seconds; a third ask
meanwhile is answered `busy`, and its connection closed after 5 seconds. So a client that stops reading its answer
holds a place until then. sshd limits how many connections are not yet logged in, not how many a key has open: one
that logs in and asks for nothing lasts those 30 seconds. `compose.yaml` limits the container's processes
(`pids_limit`), which keeps the computer safe, though not the hub reachable.

A hub on your own sshd has none of the login's limits: nothing bounds an observer's connections before `omabook` has
started, nor one whose client stops reading once its command has ended, so give an observer's key only to something
you trust with that. In a `Match User <the hub's user>` block of `sshd_config`, these close the ones with no command
(they hold for all of that user's keys, so your own ssh as that user too):

    MaxSessions 1
    UnusedConnectionTimeout 30s

Of one observer's refusals, the hub's log takes one line an hour, which counts those left out since the one before.
The `busy` of the container's login is not in it.

Removing an observer refuses its next ask, also over an ssh connection that is still open. It doesn't close that
connection, and a report already being sent is sent to its end. To close what is open, restart the hub's container
(`docker compose restart hub`); on your own sshd, `sudo pkill -u <the hub's user> sshd` ends that user's connections.
Your computers connect again at their next sync.

## The report, version 1

`report` is the version. It rises when a field changes its meaning or is removed. Fields and new values of `kind`,
`code` and `state` may be added without it rising, so ignore what you don't know.

```json
{
  "report": 1,
  "generated": "2026-11-30T19:00:00Z",
  "hub": {"version": "0.10.0", "daemon": "running"},
  "work": {"state": "running", "kind": "graph", "done": 2, "total": 7, "waiting": 3, "title": "Dune"},
  "failures": [{"kind": "graph", "code": "AiTimedOut", "at": "2026-11-29T08:12:00Z", "title": "Emma"}],
  "backups": {
    "set_up": true,
    "last_snapshot": "2026-11-30T02:00:00Z",
    "warnings": [{"kind": "disk-absent", "medium": "disk"}],
    "unfinished_forgets": [{"medium": "disk", "snapshots": 2}]
  },
  "reading": {
    "available": true,
    "date": "2026-11-30",
    "current": {
      "percent": 42.5,
      "last_read": "2026-11-30T18:41:00Z",
      "title": "Dune",
      "cover": {"id": "9f2c...", "type": "image/jpeg", "data": "/9j/4AAQ..."}
    },
    "books_being_read": 2,
    "today_seconds": 1500,
    "year_seconds": 86400,
    "streak_days": 3,
    "longest_streak_days": 12,
    "finished_this_year": 14,
    "goal": {"kind": "books", "target": 24, "done": 14}
  }
}
```

Times ending in `Z` are UTC. `date` is the hub's day.

### `hub`

| Field | Meaning |
|---|---|
| `version` | Omabook's version on the hub |
| `daemon` | `running`; `down`; or `not-answering` (busy for over 20 seconds, as during a long write). Only with `running` are `work`, `failures`, `backups` and `reading` there |

### `work`: the background work, over all libraries

| Field | Meaning |
|---|---|
| `state` | `idle`, `running` or `unavailable` (the hub has no model it may use). A job under way is `running`, also when the hub has since found it has no model for the next |
| `waiting` | how many more books are due |
| `kind`, `done`, `total` | only while `running`: what is built (`graph`) and how many of its requests are done |
| `title` | only while `running`, and only with `--titles` |

### `failures`: work that failed in the last 7 days, the latest first, at most 10

| Field | Meaning |
|---|---|
| `kind` | what failed (`graph`) |
| `code` | the failure's code, such as `AiTimedOut` or `HubWorkUnfinished` (the names in `src/failure.h`); `Unknown` when none was kept |
| `at` | when |
| `title` | only with `--titles` |

### `backups`: the snapshots

| Field | Meaning |
|---|---|
| `set_up` | whether snapshots are set up on the hub |
| `last_snapshot` | the newest snapshot in the hub's own repository, as far as it last looked, or `null` |
| `warnings` | each warning standing, once per `kind` and `medium` |
| `warnings[].kind` | `password-missing`, `unreadable`, `disk-absent`, `snapshot-failed`, `snapshot-old`, `no-snapshot`, `check-failed`, `check-overdue`, `data-check-failed`, `data-check-overdue`, `disk-nearly-full`, `no-second-disk`, `no-copy-away` |
| `warnings[].medium` | `own`, `disk`, `away`, or `null` for a warning of no one repository |
| `unfinished_forgets` | each place that still keeps snapshots the owner forgot, as it wasn't reached then; finished at night once it is |
| `unfinished_forgets[].medium` | `disk` or `away`, or `null` for a destination no longer known |
| `unfinished_forgets[].snapshots` | how many are still to go there |

### `reading`: the library the observer was added with

`{"available": false}` when the hub no longer keeps it. It holds what the computers have synced to the hub.

| Field | Meaning |
|---|---|
| `date` | the day "today" is, in the hub's time zone |
| `current` | the book most recently read on any computer, or `null` |
| `current.percent` | how far it is read, 0 to 100 |
| `current.last_read` | when |
| `current.title` | only with `--titles` |
| `current.cover` | optional: only with `--titles`, when the book has a cover that is a JPEG, at most 12000 pixels each way, and can be made to fit 48 KiB. `data` (Base64 JPEG, within 240 by 360 pixels and 48 KiB) is left out when the observer's line named this `id` |
| `books_being_read` | books on the reading shelf, or partly read and on no shelf |
| `today_seconds`, `year_seconds` | time read today and this year |
| `streak_days` | days read in a row up to today or yesterday |
| `longest_streak_days` | the longest such run ever |
| `finished_this_year` | books finished this year |
| `goal` | this year's goal (`kind` is `books` or `hours`) and how far it is `done`, or `null` |

### Refusals

The command exits with status 1 and answers `{"report": 1, "error": {"code": "...", "retry_after": 30}}`.

| `code` | Meaning |
|---|---|
| `only-report` | something else was asked of ssh, or a terminal or agent came along |
| `not-an-observer` | the key is no observer's (any more) |
| `busy` | two of this observer's asks are being answered already |
| `bad-input` | the line wasn't as above, or didn't arrive in time |
| `too-often` | over 10 asks in a minute; `retry_after` is in seconds |
| `unavailable` | the daemon couldn't make the report, or the container's login couldn't take a place |

## What is left out

- **Private books**, of a kind a plugin keeps private (as notebooks are), even when let into a shared space: from the
  current book, the days, every count and total, the goal, the work and its failures. So totals can be lower than the
  person's own statistics. The hub knows a kind once a computer that has the plugin has synced its library with it
  (the sync says the kind first); a kind any of the hub's libraries knows counts in all of them. A report can lag such
  a change by 30 seconds. A sync that can't say a kind sends nothing, to a hub or another computer: Omabook names the
  plugin to fix or remove.
- **A computer with an older Omabook** (from before observers) may never say a kind: it does only when its window had
  the plugin open on that library, or a command that shares a space ran there, and one from before private books
  (#127) not at all. Its private books and their days then **count in the report**, titles and cover included with
  `--titles`, until an up-to-date computer that has the plugin syncs with the hub. The hub can't tell such a computer
  apart, so update all of them before adding an observer.
- Authors, library names, snapshot destinations, paths, models and the words of a failure.

## The hub's time zone

"Today", the year and streaks follow the hub's time zone. A container runs in UTC unless told: set `TZ` to the
person's, as `packaging/container/compose.yaml` does. Each day of reading is the day it was on the computer that read.
