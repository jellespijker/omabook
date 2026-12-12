# Releases: secrets, debug symbols and the signing key

What a release needs beyond a version tag. The workflow is
[`.github/workflows/release.yml`](../.github/workflows/release.yml). Everything here is optional: without a
secret the step that needs it is left out, and a run by hand (`workflow_dispatch`) publishes nothing.

## The Flatpak

The `flatpak` job builds [`packaging/flatpak/io.github.jellespijker.omabook.yml`](../packaging/flatpak/io.github.jellespijker.omabook.yml)
on the KDE runtime from Flathub, installs the bundle and runs `omabook --version` and `restic version` from it,
and attaches `omabook-<version>-x86_64.flatpak` to the release (#459). It needs no secret of its own: with
`SENTRY_DSN` its reports carry the environment `flatpak`, so Sentry counts its installs apart from the
package's, and with the other Sentry settings its own debug symbols are uploaded (the Flatpak's program is a
build of its own). Its tests are the package's: the job builds only the program.

What the sandbox lets through: the home folder (the library, the settings, the Omarchy theme and language,
where the package keeps them too), the network, sound, the ssh agent, the keyring, notifications, UPower and
NetworkManager, and `org.freedesktop.Flatpak`, so that `omabook-flatpak`, its command, can run the programs in
[`packaging/flatpak/host-programs`](../packaging/flatpak/host-programs) on the host when the computer has
them. restic is inside, and ssh comes with the runtime. A new program Omabook runs and the runtime lacks goes
into that list. The hub's systemd units and the Folio plugin are left out.

To build it by hand, with `flatpak-builder` and Flathub added:

```bash
flatpak-builder --user --install-deps-from=flathub --force-clean --repo=repo build \
  packaging/flatpak/io.github.jellespijker.omabook.yml
flatpak build-bundle repo omabook.flatpak io.github.jellespijker.omabook
```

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

