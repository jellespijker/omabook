#!/usr/bin/env python3
"""The release's own tools (packaging/release/, docs/release.md), each on made-up files.

- split-symbols keeps a program's debug symbols aside, under the id the stripped program has (#19);
- upload-symbols says nothing is uploaded where a Sentry secret is missing, and fails where an upload does (#19);
- upload-library-symbols fetches the libraries' symbols by build id and uploads them and nothing else (#327);
- sign and verify: pacman takes what was signed, and nothing tampered with or signed by another key (#21),
  with keys made for the test in a folder that goes with it;
- kit-pinned: the recipe fetches the shelfkit commit the submodule pins, and no other (ADR 0008, #389).
- the recipe's build() gives the report address under the environment omarchy-pkgs, but not over a release's own (#328).

Nothing here reaches the network: sentry-cli, curl and pacman are stand-ins. A test whose tools aren't installed is skipped.
Run: python3 tests/release_tests.py
"""

from __future__ import annotations

import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "packaging" / "release"


def missing(*tools: str) -> str:
    absent = [tool for tool in tools if shutil.which(tool) is None]
    return f"not installed: {', '.join(absent)}" if absent else ""


class Scratch(unittest.TestCase):
    def setUp(self) -> None:
        self.folder = tempfile.TemporaryDirectory(prefix="omb-")
        self.root = Path(self.folder.name)
        # No secret of this computer's reaches a tool under test, and no GIT_DIR
        # or GIT_INDEX_FILE: git run here works on the scratch folder's own
        # repository, never on the checkout the tests run from.
        self.environment = {
            name: value for name, value in os.environ.items() if not name.startswith(("SENTRY_", "OMABOOK_", "GNUPG", "GIT_"))
        }

    def tearDown(self) -> None:
        self.folder.cleanup()

    def run_tool(self, *command: object, **variables: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [str(word) for word in command],
            cwd=self.root,
            capture_output=True,
            text=True,
            env={**self.environment, **variables},
        )

    def passes(self, *command: object, **variables: str) -> str:
        done = self.run_tool(*command, **variables)
        self.assertEqual(done.returncode, 0, f"{command}: {done.stdout}{done.stderr}")
        return done.stdout + done.stderr

    def fails(self, *command: object, **variables: str) -> str:
        done = self.run_tool(*command, **variables)
        self.assertNotEqual(done.returncode, 0, f"{command} passed: {done.stdout}{done.stderr}")
        return done.stdout + done.stderr


@unittest.skipIf(missing("gcc", "objcopy", "readelf", "strip"), missing("gcc", "objcopy", "readelf", "strip"))
class Symbols(Scratch):
    def program(self, name: str, *flags: str) -> Path:
        (self.root / "main.c").write_text("int main(void) { return 0; }\n", encoding="utf-8")
        self.passes("gcc", *flags, "-o", name, "main.c")
        return self.root / name

    def build_id(self, file: Path) -> str:
        said = self.passes("readelf", "-n", file)
        return next(line.split()[-1] for line in said.splitlines() if "Build ID:" in line)

    def test_split_off_under_the_stripped_programs_id(self) -> None:
        program = self.program("omabook", "-g1", "-Wl,--build-id=sha1")
        self.passes(TOOLS / "split-symbols", program, self.root / "symbols")
        debug = self.root / "symbols" / "omabook.debug"
        # As makepkg strips the package's program afterwards.
        self.passes("strip", program)
        self.assertEqual(self.build_id(debug), self.build_id(program))
        self.assertIn(".debug_line", self.passes("readelf", "-S", "--wide", debug))
        self.assertNotIn(".debug_line", self.passes("readelf", "-S", "--wide", program))

    def test_symbols_that_would_name_nothing_fail(self) -> None:
        bare = self.program("bare", "-Wl,--build-id=sha1")
        self.passes("strip", bare)
        self.assertIn("no debug information", self.fails(TOOLS / "split-symbols", bare, self.root / "symbols"))
        unnamed = self.program("unnamed", "-g1", "-Wl,--build-id=none")
        self.assertIn("no build id", self.fails(TOOLS / "split-symbols", unnamed, self.root / "symbols"))


