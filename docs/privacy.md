# Privacy: reports of crashes, errors and starts

Omabook can report its crashes and serious errors, so that faults seen on other people's computers can be
found and fixed (#13), and each start of the program, so that the maintainer sees how many people use it and
how soon a release reaches them (#326, [ADR 0017](adr/0017-crash-reports-by-a-reporter-of-our-own.md)). This
page says exactly what that is. The rest of Omabook sends only what you set up or ask for, and one lookup
that is on until you switch it off: [the dates of real events](#dates-of-real-events-from-wikidata).

**Where a build can send reports, they are on unless you turn them off.** A start is reported too, not only a
fault.

## Dates of real events, from Wikidata

When a model reading a book names an event of real history, Omabook looks that name up in
[Wikidata](https://www.wikidata.org/), as far as you have read, to date the event (#321,
[ADR 0020](adr/0020-real-events-are-dated-from-wikidata.md)). **It is on unless you switch it off.**

- **Sent:** the event's name, the languages it is searched in (the book's and English), then the ids Wikidata
  answered with. The request says it comes from `Omabook/<version> (https://github.com/jellespijker/omabook)`,
  as Wikimedia's policy asks. Like any request, it reaches Wikidata from your network address.
- **Never sent:** book text, titles, a place in a book, an account or a cookie. A hub looks nothing up.
- **Switching it off:** untick the chronology's Wikidata lookup in the settings, run
  `omabook chronology lookup off`, or set `"history_lookup": false` in `~/.config/omabook/config.json`. Then
  nothing is asked.

## Photos from a phone, through the hub

A hub serves a page for a phone's photos of books (#390), and only to a phone with the key that one of your own
computers had the hub make (`omabook hub phone --new-key`), where the hub serves your phones and e-readers.

- **Sent:** the photos, from the phone to your hub and nowhere else, as the hub's catalog for e-readers is reached:
  over your home network or your tailnet (which encrypts it), not encrypted by Omabook itself. Before the hub keeps
  or reads a photo, it makes it smaller and writes it anew from its pixels, so where, when and with which camera it
  was taken is gone. Read, the photos are a scan like any other: the ISBNs read are looked up with the catalogs
  that are on, from the hub, and spines are read by the hub's own AI for seeing pictures (its own server unless a
  hosted one is allowed for it). The scan and its photos then go to your own computers when they sync.
- **Never sent:** the photo as the phone took it; it is never written to the hub's disk. The key is in no log.
- **Switching it off:** `omabook hub phone --revoke`. No phone gets in until a key is made again.

## Which builds send reports

A report needs an address to go to (a Sentry DSN), which a build is given when it is made. **A build without
one sends nothing**: no handler is installed, no folder is made, no notice is shown, and the settings say that
this build sends none. A build you make yourself and the hub's container image are such builds. So is the recipe
in omarchy-pkgs today. The recipe proposed to it, `packaging/omarchy-pkgs/PKGBUILD` in Omabook's source, and its
pull request (omacom/omarchy-pkgs#2779) build with Omabook's address under the environment `omarchy-pkgs`, and a
package from it then reports like a release's does, only if omarchy-pkgs takes it. `omabook reports` says which yours is. Only an address in Sentry's EU region
(`*.ingest.de.sentry.io`, over HTTPS) is accepted.

## Told first

You are told before anything leaves your computer:

- the window shows a note at the first start, saying that reports are on and what is sent, with **Keep On** and
  **Turn Off** as two equal buttons;
- a command run in a terminal prints a short note once, on standard error, when it ends;
- `omabook reports on` says it too.

**The run that first tells you sends nothing and counts nothing**, whatever you answer, so you can turn
reports off before anything leaves. A note you leave unanswered counts as told once its window closes, and
reports are on from the next run. Until someone was told, as where only scripts or an agent ever run
Omabook, nothing is sent. If you were asked about crash reports by an earlier version and said **Don't
Send**, reports stay off; if you said yes, you are told once more, because starts are new.

## When a crash or error is reported

- A report is made when the window, a command or the MCP server **crashes** (a signal such as SIGSEGV, an
  exception nothing caught, Qt's fatal error), logs a **critical error**, or a view of Omabook's own fails
  with a script error. A crash is written to a file by the crashing program and sent by the next start.
- At most five logged errors a session and twenty reports a day, and the same fault once a day.
- Never: the hub (`omabook hub run` and its sessions), test runs, and CI.
- A report that can't be sent waits on your computer; at most twenty wait, the oldest going first.

## When a start is reported

Sentry calls this a session (release health). Each run of the window and of the MCP server is one; of the
commands, at most one a day (UTC) for each install and release, so that scripts don't send thousands.

- It is sent when the window has been up for a moment, and again when the run ends; the MCP server and the
  commands send it as they end. A first logged error is said as it happens, where the program can send then.
- A run that crashed is said so by the next start. A run that was killed without a trace is only a start.
- What can't be sent waits on your computer: at most thirty runs, none longer than five days.

### What a session holds

| Field | What it is |
|---|---|
| Release and environment | `omabook@<version>`; `release`, `flatpak` or `omarchy-pkgs`, after the package it came in, or `dev` |
| Status | still running, ended well (`exited`) or `crashed`; with how many errors it logged, one or more being what Sentry calls errored |
| Start and duration | when the run started, and how long it ran |
| Install id | the same random id as in a report; Sentry counts users by it, and stores it hashed |
| Run id | a random id of this one run, which ties its start to its end |

And nothing else: no commands used, no library size, no content, no address field.

## What a report holds

An allow-list: the program builds a report from these fields, and there is no field for anything else.

| Field | What it is |
|---|---|
| Release and environment | `omabook@<version>`; `release`, `flatpak` or `omarchy-pkgs`, after the package it came in, or `dev` |
| System | the distribution's name and version, the kernel's version numbers, the processor's architecture, Qt's version |
| Program and part | window, command or MCP server; the log category (library, sync, ai, ...) |
| Crash | the signal, the type of an uncaught C++ exception (never its message), the stack's addresses, the build ids and file names of Omabook and system libraries they fall in, and the names of Omabook's own functions on it ([below](#function-names-in-a-crash)) |
| Error | the source file, line and function of Omabook's own code that logged it |
| Messages | the error's message, and up to thirty lines the log said before it, each scrubbed as below |
| Plugin | the name of a plugin from the shipped registry; any other is `other`. A plugin's own messages are never sent |
| Install id | a random id made on your computer, naming nobody; `omabook reports --reset-id` makes a new one |

### Function names in a crash

A stack of addresses is read with the debug symbols of the build that crashed, which only the packages
attached to Omabook's releases upload. So that a crash in any other build (omarchy-pkgs, the AUR, one you
make) can be read too, each place on the stack that falls in Omabook itself also carries the function's name,
beside the address and the program's build id. The names come from the table of symbols the program itself
exports: they are words of its source code, such as `Library::find`, without parameters or anything the
function was given. In a build of your own they are the names in the source you built. A name that doesn't
read as code is left out, functions the program doesn't export have none, and no name is looked up for a part
that isn't Omabook. They are looked up by the next start, and only where it is the very build that crashed
(the same build id).

## Your address, and the place Sentry would work out from it

The request, like any, reaches Sentry from your network address. Left to itself Sentry keeps that address and
works out from it a **country, region and city** to file a report under, which it does even where the report
says to keep no address. Omabook's project at Sentry prevents both:

- IP addresses are not stored (a project setting), and a report says `ip_address: null` and asks Sentry to
  infer none;
- an advanced data scrubbing rule of the project removes the location (`user.geo`) from every event, a
  required setting ([release.md](release.md#required-settings-of-the-sentry-project));
- a report also carries a place that names none (`"region": "withheld"`), so that Sentry has no reason to look
  one up.

A session carries no address and no place, and Sentry's session protocol says that it stores no address
with a session.

## Scrubbing

Every message passes one scrubber before it is kept ([`src/reportscrub.cpp`](../src/reportscrub.cpp)):

- Only words from a fixed list of technical English stay ([`src/reportwords.cpp`](../src/reportwords.cpp)).
  Any other word, so any title, name or question, becomes `…`.
- A path becomes `~`, `<library>` or `<path>`, with a file's extension alone: `<library>/*.epub`.
- Quoted values, web and e-mail addresses, network addresses, ids, keys, tokens, ISBNs and numbers of two
  digits or more become `<str>`, `<url>`, `<email>`, `<ip>`, `<id>`, `<token>`, `<isbn>` and `<num>`.
- Your user's and your computer's names become `<user>`.

The one limit of a word list: a title written without quotes from nothing but the list's own words (say, a
book called *the open file*) could stay in a message that held it. Omabook's log holds no book text to begin
with, and a test refuses a new log call that would put some there.

## Never sent

Book text, titles, authors, series, file names, notes, highlights, questions, AI prompts and answers, graph
contents, plugin data, user names, home paths, computer names, IP and e-mail addresses, tokens, keys and
reading-site accounts. No memory dump, no screenshot, no list of your books or plugins.

## Turning them off

Any one of these is enough, and then nothing of the reporting is started:

- the switch in the settings, or **Turn Off** on the first start's note;
- `omabook reports off`;
- `"reports": false` in `~/.config/omabook/config.json`;
- `OMABOOK_NO_REPORTS=1` or `DO_NOT_TRACK=1` in the environment;
- a `config.json` that can't be read counts as off until it is fixed.

Off means no report, no session and no id are sent. Turning them off throws away what was waiting to be sent. A build without any reporting code:
`cmake -DOMABOOK_REPORTS=OFF`.

## Seeing for yourself

`omabook reports --show-last` (or **Show the Last Report** in the settings) prints exactly the bytes of the last
crash or error report sent. What is waiting is in `~/.local/state/omabook/reports/`: reports in `outbox/`,
runs in `runs/`, as JSON.
