#!/usr/bin/env python3
"""What an agent is told when a session starts: the ticket it is on and the harness's rules."""

from __future__ import annotations

import re
import subprocess

from harness import ROOT, git


def kit() -> None:
    """A worktree `herdr-kanban claim` made has no submodules yet: shelfkit is checked out here (ADR 0008)."""
    if (ROOT / ".gitmodules").exists() and not (ROOT / "external/shelfkit/CMakeLists.txt").exists():
        done = subprocess.run(["git", "submodule", "update", "--init"], cwd=ROOT, capture_output=True, text=True, timeout=120)
        print(
            "shelfkit checked out (git submodule update --init)."
            if done.returncode == 0
            else f"shelfkit is missing and `git submodule update --init` failed: {done.stderr.strip()}"
        )


def main() -> None:
    kit()
    branch = git("branch", "--show-current", check=False).strip()
    ticket = re.fullmatch(r"kanban/issue-(\d+)", branch)
    print(f"Branch {branch or '(detached)'}" + (f", ticket #{ticket.group(1)}: name it in every commit." if ticket else "."))
    print("Development happens in the omabook-workspace (its AGENTS.md); start with `herdr-kanban board`.")
    print("The harness checks every edit and commit. Its rules, read the one that applies before writing code:")
    for rule in sorted((ROOT / ".agents/rules").glob("*.md")):
        first = next((line for line in rule.read_text(encoding="utf-8").splitlines() if line.startswith("# ")), rule.stem)
        print(f"  .agents/rules/{rule.name}: {first.removeprefix('# ')}")


if __name__ == "__main__":
    main()