class Upload(Scratch):
    secrets = {"SENTRY_AUTH_TOKEN": "made-up", "SENTRY_ORG": "made-up", "SENTRY_PROJECT": "made-up"}

    def setUp(self) -> None:
        super().setUp()
        tools = self.root / "tools"
        tools.mkdir()
        stand_in = tools / "sentry-cli"
        stand_in.write_text('#!/bin/sh\necho "$SENTRY_URL $*" >> "$CALLS"\nexit "${ANSWER:-0}"\n', encoding="utf-8")
        stand_in.chmod(0o755)
        self.calls = self.root / "calls"
        self.environment["PATH"] = f"{tools}:{self.environment['PATH']}"
        self.environment["CALLS"] = str(self.calls)
        (self.root / "symbols").mkdir()
        (self.root / "symbols" / "omabook.debug").write_bytes(b"")

    def upload(self, **variables: str) -> subprocess.CompletedProcess:
        return self.run_tool(TOOLS / "upload-symbols", self.root / "symbols", "omabook@1.2.3", **variables)

    def test_quiet_without_any_one_secret(self) -> None:
        for absent in self.secrets:
            done = self.upload(**{name: value for name, value in self.secrets.items() if name != absent})
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertIn("no debug symbols are uploaded", done.stdout)
        self.assertFalse(self.calls.exists())

    def test_the_release_and_its_symbols_go_to_the_eu(self) -> None:
        done = self.upload(**self.secrets, SENTRY_URL="https://example.org/")
        self.assertEqual(done.returncode, 0, done.stderr)
        eu = "https://de.sentry.io/ "
        self.assertEqual(
            self.calls.read_text(encoding="utf-8").splitlines(),
            [
                eu + "releases new omabook@1.2.3",
                eu + f"debug-files upload --include-sources {self.root / 'symbols'}",
                eu + "releases finalize omabook@1.2.3",
            ],
        )

    def test_a_failed_upload_fails(self) -> None:
        self.assertNotEqual(self.upload(**self.secrets, ANSWER="1").returncode, 0)

    def test_no_symbols_to_upload_fails(self) -> None:
        (self.root / "symbols" / "omabook.debug").unlink()
        done = self.upload(**self.secrets)
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("no .debug file", done.stderr)


STAND_INS = {
    "sentry-cli": 'echo "$SENTRY_URL $*" >> "$CALLS"\n'
    'for file in "$3"/*; do echo "file $(basename "$file")" >> "$CALLS"; done\nexit "${ANSWER:-0}"',
    # The packages that own the libraries the program of the test links.
    "pacman": 'case $(basename "$2") in libc.so*|ld-*) echo glibc;; *) echo "${OTHER_PACKAGE:-unwanted}";; esac',
    # Serves the library itself as its debug file: it has the build id asked for.
    "curl": """while (( $# > 1 )); do [[ $1 == -o ]] && out=$2; shift; done
echo "fetch $1" >> "$CALLS"
code=${CODE:-200}
for library in $LIBRARIES; do
  [[ $1 == */$(readelf -n "$library" | awk '/Build ID:/ { print $3 }')/debuginfo ]] && cp "$library" "$out"
done
[[ ${CONTENT:-} ]] && echo "$CONTENT" > "$out"
printf '%s' "$code" """,
}


