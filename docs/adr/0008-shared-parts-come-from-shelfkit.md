# 8. Parts shared with another app come from shelfkit; the library, sync and plugins stay here

- Status: accepted (#391), to be built in parts (#383, #389)
- Date: 2026-12-02
- Decided in: [shelfkit's ADR 1](https://github.com/jellespijker/shelfkit/blob/main/docs/adr/0001-a-kit-of-leaves-pinned-as-a-submodule.md)

## Context

A second app by the same author keeps a collection of another kind and has grown like Omabook: the same
stack, a catalogue lookup, a model provider, an MCP server, sync, a knowledge graph. A survey of both
found them alike in shape far more than in code. The one large part with nothing of books in it is the
graph's layout and canvas, which the second app was about to write again.

## Decision

- Omabook takes domain-free parts from **shelfkit**, a git submodule pinned to a commit and compiled into
  the one binary. The graph view goes first (#383 frees it from `graphmodel`, #389 takes it from the
  kit); a model provider may follow, and Omabook moves onto it only if that is worth the move.
- **These are never shared**: `Library` and its schema, the change log, spaces and sync (ADR 0001), the
  graph's storage, tenants and building (ADR 0003), the plugin host (ADR 0002), the MCP tools, and how a
  catalogue's candidates are scored. The change log stays written per kind of record; it is not made
  general for another app's sake.
- **Layers**: `shelfkit_core` sits below `foundation`; `shelfkit_quick` is the window's, like every other use
  of Qt Quick.
- **Words**: kit code says `Node`, `Edge` and `kind`. Here they remain a thing and a relation.
- **The desktop theme** stays the Omarchy app template's file; a fix to it goes there.
- **Packaging**: a recipe fetches the kit as a second source at the pinned commit, and the release check
  holds it equal to the submodule (#389).

## Consequences

- A clone or a ticket's worktree needs `git submodule update --init` once #389 lands.
- The way back is to copy the pinned files into `src/` and remove the submodule.
- The model provider did not follow: Omabook keeps its own ([ADR 0027](0027-omabook-keeps-its-own-ai-provider.md), #412).
