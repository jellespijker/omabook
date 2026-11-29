# Privacy: crash and error reports

Omabook can report its crashes and serious errors, so that faults seen on other people's computers can be
found and fixed (#13, [ADR 0017](adr/0017-crash-reports-by-a-reporter-of-our-own.md)). This page says exactly
what that is. The rest of Omabook sends only what you set up or ask for.

## Which builds send reports

A report needs an address to go to (a Sentry DSN), which a build is given when it is made. **A build without
one sends nothing**: no handler is installed, no folder is made, no notice is shown, and the settings say that
this build sends none. A build you make yourself, the recipe in omarchy-pkgs and the hub's container image are
such builds. `omabook reports` says which yours is. Only an address in Sentry's EU region
(`*.ingest.de.sentry.io`, over HTTPS) is accepted.

## When

- Where a build can send reports, they are on, but **nothing is sent before you have been told what they
  hold**: the window says it at the first start, with **Send Reports** and **Don't Send** as two equal
  buttons; in a terminal, `omabook reports on` says it. Until then, what would be sent waits on your computer.
- A report is made when the window, a command or the MCP server **crashes** (a signal such as SIGSEGV, an
  exception nothing caught, Qt's fatal error), logs a **critical error**, or a view of Omabook's own fails
  with a script error. A crash is written to a file by the crashing program and sent by the next start.
- At most five logged errors a session and twenty reports a day, and the same fault once a day.
- Never: the hub (`omabook hub run` and its sessions), test runs, and CI.

## What a report holds

An allow-list: the program builds a report from these fields, and there is no field for anything else.

| Field | What it is |
|---|---|
| Release and environment | `omabook@<version>`, `release` or `dev` |
| System | the distribution's name and version, the kernel's version numbers, the processor's architecture, Qt's version |
| Program and part | window, command or MCP server; the log category (library, sync, ai, ...) |
| Crash | the signal, the type of an uncaught C++ exception (never its message), the stack's addresses, and the build ids and file names of Omabook and system libraries they fall in |
| Error | the source file, line and function of Omabook's own code that logged it |
| Messages | the error's message, and up to thirty lines the log said before it, each scrubbed as below |
| Plugin | the name of a plugin from the shipped registry; any other is `other`. A plugin's own messages are never sent |
| Install id | a random id made on your computer, naming nobody; `omabook reports --reset-id` makes a new one |

Sentry is told to keep no IP address of the sender. The request itself, like any, reaches Sentry from your
network address.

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

- the switch in the settings, or **Don't Send** on the first start's note;
- `omabook reports off`;
- `"reports": false` in `~/.config/omabook/config.json`;
- `OMABOOK_NO_REPORTS=1` or `DO_NOT_TRACK=1` in the environment;
- a `config.json` that can't be read counts as off until it is fixed.

Turning them off throws away what was waiting to be sent. A build without any reporting code:
`cmake -DOMABOOK_REPORTS=OFF`.

## Seeing for yourself

`omabook reports --show-last` (or **Show the Last Report** in the settings) prints exactly the bytes of the last
report sent. What is waiting is in `~/.local/state/omabook/reports/outbox/`, as JSON.
