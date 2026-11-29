# 19. An observer reads one report over ssh

- Status: proposed (#333)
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
- **Only the owner adds, lists and removes observers**, from a linked computer, through the hub session. The
  observer makes its own key and the private half never leaves it; adding it answers the hub's host key
  fingerprint, which the observer pins.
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

## Consequences

- No new port, certificate or second server to secure, and Home Assistant needs only to reach the hub's ssh.
- The observer's side needs an ssh client and a step on a linked computer to be set up.
- What a computer hasn't synced yet isn't in the report. Instant reading events come from the computer itself,
  by a plugin.
- The report's days are the hub's: its time zone has to be the person's.
- Totals can be lower than the person's own statistics, which count private books.
- A hub older than this has no observers; adding one says so.

## Alternatives considered

- **A read-only HTTP endpoint**: needs TLS, a token, another open port and a change to ADR 0012.
- **MQTT, published by the hub**: only outbound and little code in Home Assistant, but it needs a broker, which
  then keeps copies of the person's reading, and an MQTT client in Omabook.
- **A linked computer's key**: works today for `hub status`, but hands Home Assistant everything a computer may do.