@unittest.skipIf(missing("gcc", "ldd", "readelf"), missing("gcc", "ldd", "readelf"))
class LibraryUpload(Scratch):
    secrets = Upload.secrets

    def setUp(self) -> None:
        super().setUp()
        tools = self.root / "tools"
        tools.mkdir()
        for name, script in STAND_INS.items():
            stand_in = tools / name
            stand_in.write_text(f"#!/bin/bash\n{script}\n", encoding="utf-8")
            stand_in.chmod(0o755)
        (self.root / "main.c").write_text("int main(void) { return 0; }\n", encoding="utf-8")
        self.passes("gcc", "-o", "omabook", "main.c")
        linked = self.passes("ldd", "omabook")
        libraries = [os.path.realpath(word) for word in linked.split() if word.startswith("/")]
        self.libc = next(library for library in libraries if "libc.so" in library)
        self.calls = self.root / "calls"
        self.uploaded = self.root / "uploaded"
        self.environment.update(
            PATH=f"{tools}:{self.environment['PATH']}",
            CALLS=str(self.calls),
            LIBRARIES=" ".join(libraries),
            OMABOOK_QT=str(self.root / "no-qt"),
        )

    def upload(self, **variables: str) -> subprocess.CompletedProcess:
        return self.run_tool(TOOLS / "upload-library-symbols", self.root / "omabook", **variables)

    def said(self) -> list[str]:
        return self.calls.read_text(encoding="utf-8").splitlines() if self.calls.exists() else []

    def test_quiet_without_any_one_secret(self) -> None:
        for absent in self.secrets:
            done = self.upload(**{name: value for name, value in self.secrets.items() if name != absent})
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertIn("no debug symbols are uploaded", done.stdout)
        self.assertEqual(self.said(), [])

    def test_the_wanted_libraries_debug_files_go_to_the_eu_and_nothing_else(self) -> None:
        done = self.upload(**self.secrets, OMABOOK_UPLOADED=str(self.uploaded), SENTRY_URL="https://example.org/")
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        calls = self.said()
        uploads = [call for call in calls if call.startswith("https://")]
        self.assertTrue(uploads)
        for call in uploads:
            self.assertTrue(call.startswith("https://de.sentry.io/ debug-files upload "), call)
        # Only the packages named: glibc's files, the loader among them.
        files = [call.split()[1] for call in calls if call.startswith("file ")]
        self.assertIn(Path(self.libc).name + ".debug", files)
        self.assertTrue(all(name.startswith(("libc.so", "ld-")) for name in files), files)
        ids = self.uploaded.read_text(encoding="utf-8").split()
        self.assertEqual(len(ids), len(files))
        for identity in ids:
            self.assertIn(f"fetch https://debuginfod.archlinux.org/buildid/{identity}/debuginfo", calls)
        # The folder each came into is gone with the run.
        self.assertFalse(any(Path(call.split()[-1]).exists() for call in uploads))
        # The next run fetches none of them again.
        self.calls.unlink()
        done = self.upload(**self.secrets, OMABOOK_UPLOADED=str(self.uploaded))
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertEqual(self.said(), [])

    def test_symbols_debuginfod_lacks_are_passed_over(self) -> None:
        done = self.upload(**self.secrets, CODE="404", OMABOOK_UPLOADED=str(self.uploaded))
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertIn("has no symbols", done.stdout)
        self.assertFalse(any(call.startswith("https://") for call in self.said()))
        self.assertEqual(self.uploaded.read_text(encoding="utf-8"), "")

    def test_what_fails_fails_the_run_and_is_tried_again(self) -> None:
        for variables in ({"CODE": "503"}, {"CONTENT": "<html>not symbols</html>"}, {"ANSWER": "1"}):
            done = self.upload(**self.secrets, **variables, OMABOOK_UPLOADED=str(self.uploaded))
            self.assertNotEqual(done.returncode, 0, f"{variables}: {done.stdout}")
            self.assertEqual(self.uploaded.read_text(encoding="utf-8"), "", variables)

    def test_finding_no_library_fails(self) -> None:
        (self.root / "tools" / "pacman").write_text("#!/bin/bash\necho unwanted\n", encoding="utf-8")
        self.assertIn("no library", self.upload(**self.secrets).stderr)


SIGNING = ("gpg", "gpgconf", "repo-add", "pacman", "pacman-key", "bsdtar", "fakeroot")


