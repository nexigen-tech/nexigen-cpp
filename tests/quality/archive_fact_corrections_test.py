#!/usr/bin/env python3
"""Scenario tests for the archive-fact corrections ledger and closeout helper.

Covers ledger schema/matching/fail-closed behavior, the deterministic closeout
helper and the closeout records/verification of capability
`quality/tooling-closeout-efficiency` (ADR 0127).
"""

from __future__ import annotations

import ast
import contextlib
import io
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
sys.path.insert(0, str(CMAKE))
import archive_fact_corrections as ledger  # noqa: E402
import check_architecture_docs as docs_gate  # noqa: E402
import record_archive_fact_corrections as closeout  # noqa: E402

CAPABILITY = "quality/tooling-closeout-efficiency"
ARCHIVE_ONE = "2026-12-19-archived-one"
ARCHIVE_TWO = "2026-12-20-archived-two"
LEDGER_HEADER = (
    ledger.CORRECTIONS_VERSION_HEADER + "\n" + ledger.CORRECTIONS_HEADER + "\n")
EXPECTED_FACTS_HEADER = "# fact\tbefore\tafter"


def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def facts_document(facts: dict[str, int], after: dict[str, int] | None = None
                   ) -> str:
    lines = [EXPECTED_FACTS_HEADER]
    for key in ledger.FACT_ORDER:
        target = facts if after is None else after
        lines.append(f"{key}\t{facts[key]}\t{target[key]}")
    return "\n".join(lines) + "\n"


def make_repo(root: Path, stale: tuple[str, ...] = (ARCHIVE_ONE,)) -> dict[str, int]:
    write(root / "cmake" / "layering.tsv",
          "# module\trank\tnote\ncore\t0\tvocabulary\n")
    write(root / "include" / "nexigen" / "core" / "a.hpp", "#pragma once\n")
    write(root / "src" / "core" / "a.cpp", "")
    write(root / "tools" / "nexigen-alpha" / "note.txt", "tool\n")
    write(root / "openspec" / "specs" / "q" / "c" / "spec.md",
          "# C\n\n## Purpose\n\nSynthetic capability for ledger tests.\n\n"
          "### Requirement: R\n\n#### Scenario: S\n")
    write(root / "docs" / "adr" / "0001-test.md", "# ADR 0001\n")
    write(root / "docs" / "adr" / "README.md", "# ADRs\n")
    for archive in (ARCHIVE_ONE, ARCHIVE_TWO):
        base = root / "openspec" / "changes" / "archive" / archive
        write(base / ".openspec.yaml", "schema: spec-driven\n")
        write(base / "proposal.md", "See `amendment.md` for details.\n")
        write(base / "design.md", "Design.\n")
        write(base / "tasks.md", "- [x] done\n")
        write(base / "amendment.md", "# Amendment\n\nDate: 2026-12-19\n"
              "Status: accepted\n\nlegacy stale amendment prose\n")
    write(root / "openspec" / "changes" / "active-closeout" / ".openspec.yaml",
          "schema: spec-driven\n")
    facts, errors = docs_gate.collect_facts(root)
    assert not errors, errors
    stale_after = dict(facts)
    stale_after["requirements"] = max(0, facts["requirements"] - 1)
    stale_after["scenarios"] = max(0, facts["scenarios"] - 1)
    for archive in (ARCHIVE_ONE, ARCHIVE_TWO):
        after = stale_after if archive in stale else facts
        write(root / "openspec" / "changes" / "archive" / archive /
              "expected-facts.tsv", facts_document(facts, after))
    return facts


def read_ledger(root: Path) -> str:
    path = root / ledger.CORRECTIONS_PATH
    return path.read_text(encoding="utf-8") if path.is_file() else ""


def run_closeout(root: Path, *args: str) -> tuple[int, str, str]:
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = closeout.main(["--root", str(root), *args])
    return code, out.getvalue(), err.getvalue()


def archive_snapshot(root: Path) -> dict[str, bytes]:
    base = root / "openspec" / "changes" / "archive"
    return {path.relative_to(root).as_posix(): path.read_bytes()
            for path in sorted(base.rglob("*")) if path.is_file()}


