# 19. An observer reads one report over ssh

- Status: accepted (#333)
- Date: 2026-11-29
- Builds on: [ADR 0012](0012-a-hub-is-managed-over-ssh.md) (the forced command), [ADR 0013](0013-one-writer-on-the-hub.md) (the daemon)

## Context

A person wants a home automation system, Home Assistant first, to show their hub's health and their reading
(#335). It runs elsewhere, so it can't open the hub's libraries (ADR 0013), and a linked computer's key can do
far more than it needs: sync, unlink computers, change settings. ADR 0012 left no HTTP API to read this from.

## Decision

- **An observer is a role of its own**, not a linked computer: it can ask a hub for its report and nothing else.
  It doesn't sync, manage, or read files, settings, highlights or notes. Anything that lets it change something
  needs a separate grant and a new decision.
- **Only the owner adds observers**, from a linked computer, through the hub session, and lists and removes them
  there. The hub's own user may also list and remove them on the hub itself, the way out should observers lock the
  owner out; adding stays from a linked computer. The observer makes its own key and the private half never leaves
  it; adding it answers the hub's host key fingerprint, which the observer pins.
- **Its key runs one forced command**, `omabook hub observe --key <fingerprint>`, on the port computers already
  use. A container's login lets that command through beside the session's, matched whole, as strictly as the
  owner's gate matches its own.
- **A key has one role.** A key already a computer's or the owner's is refused as an observer's, and the reverse:
  `authorized_keys` gives a key one forced command, and the wrong line would give an observer more. Only a key's
  type and its Base64 are taken, written with `restrict`.
- **What an observer sends is not trusted.** The one thing it says, which cover it already has, is a short line on
  its input, bounded and validated; anything else is refused.
- **The daemon answers** (ADR 0013): `hub observe` opens no library. The report is cached, and how many are asked
  at once and how often is limited; with the daemon down, the answer is a report that says so.
- **Observers aren't computers**: they don't name an owner, aren't listed or forgotten with `hub computers`, and
  don't sync. Removing one refuses its next connection; a report already being sent finishes.
- **The hub decides what leaves it.** The report is versioned and built from a list of allowed fields, with
  failures as codes (ADR 0005), never free text or paths. A private book, one of a kind a plugin keeps private
  even if let into a shared space, is left out of everything: the current book, today, streaks and totals. Titles and the current book's cover go only to an observer added with them.
- **Health covers every library; reading covers one**, chosen when the observer is added.
- **An observer asks; the hub never pushes.**

## As built in #335

- The key's line is `restrict,command="'<omabook>' hub observe --key '<fingerprint>'" ssh-ed25519 <Base64>`, with no
  comment; what the observer was added with is in the state folder's `observers.json`. At most 16.
- A role is refused by what the hub can see: its computers, its observers, and every line of `authorized_keys`,
  `authorized_keys2`, the container's `~/ssh/admit_keys` and the key files in its `/keys` (linked at `~/ssh/given`),
  which may have changed since it started. The container's start leaves out a given key that is an observer's.
  Writing a key takes the lock the computers' keys are written under, and is refused without it.
- A list of observers that is there and can't be read is not an empty one: nothing is added to it or removed.
- Limits: the input within 5 seconds, 2 asks of an observer at once, 10 a minute (counted by the daemon), a report
  made at most every 30 seconds, 20 seconds for the daemon, and the command stopped after 60.
- sshd has no limit on a key's logged-in connections, and one goes on after its command while its client reads
  nothing. So the container's login takes one of an observer's two places, a lock, before it starts `omabook`, holds
  it until the connection ends, and closes the connection after 90 seconds (5 for one it turned away). Its sshd has
  `MaxSessions 1` and `UnusedConnectionTimeout 30s`, which also closes a session given no command, and
  `compose.yaml` limits the container's processes. A hub on the person's own sshd has none of the login's limits.
  Removing an observer closes no connection by itself.
- `hub observe` is run alone, before the program's start: no settings, no log of its own, no crash reports, nothing on
  standard error. Of one observer's refusals the hub's log takes one line an hour.
- Each observer keeps which computer added it; forgetting that computer names them. The hub lists and removes its
  observers itself too (`omabook hub observer list|remove`, by its user), which no key's forced command runs.
- A sync, with a hub or between two computers, first says in the library what the computer's plugins keep private
  (the computer asked for its log too), so the hub knows the kinds. When that can't be done, a manifest unreadable
  or wrong, a name no kind can be kept by, a library that doesn't take it, nothing is synced. Holding the figures
  back instead would still send the books, and need the hub to be told to say nothing, which a hub can't check and
  an older one ignores. An Omabook from before this may say no kind: the person updates every computer.
- A private book's work is told of as little as the book: while the hub builds its graph, the report says idle.
- Authors and library names aren't in the report. Its shape is in [docs/hub-report.md](../hub-report.md).

## Consequences

- No new port, certificate or second server to secure, and Home Assistant needs only to reach the hub's ssh.
- The observer's side needs an ssh client and a step on a linked computer to be set up.
- What a computer hasn't synced yet isn't in the report. Instant reading events come from the computer itself,
  by a plugin.
- The report's days are the hub's: its time zone has to be the person's.
- Totals can be lower than the person's own statistics, which count private books.
- A hub older than this has no observers; adding one says so.
- A plugin whose manifest is broken stops every sync until it is fixed or removed.

## Alternatives considered

- **A read-only HTTP endpoint**: needs TLS, a token, another open port and a change to ADR 0012.
- **MQTT, published by the hub**: only outbound and little code in Home Assistant, but it needs a broker, which
  then keeps copies of the person's reading, and an MQTT client in Omabook.
- **A linked computer's key**: works today for `hub status`, but hands Home Assistant everything a computer may do.