@unittest.skipIf(missing(*SIGNING), missing(*SIGNING))
class Signing(Scratch):
    """With keys made here, never kept: a primary key that only certifies, and a subkey that signs."""

    def setUp(self) -> None:
        super().setUp()
        self.keyrings: list[Path] = []
        content = self.root / "content" / "usr" / "share" / "omabook-test"
        content.mkdir(parents=True)
        (content / "file").write_text("made up\n", encoding="utf-8")
        (self.root / "content" / ".PKGINFO").write_text(
            "pkgname = omabook-test\npkgver = 1-1\npkgdesc = made up\narch = any\nsize = 8\n", encoding="utf-8"
        )
        self.release = self.root / "release"
        self.release.mkdir()
        self.package = self.release / "omabook-test-1-1-any.pkg.tar.zst"
        self.passes("bsdtar", "--zstd", "-cf", self.package, "-C", self.root / "content", ".PKGINFO", "usr")

    def tearDown(self) -> None:
        for keyring in self.keyrings:
            subprocess.run(["gpgconf", "--homedir", str(keyring), "--kill", "all"], capture_output=True)
        super().tearDown()

    def key(self, name: str, expires: str = "1d", made_at: str = "") -> tuple[str, Path]:
        """The secret subkey as the release's secret holds it, and the public key's file."""
        keyring = self.root / f"keys-{name}"
        keyring.mkdir(mode=0o700)
        self.keyrings.append(keyring)
        gpg = ["gpg", "--homedir", keyring, "--batch", "--quiet", "--pinentry-mode", "loopback", "--passphrase", ""]
        if made_at:
            gpg += ["--faked-system-time", made_at]
        user = f"{name} <{name}@example.invalid>"
        self.passes(*gpg, "--quick-generate-key", user, "ed25519", "cert", expires)
        listed = self.passes(*gpg, "--list-keys", "--with-colons")
        primary = next(line.split(":")[9] for line in listed.splitlines() if line.startswith("fpr:"))
        self.passes(*gpg, "--quick-add-key", primary, "ed25519", "sign", expires)
        secret = self.passes(*gpg, "--armor", "--export-secret-subkeys", primary)
        public = self.root / f"{name}.asc"
        public.write_text(self.passes(*gpg, "--armor", "--export", primary), encoding="utf-8")
        return secret, public

    def sign(self, secret: str) -> subprocess.CompletedProcess:
        return self.run_tool(TOOLS / "sign", self.release, OMABOOK_REPO_KEY=secret)

    def verify(self, public: Path, package: Path) -> subprocess.CompletedProcess:
        return self.run_tool("fakeroot", TOOLS / "verify", public, package)

    def test_pacman_takes_what_was_signed(self) -> None:
        secret, public = self.key("release")
        done = self.sign(secret)
        self.assertEqual(done.returncode, 0, done.stderr)
        for name in (
            self.package.name + ".sig",
            "omabook.db",
            "omabook.db.sig",
            "omabook.db.tar.gz.sig",
            "omabook.files",
            "omabook.files.sig",
            "omabook-repo.asc",
        ):
            self.assertTrue((self.release / name).is_file(), name)
        self.assertNotIn("PRIVATE", (self.release / "omabook-repo.asc").read_text(encoding="utf-8"))
        # By the exported key, and by the one a repository would hold.
        for trusted in (self.release / "omabook-repo.asc", public):
            done = self.verify(trusted, self.package)
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_pacman_refuses_what_was_changed_or_unsigned(self) -> None:
        secret, public = self.key("release")
        self.assertNotEqual(self.verify(public, self.package).returncode, 0, "an unsigned package was taken")
        self.assertEqual(self.sign(secret).returncode, 0)
        with self.package.open("ab") as package:
            package.write(b"changed")
        self.assertNotEqual(self.verify(public, self.package).returncode, 0, "a changed package was taken")

    def test_pacman_refuses_another_keys_signature(self) -> None:
        secret, _ = self.key("another")
        _, public = self.key("release")
        self.assertEqual(self.sign(secret).returncode, 0)
        self.assertNotEqual(self.verify(public, self.package).returncode, 0)

    def test_signing_fails_without_a_usable_key(self) -> None:
        _, public = self.key("release")
        expired, _ = self.key("expired", expires="1d", made_at="20200101T000000!")
        for secret in ("", "not a key", public.read_text(encoding="utf-8"), expired):
            done = self.sign(secret)
            self.assertNotEqual(done.returncode, 0, f"signed with {secret[:40]!r}: {done.stdout}")
            self.assertFalse((self.release / (self.package.name + ".sig")).exists())


