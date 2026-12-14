#!/usr/bin/env python3
"""Integration scenarios for the architecture-facts gate.

These scenarios exercise the entrypoints rather than the Python functions:

* the shared static-gate runner, a CTest invocation of the registered gate
  command and `scripts/validate.sh` all exit non-zero on the same drifting
  document;
* the pre-commit hook blocks a staged commit whose tracked document carries a
  stale fact.

Every scenario copies the working tree into a temporary directory and never
writes to the repository.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
IGNORED_NAMES = {
    ".git",
    "graphify-out",
    "html",
    ".pytest_cache",
    ".nexigen-run",
    ".opencode",
}


def _ignore(directory: str, names: list[str]) -> set[str]:
    ignored = {name for name in names if name in IGNORED_NAMES}
    if Path(directory) == REPO_ROOT:
        ignored.update(
            name for name in names
            if name == "build" or name.startswith("build-")
            or name.startswith("nexigen-suite-"))
    return ignored


def copy_repo(destination: Path) -> Path:
    root = destination / "repo"
    shutil.copytree(REPO_ROOT, root, ignore=_ignore)
    return root


def init_git(root: Path) -> None:
    def git(*args: str) -> None:
        subprocess.run(
            ["git", "-C", str(root), *args],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )

    git("init", "-q")
    git("config", "user.email", "gate-test@example.invalid")
    git("config", "user.name", "gate-test")
    git("add", "-A")
    git("commit", "-qm", "baseline")


def stale_facts_document(root: Path) -> Path:
    path = root / "docs" / "architecture.md"
    text = path.read_text(encoding="utf-8")
    stale = re.sub(
        r"(\| `capabilities` \| )\d+( \|)",
        r"\g<1>68\g<2>",
        text,
        count=1,
    )
    if stale == text:
        raise AssertionError("fixture document has no capabilities fact row")
    path.write_text(stale, encoding="utf-8")
    return path


class ArchitectureFactsIntegrationTest(unittest.TestCase):
    def test_shared_runner_and_ctest_fail_together(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = copy_repo(Path(temporary))
            init_git(root)
            stale_facts_document(root)

            runner = subprocess.run(
                ["bash", str(root / "scripts" / "run-quality-gates.sh")],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertNotEqual(runner.returncode, 0,
                                runner.stdout + runner.stderr)
            self.assertIn("docs/architecture.md", runner.stdout)
            self.assertIn("fact `capabilities` is 68", runner.stdout)

            build_dir = Path(temporary) / "ctest-build"
            build_dir.mkdir()
            (build_dir / "CTestTestfile.cmake").write_text(
                "add_test(nexigen_architecture_docs_gate "
                f"\"{sys.executable}\" "
                f"\"{root / 'cmake' / 'check_architecture_docs.py'}\" "
                f"--root \"{root}\")\n",
                encoding="utf-8",
            )
            ctest = subprocess.run(
                ["ctest", "--test-dir", str(build_dir),
                 "-R", "^nexigen_architecture_docs_gate$",
                 "--output-on-failure"],
                capture_output=True,
                text=True,
                timeout=120,
            )
            self.assertNotEqual(ctest.returncode, 0,
                                ctest.stdout + ctest.stderr)
            self.assertIn("fact `capabilities` is 68", ctest.stdout)
            self.assertIn("The following tests FAILED", ctest.stdout)

    def test_validate_script_runs_gate_and_fails_on_drift(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = copy_repo(Path(temporary))
            init_git(root)
            (root / "build-verify").mkdir()
            stale_facts_document(root)
            validate = subprocess.run(
                ["bash", str(root / "scripts" / "validate.sh"),
                 "--tier", "module", "--modules", "core"],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertNotEqual(validate.returncode, 0,
                                validate.stdout + validate.stderr)
            self.assertIn("architecture_docs", validate.stdout)
            log = root / "build-verify" / "validate-architecture-docs.log"
            self.assertTrue(log.is_file(),
                            "scripts/validate.sh did not run the architecture-docs gate")
            self.assertIn("fact `capabilities` is 68",
                          log.read_text(encoding="utf-8"))

    def test_precommit_hook_blocks_staged_stale_document(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = copy_repo(Path(temporary))
            init_git(root)
            path = stale_facts_document(root)
            subprocess.run(
                ["git", "-C", str(root), "add",
                 path.relative_to(root).as_posix()],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            hook = subprocess.run(
                ["bash", str(root / ".githooks" / "pre-commit")],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertNotEqual(hook.returncode, 0,
                                hook.stdout + hook.stderr)
            self.assertIn("quality gates: check_architecture_docs", hook.stdout)
            self.assertIn("fact `capabilities` is 68", hook.stdout)


if __name__ == "__main__":
    unittest.main()
