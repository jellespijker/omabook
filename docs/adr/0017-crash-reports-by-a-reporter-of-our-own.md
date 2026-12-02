# 17. Crash reports by a small reporter of our own, silent without an address

- Status: accepted (#14, for #13); amended by #326 and #325: opt-out, and a count of runs
- Date: 2026-11-29

## Context

Crashes and serious errors on other people's computers should reach the maintainer (Sentry, EU region),
with nothing personal in them: no book text, title, file name, note, question, answer, path, user or host
name. Omabook is built three ways that matter here: the release workflow's Arch package, omarchy-pkgs'
builder (the tag's tarball in a clean container, which should need nothing from the network), and the hub's
container image. A build without reporting at all must be possible.

Two ways to do it:

1. **sentry-native**, the official C SDK (in Arch's `extra`). It brings crash backends (crashpad,
   breakpad, in-process), stack walking, an offline queue and the envelope format.
2. **A reporter of our own**: a signal handler that writes the stack down, a handful of types for an
   event, and one HTTPS POST with Qt Network, which Omabook links already.

## Decision

A reporter of our own (`src/report*.{h,cpp}`, `src/crashhandler.{h,cpp}`, `src/crashfile.{h,cpp}`).

- **What leaves is what we built.** An event is a C++ struct with a field for each thing that may be
  sent; there is no field for anything else, so the allow-list holds by construction. An SDK gathers on its
  own (modules with their full paths, contexts, whatever a new release adds) and would have to be stripped
  after the fact, a deny-list in practice. With crashpad, its hooks don't even see a native crash's report.
- **No new dependency.** sentry-native would have to be added to the recipe, to three CI workflows, to the
  hub's image and to the build machines' container, and omarchy-pkgs would have to accept it.
- **Core dumps stay.** The handler writes a small file and lets the signal kill the process as it would
  have, so systemd-coredump keeps working. Under a sanitizer, or where a handler is installed already, it
  installs none.
- **A crash is sent by the next start**, from the file the handler left; nothing is sent from a signal
  handler.

How it is built:

- `-DOMABOOK_REPORTS=OFF` compiles no reporting code: none of the files above, no signal handler, no
  command, no settings section.
- A report needs an address (a Sentry DSN), compiled in. `-DOMABOOK_SENTRY_DSN=`, `-DOMABOOK_SENTRY_ENVIRONMENT=`
  and `-DOMABOOK_SENTRY_RELEASE=` set them; a release build (`OMABOOK_RELEASE=1` in the environment) takes
  them from `SENTRY_DSN`, `SENTRY_ENVIRONMENT` and `SENTRY_RELEASE`. Without `OMABOOK_RELEASE` those are
  ignored, so a developer's own `SENTRY_DSN`, set for some other project, never ends up in a build.
  There is no address at run time either, for the same reason.
- **Without an address the program is silent**: no handler, no folder, no notice, and Settings says only
  that this build sends no reports. omarchy-pkgs' build, the hub's image and every build of one's own are
  such builds. (The omarchy-pkgs pull request, omacom/omarchy-pkgs#2779, gives its recipe the address; until
  omarchy-pkgs takes it, its build stays silent.)
- Only an address in Sentry's EU region (`*.ingest.de.sentry.io`, over https) is taken; any other is
  refused.

Whether, and after what (#326):

- **Opt-out.** Where a build has an address, reports are on unless turned off. No confirmation holds sending
  back.
- **Told first, and nothing in that run.** A note in the window, or once on standard error by a command in a
  terminal. Whether someone was told is read when a run starts (`reports_told_starts` in `config.json`): a run
  that began without it sends and counts nothing, even once they answer. It is written when they answer, when
  the window that showed the note closes, or when the command that printed it ends. A new key, so that someone
  asked only about crash reports is told about starts too; their "no" still holds.

What is counted (#326):

- Sentry's release health **sessions**, in the same envelope format as the events: release, environment, status
  (`ok`, `exited`, `crashed`; "errored" is a session with errors), start, duration, the random install id as
  the distinct id and a random id of the run. This is what Sentry's adoption, user counts and crash-free rates
  are made of. No `ip_address` attribute is sent.
- One for each run of the window and the MCP server; of the commands one a day for each install and release.
- A run waits in a file owned by its process, which alone sends it, so that two programs don't count one run
  twice. A later start takes over what a process that is gone left: crashed where it left a crash file.
- At most thirty wait, none longer than the five days Sentry accepts.

The sender's place (#325): Sentry derives `user.geo` from the connection's address even with `infer_ip: never`
unless the event holds a place already, so an event carries one that names none (`region: withheld`). The
project's scrubbing rule removing `$user.geo.**` stays required (docs/release.md): it does not depend on how
Sentry's ingestion behaves.

Who reports:

- The window, the commands and the MCP server (#13).
- **Not the hub** (`omabook hub run` and `omabook hub session`). It has no window to say first what is
  sent and to offer to turn it off, its owner may not be the one reading its terminal, and its image carries
  no address. Its journal and `omabook logs` stay what they are.
- Never under a test runner (ctest, `QT_QPA_PLATFORM=offscreen` or `minimal` as the program was started,
  CI), never when turned off (`"reports": false`, `omabook reports off`, `OMABOOK_NO_REPORTS`,
  `DO_NOT_TRACK`), and never while `config.json` can't be read.

## Consequences

- We own the envelope format (small, documented and stable) and the crash handler, which must stay
  async-signal-safe.
- Stack traces are addresses with each module's build id; Sentry names them from the debug symbols the
  release uploads (#19), its libraries' from Arch's debuginfod, uploaded at a release and daily (#327). For
  builds whose symbols were never uploaded, the program exports its symbols' names (`ENABLE_EXPORTS`), and
  the next start of the same build says them for Omabook's own frames (`src/crashnames.cpp`). It is done
  there, not in the signal handler, which stays async-signal-safe; a program updated between the crash and
  the next start sends that crash without names. The handler has no minidump: no memory, no registers, no other threads, which is
  less to debug with and nothing to leak.
- The handler covers the main thread's stack overflow only (it has the one alternate stack); another
  thread's overflow ends in a core dump without a report.

## Alternatives considered

- **sentry-native with the in-process backend and a `before_send` hook**: works, but adds the dependency
  above and scrubs after gathering.
- **sentry-native bundled and built with the project**: omarchy-pkgs builds from the source tarball, so the
  SDK's sources would have to be vendored.
- **No SDK and no handler, reading systemd-coredump afterwards**: only on systems that have it, with
  permissions that differ, and a core holds the very memory that must never leave.
