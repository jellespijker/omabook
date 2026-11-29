#!/usr/bin/env python3
"""The release's own tools (packaging/release/, docs/release.md), each on made-up files.

- split-symbols keeps a program's debug symbols aside, under the id the stripped program has (#19);
- upload-symbols says nothing is uploaded where a Sentry secret is missing, and fails where an upload does (#19).

Nothing here reaches the network: sentry-cli is a stand-in. A test whose tools aren't installed is skipped.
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
        # No secret of this computer's reaches a tool under test.
        self.environment = {name: value for name, value in os.environ.items() if not name.startswith(("SENTRY_", "OMABOOK_", "GNUPG"))}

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


if __name__ == "__main__":
    unittest.main()