class ArchiveFactCorrectionsTest(unittest.TestCase):
    def test_corrections_ledger_schema_is_strict(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Corrections ledger schema is strict
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root)
            row = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-28", "active-closeout",
                "successor closeout", facts)
            rows, errors = ledger.parse_corrections(
                root, LEDGER_HEADER + row + "\n")
            self.assertEqual(errors, [])
            self.assertEqual(len(rows), 1)
            self.assertEqual(rows[0]["archive"], ARCHIVE_ONE)
            self.assertEqual(rows[0]["facts"], facts)
            self.assertEqual(len(ledger.COLUMNS), 16)
            self.assertEqual(ledger.CORRECTIONS_HEADER.split("\t")[0],
                             "# archive")
            self.assertIn(ledger.CORRECTIONS_PATH,
                          ledger.CORRECTIONS_PATH)
            bad_cases = [
                ("version", "x\n" + ledger.CORRECTIONS_HEADER + "\n",
                 "expected version header"),
                ("header", ledger.CORRECTIONS_VERSION_HEADER + "\nbad\n",
                 "expected 16-column header"),
            ]
            for _name, text, needle in bad_cases:
                _, errs = ledger.parse_corrections(root, text)
                self.assertTrue(any(needle in e for e in errs), errs)
            cells = row.split("\t")
            mutations = [
                (0, "not-an-archive", "cell 1"),
                (0, "2026-12-01-missing", "unknown archive"),
                (1, "2026-13-40", "cell 2"),
                (2, "rejected", "cell 3"),
                (3, "bad slug/", "cell 4"),
                (3, "missing-closeout", "unknown successor 'missing-closeout'"),
                (3, "retire-nexigen-hub-preflight",
                 "unknown successor 'retire-nexigen-hub-preflight'"),
                (4, "", "cell 5"),
                (5, "-1", "cell 6"),
                (5, "abc", "cell 6"),
            ]
            for index, value, needle in mutations:
                broken = list(cells)
                broken[index] = value
                _, errs = ledger.parse_corrections(
                    root, LEDGER_HEADER + "\t".join(broken) + "\n")
                self.assertTrue(
                    any(needle in error for error in errs), (needle, errs))
                if needle.startswith("unknown successor"):
                    self.assertIn(f"{ledger.CORRECTIONS_PATH}:3:", errs[0])
            for successor in ("archived-one", ARCHIVE_TWO):
                archived_row = ledger.correction_row(
                    ARCHIVE_ONE, "2026-12-28", successor, "archived suffix",
                    facts)
                _, errs = ledger.parse_corrections(
                    root, LEDGER_HEADER + archived_row + "\n")
                self.assertEqual(errs, [], successor)
            third = ledger.correction_row(
                ARCHIVE_TWO, "2026-12-28", "active-closeout", "r", facts)
            _, errs = ledger.parse_corrections(
                root, LEDGER_HEADER + row + "\n" + row + "\n")
            self.assertTrue(any("duplicate" in e for e in errs))
            rows, errs = ledger.parse_corrections(
                root, LEDGER_HEADER + row + "\n" + third + "\n"
                + row.replace("2026-12-28", "2026-12-27") + "\n")
            self.assertEqual(errs, [])
            self.assertEqual([r["archive"] for r in rows],
                             [ARCHIVE_ONE, ARCHIVE_TWO, ARCHIVE_ONE])
            with self.assertRaises(ValueError):
                ledger.correction_row(
                    ARCHIVE_ONE, "bad", "active-closeout", "r", facts)
            with self.assertRaises(ValueError):
                bad_facts = dict(facts)
                bad_facts["adrs"] = -1
                ledger.correction_row(
                    ARCHIVE_ONE, "2026-12-28", "active-closeout", "r", bad_facts)

    def test_matching_ledger_row_resolves_archived_drift(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Matching ledger row resolves archived drift
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root, stale=(ARCHIVE_ONE, ARCHIVE_TWO))
            write(root / "openspec/changes/archive" / ARCHIVE_TWO / "amendment.md",
                  "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                  f"requirements: {facts['requirements']}\n"
                  f"scenarios: {facts['scenarios']}\n")
            row = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-28", "active-closeout", "closeout", facts)
            write(root / ledger.CORRECTIONS_PATH, LEDGER_HEADER + row + "\n")
            self.assertEqual(docs_gate.check_archived_changes(root, facts), [])
            result = subprocess.run(
                [sys.executable, str(CMAKE / "check_architecture_docs.py"),
                 "--root", str(root), "--check-change-facts",
                 f"openspec/changes/archive/{ARCHIVE_ONE}"],
                capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("corrected by quality/archive-fact-corrections.tsv",
                          result.stdout)
            legacy = subprocess.run(
                [sys.executable, str(CMAKE / "check_architecture_docs.py"),
                 "--root", str(root), "--check-change-facts",
                 f"openspec/changes/archive/{ARCHIVE_TWO}"],
                capture_output=True, text=True, timeout=120)
            self.assertEqual(legacy.returncode, 0, legacy.stdout)
            self.assertIn("amended:", legacy.stdout)

    def test_stale_malformed_or_missing_correction_fails_closed(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Stale malformed or missing correction fails closed
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root)
            errors = docs_gate.check_archived_changes(root, facts)
            text = "\n".join(errors)
            self.assertIn(f"archive/{ARCHIVE_ONE}/expected-facts.tsv", text)
            self.assertIn("expected after", text)
            self.assertIn("amendment.md: missing structured fact line", text)
            self.assertIn(ledger.CORRECTIONS_PATH, text)
            wrong = dict(facts)
            wrong["requirements"] = facts["requirements"] + 5
            naive = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-28", "active-closeout", "wrong", wrong)
            write(root / ledger.CORRECTIONS_PATH, LEDGER_HEADER + naive + "\n")
            errors = docs_gate.check_archived_changes(root, facts)
            self.assertTrue(any("stale latest ledger row" in e for e in errors))
            self.assertTrue(any("expected row value" in e for e in errors))
            older = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-27", "active-closeout", "old", facts)
            write(root / ledger.CORRECTIONS_PATH,
                  LEDGER_HEADER + older + "\n" + naive + "\n")
            errors = docs_gate.check_archived_changes(root, facts)
            self.assertTrue(any("stale latest ledger row" in e for e in errors))
            write(root / ledger.CORRECTIONS_PATH, LEDGER_HEADER + older + "\n")
            self.assertEqual(docs_gate.check_archived_changes(root, facts), [])
            malformed = ledger.CORRECTIONS_VERSION_HEADER + "\nbad\n"
            write(root / ledger.CORRECTIONS_PATH, malformed)
            errors = docs_gate.check_archived_changes(root, facts)
            self.assertTrue(any(ledger.CORRECTIONS_PATH in e for e in errors))
            result = subprocess.run(
                [sys.executable, str(CMAKE / "check_architecture_docs.py"),
                 "--root", str(root), "--write"],
                capture_output=True, text=True, timeout=120)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(ledger.CORRECTIONS_PATH, result.stdout)
            self.assertFalse((root / "docs/architecture.md").exists())

    def test_ledger_corrections_leave_historical_archive_files_unchanged(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Ledger corrections leave historical archive files unchanged
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root, stale=(ARCHIVE_ONE, ARCHIVE_TWO))
            before_ledger = LEDGER_HEADER
            write(root / ledger.CORRECTIONS_PATH, before_ledger)
            before = archive_snapshot(root)
            code, _out, err = run_closeout(
                root, "--write", "--successor", "active-closeout",
                "--date", "2026-12-28")
            self.assertEqual(code, 0, err)
            self.assertEqual(archive_snapshot(root), before)
            after_ledger = read_ledger(root)
            self.assertTrue(after_ledger.startswith(before_ledger))
            rows, errors = ledger.parse_corrections(root, after_ledger)
            self.assertEqual(errors, [])
            self.assertEqual([row["archive"] for row in rows],
                             [ARCHIVE_ONE, ARCHIVE_TWO])
            self.assertEqual(docs_gate.check_archived_changes(root, facts), [])

    def test_check_mode_is_read_only_and_reports_unresolved_drift(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Check mode is read-only and reports unresolved drift
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root)
            write(root / "openspec/changes/archive" / ARCHIVE_TWO / "amendment.md",
                  "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
                  f"requirements: {facts['requirements']}\n"
                  f"scenarios: {facts['scenarios']}\n")
            before_ledger = read_ledger(root)
            before_archive = archive_snapshot(root)
            code, out, err = run_closeout(root)
            self.assertEqual(code, 1, err)
            self.assertIn(ARCHIVE_ONE, out)
            self.assertIn("1 archived", out)
            self.assertIn("--write --successor", out)
            self.assertEqual(read_ledger(root), before_ledger)
            self.assertEqual(archive_snapshot(root), before_archive)
            row = ledger.correction_row(
                ARCHIVE_ONE, "2026-12-28", "active-closeout", "fix", facts)
            write(root / ledger.CORRECTIONS_PATH, LEDGER_HEADER + row + "\n")
            snapshot = read_ledger(root)
            code, out, err = run_closeout(root)
            self.assertEqual(code, 0, err)
            self.assertIn("ok", out)
            self.assertEqual(read_ledger(root), snapshot)
            write(root / ledger.CORRECTIONS_PATH, "bad\n")
            code, _out, err = run_closeout(root)
            self.assertEqual(code, 2)
            self.assertIn(ledger.CORRECTIONS_PATH, err)

    def test_write_mode_appends_one_sorted_row_per_unresolved_archive_and_is_idempotent(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Write mode appends one sorted row per unresolved archive and is idempotent
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root, stale=(ARCHIVE_ONE, ARCHIVE_TWO))
            code, out, err = run_closeout(
                root, "--write", "--successor", "active-closeout",
                "--date", "2026-12-28")
            self.assertEqual(code, 0, err)
            self.assertIn("appended 2 row(s)", out)
            first = read_ledger(root)
            rows, errors = ledger.parse_corrections(root, first)
            self.assertEqual(errors, [])
            self.assertEqual([row["archive"] for row in rows],
                             [ARCHIVE_ONE, ARCHIVE_TWO])
            for row in rows:
                self.assertEqual(row["facts"], facts)
                self.assertEqual(row["date"], "2026-12-28")
                self.assertEqual(row["status"], "accepted")
                self.assertEqual(row["successor"], "active-closeout")
                self.assertIn("active-closeout", row["reason"])
            self.assertEqual(docs_gate.check_archived_changes(root, facts), [])
            code, out, err = run_closeout(
                root, "--write", "--successor", "active-closeout",
                "--date", "2026-12-28")
            self.assertEqual(code, 0, err)
            self.assertIn("appended 0 row(s)", out)
            self.assertEqual(read_ledger(root), first)

    def test_helper_rejects_malformed_metadata_and_ledger_safely(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Helper rejects malformed metadata and ledger safely
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            make_repo(root)
            before = archive_snapshot(root)
            cases = [
                (["--write"], "requires --successor"),
                (["--successor", "active-closeout"],
                 "--successor/--date require --write"),
                (["--write", "--successor", "../bad", "--date", "2026-12-28"],
                 "invalid successor"),
                (["--write", "--successor", "missing", "--date", "2026-12-28"],
                 "unknown successor"),
                (["--write", "--successor", "retire-nexigen-hub-preflight",
                  "--date", "2026-12-28"], "unknown successor"),
                (["--write", "--successor", "active-closeout",
                  "--date", "2026-13-40"], "invalid ISO date"),
            ]
            for args, needle in cases:
                code, _out, err = run_closeout(root, *args)
                self.assertEqual(code, 2, args)
                self.assertIn(needle, err)
                self.assertEqual(read_ledger(root), "")
            for bad_text, needle in [
                ("bad\n", "expected version header"),
                (LEDGER_HEADER + "short\trow\n", "expected 16"),
                (LEDGER_HEADER + "2026-12-01-missing\tdate\taccepted\tslug\tr\t"
                 + "\t".join("0" for _ in ledger.FACT_ORDER) + "\n",
                 "unknown archive"),
                (LEDGER_HEADER + f"{ARCHIVE_ONE}\t2026-12-28\taccepted\tslug\tr\t"
                 + "\t".join("x" for _ in ledger.FACT_ORDER) + "\n",
                 "non-negative integer"),
            ]:
                write(root / ledger.CORRECTIONS_PATH, bad_text)
                snapshot = read_ledger(root)
                code, _out, err = run_closeout(
                    root, "--write", "--successor", "active-closeout",
                    "--date", "2026-12-28")
                self.assertEqual(code, 2, bad_text)
                self.assertIn(needle, err)
                self.assertEqual(read_ledger(root), snapshot)
            self.assertEqual(archive_snapshot(root), before)

    def test_fixture_closeout_edits_one_ledger_and_zero_archived_files(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Fixture closeout edits one ledger and zero archived files
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            facts = make_repo(root, stale=(ARCHIVE_ONE, ARCHIVE_TWO))
            before_files = {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in sorted(root.rglob("*")) if path.is_file()
            }
            code, out, err = run_closeout(
                root, "--write", "--successor", "active-closeout",
                "--date", "2026-12-28")
            self.assertEqual(code, 0, err)
            self.assertIn("appended 2 row(s)", out)
            after_files = {
                path.relative_to(root).as_posix(): path.read_bytes()
                for path in sorted(root.rglob("*")) if path.is_file()
            }
            changed = sorted(
                name for name in set(before_files) | set(after_files)
                if before_files.get(name) != after_files.get(name))
            self.assertEqual(changed, [ledger.CORRECTIONS_PATH])
            self.assertEqual(docs_gate.check_archived_changes(root, facts), [])
            for archive in (ARCHIVE_ONE, ARCHIVE_TWO):
                result = subprocess.run(
                    [sys.executable, str(CMAKE / "check_architecture_docs.py"),
                     "--root", str(root), "--check-change-facts",
                     f"openspec/changes/archive/{archive}"],
                    capture_output=True, text=True, timeout=120)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)



    def test_traceability_facts_and_quality_summary_update_without_lowering_floors(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Traceability facts and quality summary update without lowering floors
        archived = (ROOT / "openspec/changes/archive/2026-12-28-"
                    "streamline-schema-tooling-closeout").is_dir()
        traceability = (ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        row = next((line for line in traceability.splitlines()
                    if line.startswith(CAPABILITY + "\t")), "")
        if archived:
            self.assertTrue(row, "missing tooling traceability row")
            for test_name in (
                    "nexigen_tooling_closeout_efficiency_test",
                    "nexigen_archive_fact_corrections_test",
                    "nexigen_architecture_docs_gate"):
                self.assertIn(test_name, row)
            risk = (ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
            risk_row = next((line for line in risk.splitlines()
                             if line.startswith(CAPABILITY + "\t")), "")
            self.assertTrue(risk_row.startswith(
                f"{CAPABILITY}\tstandard\t100.0\t"), risk_row)
            self.assertIn("20/20", risk_row)
        facts = subprocess.run(
            [sys.executable, str(CMAKE / "check_architecture_docs.py"),
             "--root", str(ROOT), "--show-facts"],
            cwd=ROOT, capture_output=True, text=True, timeout=120)
        self.assertEqual(facts.returncode, 0, facts.stdout)
        values = dict(line.split(": ", 1) for line in facts.stdout.splitlines())
        retired = (ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "274", "cli_tools": "22",
            "capabilities": "248", "requirements": "1908", "scenarios": "5860",
            "adrs": "133", "archived_changes": "425" if retired else "424",
        }
        self.assertEqual(values, expected)
        if archived:
            for script, args in (
                    ("cmake/check_traceability.py", ("--root", str(ROOT))),
                    ("cmake/gen_scenario_map.py", ("--check", "--root", str(ROOT))),
                    ("cmake/check_ratchet.py", ("--root", str(ROOT))),
                    ("cmake/check_quality_gates_docs.py", ("--root", str(ROOT)))):
                result = subprocess.run(
                    [sys.executable, str(ROOT / script), *args],
                    cwd=ROOT, capture_output=True, text=True, timeout=120)
                self.assertEqual(
                    result.returncode, 0, f"{script}: {result.stdout}{result.stderr}")

    def test_final_sequential_verification_passes_with_ledger_closeout(self) -> None:
        # @scenario quality/tooling-closeout-efficiency#Final sequential verification passes with ledger closeout
        counts = {
            name: (ROOT / name).read_text(encoding="utf-8").count(
                f"@scenario {CAPABILITY}#")
            for name in (
                "tests/quality/tooling_closeout_efficiency_test.py",
                "tests/quality/archive_fact_corrections_test.py",
            )
        }
        self.assertEqual(sum(counts.values()), 20)
        validate = (ROOT / "scripts/validate.sh").read_text(encoding="utf-8")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        runner = ROOT / "scripts/run-test-matrix.sh"
        self.assertTrue(runner.is_file())
        matrix = [line for line in (ROOT / "quality/test-matrix.tsv").read_text(
            encoding="utf-8").splitlines() if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)
        cmake = (ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for test_name in ("nexigen_tooling_closeout_efficiency_test",
                          "nexigen_archive_fact_corrections_test",
                          "nexigen_json_schema_compiled_data_ownership_test"):
            self.assertGreaterEqual(cmake.count(test_name), 4)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        self.assertTrue((ROOT / ledger.CORRECTIONS_PATH).is_file())
        header = (ROOT / ledger.CORRECTIONS_PATH).read_text(
            encoding="utf-8").splitlines()[:2]
        self.assertEqual(header, [ledger.CORRECTIONS_VERSION_HEADER,
                                  ledger.CORRECTIONS_HEADER])
        self.assertIn("scripts/run-test-matrix.sh",
                      (ROOT / "AGENTS.md").read_text(encoding="utf-8"))
        for script in ("cmake/archive_fact_corrections.py",
                       "cmake/record_archive_fact_corrections.py",
                       "cmake/json_contract_model.py",
                       "cmake/json_contract_compiler.py",
                       "cmake/json_contract_render.py",
                       "cmake/json_contract_guard.py"):
            self.assertTrue((ROOT / script).is_file(), script)


if __name__ == "__main__":
    unittest.main()
