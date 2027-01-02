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

import importlib.util
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_architecture_docs", REPO_ROOT / "cmake" / "check_architecture_docs.py")
docs_gate = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(docs_gate)
IGNORED_NAMES = {
    ".git",
    ".venv-tidy",
    ".cache",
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


def copy_light_repo(destination: Path) -> Path:
    def ignore(directory: str, names: list[str]) -> set[str]:
        ignored = _ignore(directory, names)
        if Path(directory) == REPO_ROOT:
            ignored.update(name for name in names
                           if name in {"tests", "examples", "benchmarks"})
        return ignored
    root = destination / "repo"
    shutil.copytree(REPO_ROOT, root, ignore=ignore)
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


def show_facts(root: Path) -> dict[str, int]:
    script = root / "cmake" / "check_architecture_docs.py"
    result = subprocess.run(
        [sys.executable, str(script), "--root", str(root), "--show-facts"],
        cwd=root,
        capture_output=True,
        text=True,
        timeout=120,
    )
    if result.returncode != 0:
        raise AssertionError(result.stdout + result.stderr)
    facts: dict[str, int] = {}
    for line in result.stdout.splitlines():
        key, _, value = line.partition(": ")
        facts[key] = int(value)
    return facts


def write_expected_facts(path: Path, before: dict[str, int],
                         after: dict[str, int]) -> None:
    keys = (
        "modules",
        "headers_total",
        "headers_public",
        "headers_detail",
        "source_cpp",
        "cli_tools",
        "capabilities",
        "requirements",
        "scenarios",
        "adrs",
        "archived_changes",
    )
    lines = ["# fact\tbefore\tafter"]
    for key in keys:
        lines.append(f"{key}\t{before[key]}\t{after[key]}")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def run_change_facts(root: Path,
                     change_dir: str) -> subprocess.CompletedProcess[str]:
    script = root / "cmake" / "check_architecture_docs.py"
    return subprocess.run(
        [sys.executable, str(script), "--root", str(root),
         "--check-change-facts", change_dir],
        cwd=root,
        capture_output=True,
        text=True,
        timeout=120,
    )


MUTATED_FILES = (
    "quality/archive-fact-corrections.tsv",
    "docs/architecture.md",
    "openspec/changes/archive/2026-12-21-mutation-wave1/proposal.md",
    "openspec/changes/archive/2026-12-21-mutation-wave1/expected-facts.tsv",
    "openspec/changes/archive/2026-12-21-mutation-wave1/amendment.md",
    "openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md",
    "openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/expected-facts.tsv",
)
CREATED_PATHS = (
    "build-matrix",
    "build-verify",
    ".git",
    "openspec/changes/missing-facts",
    "openspec/changes/integration-active",
    "openspec/changes/archive/2026-12-19-integration-match",
    "openspec/changes/archive/2026-12-19-integration-mismatch",
)


class ArchitectureFactsIntegrationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls._work = tempfile.TemporaryDirectory()
        cls._base = Path(cls._work.name)
        cls._root = copy_repo(cls._base)
        cls._originals = {}
        for relative in MUTATED_FILES:
            path = cls._root / relative
            cls._originals[relative] = (
                path.read_bytes() if path.is_file() else None)

    @classmethod
    def tearDownClass(cls) -> None:
        cls._work.cleanup()

    def setUp(self) -> None:
        root = self._root
        for relative in CREATED_PATHS:
            path = root / relative
            if path.is_dir():
                shutil.rmtree(path)
            elif path.exists():
                path.unlink()
        for relative, content in self._originals.items():
            path = root / relative
            if content is None:
                if path.exists():
                    path.unlink()
            else:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(content)
        self.root = root
        self.base = self._base

    def test_shared_runner_and_ctest_enforce_archived_change_facts(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = self.root
            build_dir = Path(temporary) / "ctest-build"
            (root / "build-matrix").mkdir()
            (root / "build-matrix" / "test-matrix-summary.tsv").write_text(
                "", encoding="utf-8")
            archived = "openspec/changes/archive/2026-12-21-mutation-wave1"
            fixture = root / archived
            proposal = fixture / "proposal.md"
            amendment = fixture / "amendment.md"
            if amendment.exists():
                amendment.unlink()
            facts = show_facts(root)
            stale_after = dict(facts)
            stale_after["requirements"] = facts["requirements"] - 1
            write_expected_facts(fixture / "expected-facts.tsv",
                                 facts, stale_after)
            ledger = root / "quality" / "archive-fact-corrections.tsv"
            keys = (
                "modules", "headers_total", "headers_public", "headers_detail",
                "source_cpp", "cli_tools", "capabilities", "requirements",
                "scenarios", "adrs", "archived_changes")
            stale_values = [str(stale_after[key]) for key in keys]
            row = "\t".join([
                fixture.name, "2026-12-28", "accepted",
                "streamline-schema-tooling-closeout", "stale fixture",
                *stale_values])
            ledger.write_text(
                ledger.read_text(encoding="utf-8") + row + "\n",
                encoding="utf-8")
            expected_error = (
                f"{archived}/expected-facts.tsv: requirements: expected after "
                f"{facts['requirements'] - 1}, actual {facts['requirements']}")

            build_dir.mkdir()
            (build_dir / "CTestTestfile.cmake").write_text(
                "add_test(nexigen_architecture_docs_gate "
                f"\"{sys.executable}\" "
                f"\"{root / 'cmake' / 'check_architecture_docs.py'}\" "
                f"--root \"{root}\")\n",
                encoding="utf-8",
            )

            def run_ctest() -> subprocess.CompletedProcess[str]:
                return subprocess.run(
                    ["ctest", "--test-dir", str(build_dir),
                     "-R", "^nexigen_architecture_docs_gate$",
                     "--output-on-failure"],
                    capture_output=True,
                    text=True,
                    timeout=120,
                )

            runner = subprocess.run(
                ["bash", str(root / "scripts" / "run-quality-gates.sh")],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertNotEqual(runner.returncode, 0,
                                runner.stdout + runner.stderr)
            self.assertIn(expected_error, runner.stdout)
            self.assertIn(f"{archived}/amendment.md: file not found",
                          runner.stdout)

            ctest = run_ctest()
            self.assertNotEqual(ctest.returncode, 0,
                                ctest.stdout + ctest.stderr)
            self.assertIn(expected_error, ctest.stdout)
            self.assertIn(f"{archived}/amendment.md: file not found",
                          ctest.stdout)

            proposal.write_text(
                proposal.read_text(encoding="utf-8")
                + "\nSee amendment.md for the corrected fact.\n",
                encoding="utf-8")
            amendment.write_text(
                "# Amendment\n\n"
                "Date: 2026-12-21\n"
                "Status: accepted\n\n"
                f"- requirements: **{facts['requirements']}**\n",
                encoding="utf-8")

            amended_runner = subprocess.run(
                ["bash", str(root / "scripts" / "run-quality-gates.sh")],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertEqual(amended_runner.returncode, 0,
                             amended_runner.stdout + amended_runner.stderr)

            amended_ctest = run_ctest()
            self.assertEqual(amended_ctest.returncode, 0,
                             amended_ctest.stdout + amended_ctest.stderr)

    # @scenario quality/architecture-facts#Shared runner and CTest fail together
    def test_shared_runner_and_ctest_fail_together(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = self.root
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
            root = copy_light_repo(Path(temporary))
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

    # @scenario quality/architecture-facts#Active change without expected-facts fails the static gate
    def test_shared_runner_fails_on_active_change_without_expected_facts(
            self) -> None:
        with tempfile.TemporaryDirectory():
            root = self.root
            change = root / "openspec" / "changes" / "missing-facts"
            change.mkdir(parents=True)
            (change / "proposal.md").write_text(
                "# Missing facts fixture\n", encoding="utf-8")
            runner = subprocess.run(
                ["bash", str(root / "scripts" / "run-quality-gates.sh")],
                cwd=root,
                capture_output=True,
                text=True,
                timeout=240,
            )
            self.assertNotEqual(runner.returncode, 0,
                                runner.stdout + runner.stderr)
            self.assertIn(
                "openspec/changes/missing-facts/expected-facts.tsv",
                runner.stdout)
            self.assertIn("active change requires expected-facts.tsv",
                          runner.stdout)

    def test_change_facts_entrypoint_scenarios(self) -> None:
        with tempfile.TemporaryDirectory():
            root = self.root

            active = "openspec/changes/integration-active"
            active_dir = root / active
            active_dir.mkdir(parents=True)
            (active_dir / "proposal.md").write_text(
                "# Active fixture\n", encoding="utf-8")
            facts = show_facts(root)
            write_expected_facts(active_dir / "expected-facts.tsv",
                                 facts, facts)
            active_check = run_change_facts(root, active)
            self.assertEqual(active_check.returncode, 0,
                             active_check.stdout + active_check.stderr)
            self.assertIn("change-facts: ok (active; before matches; after: ",
                          active_check.stdout)

            archived_match = (
                "openspec/changes/archive/2026-12-19-integration-match")
            archived_match_dir = root / archived_match
            archived_match_dir.mkdir(parents=True)
            (archived_match_dir / "proposal.md").write_text(
                "# Archived match fixture\n", encoding="utf-8")
            facts = show_facts(root)
            write_expected_facts(archived_match_dir / "expected-facts.tsv",
                                 facts, facts)
            match_check = run_change_facts(root, archived_match)
            self.assertEqual(match_check.returncode, 0,
                             match_check.stdout + match_check.stderr)
            self.assertIn("change-facts: ok (archived; after matches)",
                          match_check.stdout)

            mismatch = (
                "openspec/changes/archive/2026-12-19-integration-mismatch")
            mismatch_dir = root / mismatch
            mismatch_dir.mkdir(parents=True)
            (mismatch_dir / "proposal.md").write_text(
                "# Archived mismatch fixture\n", encoding="utf-8")
            facts = show_facts(root)
            stale_after = dict(facts)
            stale_after["requirements"] = facts["requirements"] - 1
            write_expected_facts(mismatch_dir / "expected-facts.tsv",
                                 facts, stale_after)
            mismatch_check = run_change_facts(root, mismatch)
            self.assertEqual(mismatch_check.returncode, 1,
                             mismatch_check.stdout + mismatch_check.stderr)
            self.assertIn(
                f"change-facts: requirements: expected after "
                f"{facts['requirements'] - 1}, actual {facts['requirements']}",
                mismatch_check.stdout)
            self.assertIn("amendment.md: file not found",
                          mismatch_check.stdout)

            (mismatch_dir / "proposal.md").write_text(
                "See amendment.md for the correction.\n", encoding="utf-8")
            (mismatch_dir / "amendment.md").write_text(
                "# Amendment\n\n"
                "Date: 2026-12-19\n"
                "Status: accepted\n\n"
                f"- requirements: {facts['requirements']}\n",
                encoding="utf-8")
            amended_check = run_change_facts(root, mismatch)
            self.assertEqual(amended_check.returncode, 0,
                             amended_check.stdout + amended_check.stderr)
            self.assertIn(
                "change-facts: ok (archived; amended: requirements)",
                amended_check.stdout)

    def test_change_facts_real_amendment_regression(self) -> None:
        with tempfile.TemporaryDirectory():
            root = self.root
            archived = (
                "openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export")
            fixture = root / archived
            amendment = fixture / "amendment.md"
            self.assertTrue(amendment.is_file(),
                            "real amendment fixture is missing from copy")
            facts = show_facts(root)
            text = amendment.read_text(encoding="utf-8")
            missing_lines: list[str] = []
            if not docs_gate._has_structured_fact_line(
                    text, "requirements", facts["requirements"]):
                missing_lines.append(
                    f"requirements: **{facts['requirements']}**")
            if not docs_gate._has_structured_fact_line(
                    text, "archived_changes", facts["archived_changes"]):
                missing_lines.append(
                    f"archived changes: **{facts['archived_changes']}**")
            if missing_lines:
                amendment.write_text(
                    text + "\n## Synthetic fixture actuals\n\n"
                    + "\n".join(f"- {line}" for line in missing_lines) + "\n",
                    encoding="utf-8")
            stale_after = dict(facts)
            stale_after["requirements"] = facts["requirements"] - 2
            stale_after["archived_changes"] = facts["archived_changes"] - 1
            write_expected_facts(fixture / "expected-facts.tsv",
                                 facts, stale_after)
            result = run_change_facts(root, archived)
            self.assertEqual(result.returncode, 0,
                             result.stdout + result.stderr)
            self.assertIn(
                "change-facts: ok (archived; amended: requirements, "
                "archived_changes)", result.stdout)

    # @scenario quality/architecture-facts#A drifting document blocks a commit
    def test_precommit_hook_blocks_staged_stale_document(self) -> None:
        with tempfile.TemporaryDirectory():
            root = self.root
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