The function names every build exports for its reports ([privacy.md](privacy.md#function-names-in-a-crash))
stay in the stripped program, which they make about 1.2 MB larger installed and 0.3 MB larger compressed (measured
on the x86_64 build of 0.7.1: 23.3 to 24.5 MB, and 8.0 to 8.3 MB with zstd).

### The libraries' symbols

Frames in Qt, glibc and other libraries need those libraries' debug symbols, which Arch's
[debuginfod](https://debuginfod.archlinux.org) serves by build id. Sentry reads from such a server only on a
paid plan, so [`packaging/release/upload-library-symbols`](../packaging/release/upload-library-symbols)
fetches and uploads them, one file at a time. The workflow
[`library-symbols.yml`](../.github/workflows/library-symbols.yml) runs it with the newest release's package
installed in a clean, updated Arch container:

- **at each release** (a job of the release workflow, which holds up neither the package nor the signing);
- **every day**, since Arch updates Qt and glibc under installed packages. The build ids uploaded are kept in
  the Actions cache, so only new ones are fetched; run it by hand with **all** after changing the Sentry project.

It needs `SENTRY_AUTH_TOKEN`, `SENTRY_ORG` and `SENTRY_PROJECT`, does nothing without them, reads the
repository only, and uploads debug files and nothing else.

Which libraries: those the program links and those Qt loads for it (its platform, image, database, TLS and
multimedia plugins and QML modules), of Qt, glibc, the GCC runtime, GLib, Poppler, libarchive, libsodium,
Opus, ZXing-cpp, Wayland and xkbcommon. Others a crash rarely runs through (ICU, HarfBuzz, OpenSSL, ...) are left out to
spare Sentry's storage. A full set is large: about 1.5 GB, most of it Qt (`Qt6Quick` alone 270 MB, `Qt6Qml`
260 MB, `Qt6Core` 130 MB), and a Qt update brings most of it again. Watch the project's debug files in Sentry
(Project Settings, Debug Files) and delete old ones when they are in the way.

A package built from Arch's newest libraries on a given day is covered from that day on. A library Omarchy
ships that Arch no longer does, and that no earlier run saw, stays addresses; so do other distributions'.

The build reads `SENTRY_DSN`, `SENTRY_ENVIRONMENT` and `SENTRY_RELEASE` only when `OMABOOK_RELEASE=1`, so that
a `SENTRY_DSN` in someone's own shell never ends up in a build. The recipe,
[`packaging/omarchy-pkgs/PKGBUILD`](../packaging/omarchy-pkgs/PKGBUILD), sets `OMABOOK_RELEASE=1`, the address
and the environment `omarchy-pkgs` in its `build()`, unless the build sets `OMABOOK_RELEASE` itself: the package
job does, and keeps its own address and the environment `release` (#328). An address only accepts reports,
and any package built with it holds it readably. omarchy-pkgs builds without any of
them until its pull request (omacom/omarchy-pkgs#2779) is merged, and uploads no debug symbols, so its stacks
carry function names ([privacy.md](privacy.md#function-names-in-a-crash)). The recipe job checks each tag's
package from the recipe: the address and the environment are in its program, `omabook reports` there says it
can send, and its `check()`, which ran every suite with them, sent nothing (a test run never does). Its
`check-summary.txt` says so.

After the first release with reports, check in Sentry that a report's stack shows names and lines (#15), and
that its Releases page shows the release with adoption, users and crash-free sessions (#326).

After each release, crash the published package once (`kill -SEGV` its running window with reports on, then
start it again): the event in Sentry shows function, file and line in Omabook's frames and in Qt's (#327).

### Required settings of the Sentry project

These are part of what [docs/privacy.md](privacy.md) promises, and are set before any build is given the
project's address.

| Setting | Value |
|---|---|
| Security & Privacy, "Prevent Storing of IP Addresses" | on |
| Security & Privacy, "Data Scrubber" | on |
| Security & Privacy, "Advanced Data Scrubbing" | a rule `[Remove] [Anything] from [$user.geo.**]` |

The last one is needed because Sentry derives a country, region and city from the address a report arrives
from, although the report carries `ip_address: null` and `infer_ip: never` and the project stores no IP
addresses (#325).

To check it, send a report from a test build given the project's address, open the event in Sentry and look at
its JSON: there is no `user.geo`. A `user.geo` holding a real place means the rule is missing or wrong. One
holding only `"region": "withheld"`, which Omabook sends so that Sentry looks nothing up, means the rule is
missing: add it. Check again after changing any of these settings.

## The signing key

Packages and the pacman repository are signed when the `OMABOOK_REPO_KEY` secret holds a key. Then a release
**fails** when signing fails, when pacman in a clean container doesn't take the packages as signed
([`packaging/release/verify`](../packaging/release/verify), a signature required of every file), or when the
published package or repository can't be installed.

### Making it

A key used for nothing else, on a computer you trust, in a keyring of its own:

```bash
export GNUPGHOME=~/omabook-release-key   # not your own keyring; back it up offline
mkdir -m 700 "$GNUPGHOME"
gpg --quick-generate-key 'Omabook releases <your address>' ed25519 cert 3y
fpr=$(gpg --list-keys --with-colons | awk -F: '$1 == "fpr" { print $10; exit }')
gpg --quick-add-key "$fpr" ed25519 sign 1y
```

- The **primary key** only certifies. It stays offline, with a passphrase, and with the revocation certificate
  gpg wrote to `$GNUPGHOME/openpgp-revocs.d/<fingerprint>.rev`. Keep a copy of that certificate apart from the
  key: it is what you use if the key itself is lost.
- The **signing subkey** is what the workflow gets. The secret must be usable without a passphrase, as the
  workflow can't type one: export it from a copy of the keyring where the passphrase has been removed
  (`gpg --edit-key "$fpr" passwd`), and remove that copy afterwards.

```bash
gpg --armor --export-secret-subkeys "$fpr" | gh secret set OMABOOK_REPO_KEY -R jellespijker/omabook
```

### Publishing the public key

```bash
gpg --armor --export "$fpr" > share/omabook/omabook-repo.asc   # commit it
gpg --keyserver keys.openpgp.org --send-keys "$fpr"
```

Once `share/omabook/omabook-repo.asc` is in the repository, the workflow verifies every release against it: a
release signed by any other key fails. Try it with a run by hand first, which signs and verifies and
publishes nothing. After the first signed release, put the fingerprint and the two ways to install (the
package's link with `pacman -U`, and the `[omabook]` repository) in the README, and sign the tags too
(`git tag -s`). Not before: the README must not promise signatures that aren't there.

People then trust the key once:

```bash
sudo pacman-key --recv-keys <fingerprint>
sudo pacman-key --lsign-key <fingerprint>
```

### Rotating

**The signing subkey** (every year, before it expires, or when the secret may have leaked). With the primary
key:

```bash
gpg --quick-add-key "$fpr" ed25519 sign 1y
gpg --edit-key "$fpr"     # key <the old subkey>, revkey if it may have leaked, save
gpg --armor --export "$fpr" > share/omabook/omabook-repo.asc
gpg --keyserver keys.openpgp.org --send-keys "$fpr"
gpg --armor --export-secret-subkeys '<the new subkey id>!' | gh secret set OMABOOK_REPO_KEY -R jellespijker/omabook
```

The fingerprint people trust stays the same. They need the new public key
(`sudo pacman-key --refresh-keys <fingerprint>`, or `--recv-keys` again): say so in the release notes of the
first release signed with it. An old subkey that merely expired leaves earlier packages valid; one revoked
as compromised makes them invalid, which is what it is for: sign and upload them again if they should stay
installable.

**Extending the primary key's expiry:** `gpg --quick-set-expire "$fpr" 3y`, then export and publish as above.

**A new primary key** (the old one is old or lost): make it as above, certify it with the old one if you can
(`gpg --default-key <old> --sign-key <new>`), commit the new public key, replace the secret, and say in the
release notes and the README that the fingerprint changed and how to check it. The first release signed with
it needs every user to trust the new key.

### Revoking

When the primary key, or a copy of it, may be in someone else's hands:

1. Delete the secret: `gh secret delete OMABOOK_REPO_KEY -R jellespijker/omabook`. Releases are unsigned until
   there is a new one.
2. Import the revocation certificate (remove the colon gpg put before its first line, which keeps it from
   being used by accident), and publish: `gpg --import <fingerprint>.rev`, then
   `gpg --keyserver keys.openpgp.org --send-keys "$fpr"` and the exported public key on the `repo` release.
3. Remove the signatures and the repository database from the `repo` release.
4. Say it in the README and the release notes: the revoked fingerprint, and that people remove it with
   `sudo pacman-key --delete <fingerprint>`.
5. Make a new key, as above.

When only the signing subkey may have leaked, revoke that subkey and rotate it as above; the primary key and
its fingerprint stay.
