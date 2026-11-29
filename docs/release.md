# Releases: secrets and debug symbols

What a release needs beyond a version tag. The workflow is
[`.github/workflows/release.yml`](../.github/workflows/release.yml). Everything here is optional: without a
secret the step that needs it is left out, and a run by hand (`workflow_dispatch`) publishes nothing.

## Crash reports and debug symbols

[docs/privacy.md](privacy.md) says what reports hold, [ADR 0017](adr/0017-crash-reports-by-a-reporter-of-our-own.md)
how they are built.

| Name | Kind | What it does |
|---|---|---|
| `SENTRY_DSN` | secret | Built into a tag's package as the address its reports go to. Only `https://<key>@<org>.ingest.de.sentry.io/<project>` (the EU region) is accepted; the program refuses any other. Without it the package sends nothing. |
| `SENTRY_AUTH_TOKEN` | secret | An organisation token for uploading debug files and creating releases. |
| `SENTRY_ORG`, `SENTRY_PROJECT` | variables (or secrets) | Where they are uploaded. |

With all four, the package job builds with line information (`OMABOOK_DEBUG_SYMBOLS=1`), splits
`omabook.debug` off before `makepkg` strips the program
([`packaging/release/split-symbols`](../packaging/release/split-symbols)), and after attaching the package
uploads it and the release `omabook@<version>` to Sentry's EU region
([`packaging/release/upload-symbols`](../packaging/release/upload-symbols), with a pinned `sentry-cli`). With any
missing, the upload is skipped; with all set, a failed upload fails the run.

The build reads `SENTRY_DSN`, `SENTRY_ENVIRONMENT` and `SENTRY_RELEASE` only when `OMABOOK_RELEASE=1`, so that
a `SENTRY_DSN` in someone's own shell never ends up in a build. omarchy-pkgs builds without any of them.

After the first release with reports, check in Sentry that a report's stack shows names and lines, and that
the project keeps no IP addresses and scrubs data on its side too (#15).