class KitPinned(Scratch):
    """A checkout whose external/shelfkit pins a made-up commit, and a recipe that names one."""

    PINNED = "1" * 40

    def setUp(self) -> None:
        super().setUp()
        self.passes("git", "init", "-q")
        self.passes("git", "update-index", "--add", "--cacheinfo", f"160000,{self.PINNED},external/shelfkit")
        self.passes("git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "commit", "-qm", "pin the kit")

    def recipe(self, commit: str) -> Path:
        recipe = self.root / "PKGBUILD"
        recipe.write_text(f"pkgname=omabook\n_shelfkit={commit}\nsha256sums=('SKIP'\n            'abc')\n", encoding="utf-8")
        return recipe

    def test_the_pinned_commit_passes(self) -> None:
        self.assertIn(self.PINNED, self.passes(TOOLS / "kit-pinned", self.recipe(self.PINNED)))

    def test_another_commit_fails(self) -> None:
        self.assertIn(f"_shelfkit={self.PINNED}", self.fails(TOOLS / "kit-pinned", self.recipe("2" * 40)))

    def test_a_recipe_without_the_kit_fails(self) -> None:
        recipe = self.root / "PKGBUILD"
        recipe.write_text("pkgname=omabook\n", encoding="utf-8")
        self.assertIn("names no _shelfkit", self.fails(TOOLS / "kit-pinned", recipe))

    @unittest.skipUnless((TOOLS.parents[1] / ".git").exists(), "not a git checkout (a package's build)")
    def test_the_recipe_in_this_repository_is_pinned_as_its_submodule(self) -> None:
        root = TOOLS.parents[1]
        recipe = root / "packaging/omarchy-pkgs/PKGBUILD"
        done = subprocess.run([str(TOOLS / "kit-pinned"), str(recipe)], cwd=root, capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)


@unittest.skipIf(missing("bash"), missing("bash"))
class RecipeReports(Scratch):
    """The recipe's build() gives the address and the environment omarchy-pkgs, but not over a release's own (#328)."""

    RECIPE = TOOLS.parents[1] / "packaging" / "omarchy-pkgs" / "PKGBUILD"

    def built_with(self, **variables: str) -> dict[str, str]:
        # build() runs bin/build in the unpacked source; a stand-in says what it was given.
        tools = self.root / "omabook-0.0.0" / "bin"
        tools.mkdir(parents=True)
        (tools / "build").write_text(
            '#!/bin/sh\necho "release=$OMABOOK_RELEASE"\necho "environment=$SENTRY_ENVIRONMENT"\necho "dsn=$SENTRY_DSN"\n',
            encoding="utf-8",
        )
        (tools / "build").chmod(0o755)
        script = f'source "{self.RECIPE}"; srcdir="{self.root}"; build'
        said = self.passes("bash", "-c", script, **variables)
        return dict(line.split("=", 1) for line in said.splitlines() if "=" in line)

    def test_a_build_of_the_recipe_has_the_address_under_omarchy_pkgs(self) -> None:
        given = self.built_with()
        self.assertEqual(given["release"], "1")
        self.assertEqual(given["environment"], "omarchy-pkgs")
        self.assertRegex(given["dsn"], r"\Ahttps://[0-9A-Za-z]+@(?:[0-9a-z-]+\.)+ingest\.de\.sentry\.io/[0-9]+\Z")

    def test_a_release_build_keeps_its_own(self) -> None:
        given = self.built_with(OMABOOK_RELEASE="1", SENTRY_ENVIRONMENT="release", SENTRY_DSN="")
        self.assertEqual(given, {"release": "1", "environment": "release", "dsn": ""})


if __name__ == "__main__":
    unittest.main()
