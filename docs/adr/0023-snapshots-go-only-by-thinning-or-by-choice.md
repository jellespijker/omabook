# 23. Snapshots go only by thinning or by the person's choice

- Status: accepted
- Date: 2026-12-09
- Builds on: ADR 0013 (one writer), ADR 0014 (snapshots with restic)

## Context

ADR 0014 thins snapshots by one fixed rule. Nothing lets the person forget a snapshot they chose, and some
snapshots are thinned by nobody: a removed library's on this computer and on a hub, what stays at a forgotten
destination, and the store a keeping hub holds for a computer that is gone. They grow without end, and a person
who wants something gone has no way to make it go.

## Decision

- **Two ways only.** A snapshot goes by **thinning** (ADR 0014's rule, the same everywhere, nobody choosing) or
  by **forgetting**: the person chose it, saw what would go (a dry run) and said so. Nothing else removes one:
  removing a library, unlinking a computer and forgetting a destination leave their snapshots.
- **Thinning reaches every library a repository holds**, here and on a hub as at a destination, so a removed
  library's snapshots shrink to the yearly ones and stay.
- **Forgetting is everywhere.** A forgotten snapshot goes here and at every destination that has it. One not
  reached is remembered, said in the status, the Snapshots dialog and the hub report, and forgotten there at
  night.
- **A library in use keeps its newest snapshot.** All of a library's snapshots can be forgotten only once no
  computer of the person's uses it.
- **One writer.** The hub's own snapshots are forgotten by its daemon, asked over the hub session; a forget waits
  for a snapshot being taken.
- **Forgetting a destination asks** whether to forget what is kept there first, leaving it when not, and says
  that without its recovery key what stays can't be opened.
- **A keeping hub's store** of another computer is removed whole, by the owner from their own computers, one at a
  time: the keeping hub can't read it, and a lost laptop's store is what its restore needs.

## Consequences

- `omabook snapshot forget` and `omabook hub stores`, each a dry run unless `--yes`.
- A forget not yet done everywhere is state of its own, kept until the nightly run finishes it.
- A lost recovery key still loses what a destination keeps: forgetting the destination doesn't change that.

## Alternatives considered

- **A retention setting per library or destination**: the rule would differ between places, and ADR 0014 keeps
  it the same everywhere so a copy away from home holds the same past.
- **Forgetting a removed library's or an unlinked computer's snapshots with it**: the snapshots are the way back
  from that very removal.
- **Taking one book out of every snapshot** (`restic rewrite`): a different job, left to an issue of its own.
