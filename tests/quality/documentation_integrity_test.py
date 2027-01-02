#!/usr/bin/env python3
"""Scenario tests for capability quality/documentation-integrity (ADR 0134/0135/0137/0138)."""
from __future__ import annotations
import contextlib, functools, io, re, subprocess, sys, tempfile, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/documentation-integrity"
ARCHIVE = ROOT / "openspec/changes/archive/2026-12-29-retire-nexigen-hub"
DOCS_ARCHIVE = ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity"
FIX_ARCHIVE = ROOT / "openspec/changes/archive/2026-12-29-fix-record-integrity-closeout"
LEDGER = ROOT / "quality/archive-fact-corrections.tsv"
sys.path.insert(0, str(CMAKE))
import archive_fact_corrections as corrections  # noqa: E402
import check_architecture_docs as docs_gate  # noqa: E402
import record_archive_fact_corrections as closeout  # noqa: E402
BEFORE = {
    "modules": 19, "headers_total": 548, "headers_public": 494,
    "headers_detail": 54, "source_cpp": 283, "cli_tools": 23,
    "capabilities": 250, "requirements": 1942, "scenarios": 5956,
    "adrs": 131, "archived_changes": 423,
}
AFTER = {
    "modules": 18, "headers_total": 534, "headers_public": 480,
    "headers_detail": 54, "source_cpp": 274, "cli_tools": 22,
    "capabilities": 247, "requirements": 1903, "scenarios": 5840,
    "adrs": 132, "archived_changes": 424,
}
DOCS_BEFORE = {
    "modules": 18, "headers_total": 534, "headers_public": 480,
    "headers_detail": 54, "source_cpp": 274, "cli_tools": 22,
    "capabilities": 247, "requirements": 1903, "scenarios": 5840,
    "adrs": 132, "archived_changes": 424,
}
DOCS_AFTER = {
    "modules": 18, "headers_total": 534, "headers_public": 480,
    "headers_detail": 54, "source_cpp": 274, "cli_tools": 22,
    "capabilities": 248, "requirements": 1908, "scenarios": 5860,
    "adrs": 133, "archived_changes": 425,
}
BASELINES = ((ARCHIVE, BEFORE, AFTER), (DOCS_ARCHIVE, DOCS_BEFORE, DOCS_AFTER))
HEADER = "# fact\tbefore\tafter"
def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")
def write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
def _spawn(relative: str, *args: str, root: Path | None) -> subprocess.CompletedProcess[str]:
    command = [sys.executable, str(ROOT / relative)] + (["--root", str(root)] if root is not None else [])
    return subprocess.run(command + list(args), cwd=ROOT, capture_output=True, text=True, timeout=240)
@functools.lru_cache(maxsize=None)
def _run_repo(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]: return _spawn(relative, *args, root=root)
def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    target = root if root is not None else (args[args.index("--root") + 1] if "--root" in args else ROOT)
    return _run_repo(relative, *args, root=root) if Path(target).resolve() == ROOT.resolve() else _spawn(relative, *args, root=root)
def gate(script: str, *args: str) -> str:
    result = run(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, f"{script}:\n{result.stdout}{result.stderr}"
    return result.stdout + result.stderr
def facts() -> dict[str, str]:
    return dict(line.split(": ", 1) for line in gate("check_architecture_docs.py", "--show-facts").splitlines() if ": " in line)
def archived() -> bool: return FIX_ARCHIVE.is_dir()
def validate_forms() -> list[tuple[str, ...]]:
    forms: list[tuple[str, ...]] = [("--specs", "--strict"), ("--archived", "--strict")]
    for slug in ("docs-record-integrity", "fix-record-integrity-closeout"):
        if (ROOT / f"openspec/changes/{slug}").is_dir():
            forms.insert(0, (slug, "--strict"))
    return forms
def table_rows(relative: str) -> list[list[str]]:
    return [line.split("\t") for line in read(relative).splitlines()
            if line and not line.startswith("#")]
def baseline_errors(path: Path, before: dict[str, int], after: dict[str, int]) -> list[str]:
    parsed, errors = docs_gate.parse_expected_facts(
        path.read_text(encoding="utf-8"), source=str(path))
    if errors:
        return errors
    problems: list[str] = []
    for key in corrections.FACT_ORDER:
        actual_before, actual_after = parsed[key]
        if actual_before != before[key]:
            problems.append(f"{path}: {key}: before {actual_before}, expected {before[key]}")
        if actual_after != after[key]:
            problems.append(f"{path}: {key}: after {actual_after}, expected {after[key]}")
    return problems
def make_repo(root: Path, stale_after: bool = True) -> dict[str, int]:
    write(root / "cmake" / "layering.tsv",
          "# module\trank\tnote\ncore\t0\tvocabulary\n")
    write(root / "include/nexigen/core/a.hpp", "#pragma once\n")
    write(root / "src/core/a.cpp", "")
    write(root / "tools/nexigen-alpha/note.txt", "tool\n")
    write(root / "openspec/specs/q/c/spec.md",
          "# C\n\n## Purpose\n\nSynthetic capability.\n\n"
          "### Requirement: R\n\n#### Scenario: S\n")
    write(root / "docs/adr/README.md", "# ADRs\n")
    write(root / "docs/adr/0001-test.md", "# ADR\n")
    (root / "openspec/changes/active-one").mkdir(parents=True)
    archived_dir = root / "openspec/changes/archive/2026-12-19-archived-one"
    archived_dir.mkdir(parents=True)
    facts_values, errors = docs_gate.collect_facts(root)
    assert not errors, errors
    after = dict(facts_values)
    if stale_after:
        after["requirements"] = max(0, after["requirements"] - 1)
    lines = [HEADER] + [f"{key}\t{facts_values[key]}\t{after[key]}"
                        for key in corrections.FACT_ORDER]
    write(archived_dir / "expected-facts.tsv", "\n".join(lines) + "\n")
    return facts_values
class DocumentationIntegrityTest(unittest.TestCase):
    # @scenario quality/documentation-integrity#Retire-nexigen-hub archived baseline matches pre-change facts
    def test_archived_baseline_matches_pre_change_facts(self) -> None:
        for archive, before, after in BASELINES:
            path = archive / "expected-facts.tsv"
            parsed, errors = docs_gate.parse_expected_facts(
                path.read_text(encoding="utf-8"), source=str(path))
            self.assertEqual(errors, [], path)
            self.assertEqual({key: parsed[key][0] for key in corrections.FACT_ORDER}, before)
            self.assertEqual({key: parsed[key][1] for key in corrections.FACT_ORDER}, after)
    # @scenario quality/documentation-integrity#Archived facts gate remains green after baseline repair
    def test_archived_facts_gate_green_after_repair(self) -> None:
        gate("check_architecture_docs.py")
        for archive in (ARCHIVE, DOCS_ARCHIVE):
            result = run("cmake/check_architecture_docs.py", "--root", str(ROOT),
                         "--check-change-facts", str(archive.relative_to(ROOT)))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("change-facts: ok (archived;", result.stdout)
            self.assertNotIn("mismatch", result.stdout)
    # @scenario quality/documentation-integrity#Baseline guard rejects post-change rewrites
    def test_baseline_guard_rejects_post_change_rewrites(self) -> None:
        for archive, before, after in BASELINES:
            self.assertEqual(baseline_errors(archive / "expected-facts.tsv", before, after), [])
            with tempfile.TemporaryDirectory() as temporary:
                path = Path(temporary) / "expected-facts.tsv"
                lines = [HEADER] + [
                    f"{key}\t{after[key]}\t{after[key]}" for key in corrections.FACT_ORDER]
                write(path, "\n".join(lines) + "\n")
                errors = baseline_errors(path, before, after)
                changed = next(key for key in corrections.FACT_ORDER
                               if before[key] != after[key])
                self.assertTrue(any(f"{changed}: before {after[changed]}, expected "
                                    f"{before[changed]}" in error for error in errors), errors)
                self.assertTrue(all(str(path) in error for error in errors), errors)
    # @scenario quality/documentation-integrity#Other historical archives stay frozen
    def test_other_historical_archives_stay_frozen(self) -> None:
        result = subprocess.run(
            ["git", "-C", str(ROOT), "diff", "--name-only", "--diff-filter=M",
             "b2fba659", "--", "openspec/changes/archive"],
            capture_output=True, text=True, timeout=60)
        if result.returncode != 0:
            self.skipTest("git baseline unavailable")
        changed = [line for line in result.stdout.splitlines() if line.strip()]
        self.assertEqual(changed, [
            "openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv"])
        for adr in ("0134-documentation-record-integrity.md",
                    "0135-repair-record-integrity-closeout.md"):
            self.assertTrue((ROOT / "docs/adr" / adr).is_file())
    # @scenario quality/documentation-integrity#Ledger drops preflight rows and retains final snapshots
    def test_ledger_drops_preflight_rows_and_retains_final_snapshots(self) -> None:
        rows = table_rows("quality/archive-fact-corrections.tsv")
        docs_rows = [row for row in rows if row[3] == "docs-record-integrity"]
        fix_rows = [row for row in rows if row[3] == "fix-record-integrity-closeout"]
        hub_rows = [row for row in rows if row[3] == "retire-nexigen-hub"]
        seam_rows = [row for row in rows if row[3] == "com-transport-backend-seam"]
        refresh_rows = [row for row in rows if row[3] == "refresh-release-bar-evidence"]
        triage_rows = [row for row in rows if row[3] == "test-cycle-budget-triage"]
        self.assertEqual((len(docs_rows), len(fix_rows), len(hub_rows), len(triage_rows)), (93, 94, 92, 97))
        self.assertEqual((len(seam_rows), len(refresh_rows), len(rows)), (95, 96, 3572))
        self.assertTrue(all(row[5:16] == ["18", "534", "480", "54", "276", "22", "249", "1913", "5880", "137", "429"] for row in triage_rows))
        self.assertFalse(any("preflight" in row[3] for row in rows))
        expected = [str(AFTER[key]) for key in corrections.FACT_ORDER]
        for row in hub_rows:
            self.assertEqual(row[5:16], expected)
        docs_final = [str(DOCS_AFTER[key]) for key in corrections.FACT_ORDER]
        for row in docs_rows:
            self.assertEqual(row[5:16], docs_final)
        final = ["18", "534", "480", "54", "274", "22", "248", "1908",
                 "5860", "134", "426"]
        for row in fix_rows:
            self.assertEqual(row[5:16], final)
        current = ["18", "534", "480", "54", "276", "22", "249", "1913",
                   "5880", "135", "427"]
        for row in seam_rows:
            self.assertEqual(row[5:16], current)
        refresh = ["18", "534", "480", "54", "276", "22", "249", "1913",
                   "5880", "136", "428"]
        for row in refresh_rows:
            self.assertEqual(row[5:16], refresh)
        for successor in {row[3] for row in rows}:
            self.assertTrue(corrections.successor_resolves(ROOT, successor), successor)
        parsed, errors = corrections.load_corrections(ROOT)
        self.assertEqual(errors, [])
        self.assertEqual(len(parsed), len(rows))
    # @scenario quality/documentation-integrity#Unknown or preflight successor fails closed
    def test_unknown_or_preflight_successor_fails_closed(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            values = make_repo(root, stale_after=True)
            header = (corrections.CORRECTIONS_VERSION_HEADER + "\n"
                      + corrections.CORRECTIONS_HEADER + "\n")
            for successor in ("missing-closeout", "retire-nexigen-hub-preflight"):
                row = corrections.correction_row(
                    "2026-12-19-archived-one", "2026-12-28", successor, "bad", values)
                _, errors = corrections.parse_corrections(root, header + row + "\n")
                self.assertTrue(any(
                    "quality/archive-fact-corrections.tsv:3:" in error
                    and successor in error for error in errors), errors)
                write(root / corrections.CORRECTIONS_PATH, header + row + "\n")
                result = run("cmake/check_architecture_docs.py", "--root", str(root),
                             "--check-change-facts",
                             "openspec/changes/archive/2026-12-19-archived-one")
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(corrections.CORRECTIONS_PATH, result.stdout)
                self.assertIn(":3:", result.stdout)
                self.assertIn(successor, result.stdout)
            for successor in ("active-one", "archived-one", "2026-12-19-archived-one"):
                row = corrections.correction_row(
                    "2026-12-19-archived-one", "2026-12-28", successor, "ok", values)
                rows, errors = corrections.parse_corrections(root, header + row + "\n")
                self.assertEqual(errors, [], successor)
                self.assertEqual(rows[0]["successor"], successor)
    # @scenario quality/documentation-integrity#Append-only history and latest-row precedence stay intact
    def test_append_only_history_and_latest_row_precedence(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            values = make_repo(root, stale_after=True)
            header = (corrections.CORRECTIONS_VERSION_HEADER + "\n"
                      + corrections.CORRECTIONS_HEADER + "\n")
            good = corrections.correction_row(
                "2026-12-19-archived-one", "2026-12-28", "active-one", "fix", values)
            rows, errors = corrections.parse_corrections(root, header + good + "\n")
            self.assertEqual(errors, [])
            write(root / corrections.CORRECTIONS_PATH, header + good + "\n")
            self.assertEqual(docs_gate.check_archived_changes(root, values), [])
            _, errors = corrections.parse_corrections(root, header + good + "\n" + good + "\n")
            self.assertTrue(any("duplicate" in error for error in errors), errors)
            wrong_values = dict(values)
            wrong_values["requirements"] = values["requirements"] + 5
            stale = corrections.correction_row(
                "2026-12-19-archived-one", "2026-12-27", "active-one", "stale", wrong_values)
            older = corrections.correction_row(
                "2026-12-19-archived-one", "2026-12-26", "active-one", "old", values)
            write(root / corrections.CORRECTIONS_PATH, header + older + "\n" + stale + "\n")
            errors = docs_gate.check_archived_changes(root, values)
            self.assertTrue(any("stale latest ledger row" in error for error in errors))
            write(root / corrections.CORRECTIONS_PATH, header + stale + "\n" + good + "\n")
            self.assertEqual(docs_gate.check_archived_changes(root, values), [])
            self.assertEqual(rows[0]["archive"], "2026-12-19-archived-one")
    # @scenario quality/documentation-integrity#Check and write helpers share successor validation
    def test_check_and_write_helpers_share_successor_validation(self) -> None:
        for script in ("cmake/archive_fact_corrections.py",
                       "cmake/record_archive_fact_corrections.py"):
            result = run(script, "--self-test")
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("self-test: ok", result.stdout)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for successor in ("missing-closeout", "retire-nexigen-hub-preflight"):
                stderr = io.StringIO()
                with contextlib.redirect_stderr(stderr):
                    code = closeout.main([
                        "--root", str(root), "--write", "--successor", successor,
                        "--date", "2026-12-28"])
                self.assertEqual(code, 2)
                self.assertIn("unknown successor", stderr.getvalue())
                self.assertIn(successor, stderr.getvalue())
                self.assertFalse((root / corrections.CORRECTIONS_PATH).exists())
    # @scenario quality/documentation-integrity#TODO residual risk matches current test-cycle evidence
    def test_todo_residual_risk_matches_current_test_cycle(self) -> None:
        todo = read("TODO.md"); section = todo.split("## Остаточные риски", 1)[1].split("\n## ", 1)[0]
        tokens = ("ADR 0133", "ADR 0137", "ADR 0138", "48 headers", "`debug-com` 234/270", "`release-com` 227/262", "`tsan-com` 268/309", "`asan-com` 271/312", "`coverage-com` 396.13/456", "1 249 s", "10/10 `within`")
        for token in tokens:
            self.assertIn(token, section)
        stale_values = ("5 из 10", "1307 s", "247/166", "397.15/327", "1213 s", "270/166", "374/203", "402.83/327", "229/166", "260/203", "267/195", "384.27/327")
        for stale in stale_values:
            self.assertNotIn(stale, todo)
        result = run("cmake/report_test_cycle.py", "--root", str(ROOT)); self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
    # @scenario quality/documentation-integrity#Traceability risk reasons and notes use 480/534
    def test_traceability_risk_reasons_and_notes_use_480_534(self) -> None:
        risk = {row[0]: row for row in table_rows("quality/traceability-risk.tsv")}
        for capability in ("quality/public-surface-compression",
                           "quality/public-surface-retirement",
                           "quality/public-surface-exception-closure"):
            self.assertIn("480 public / 534 total", risk[capability][3], capability)
        trace = {row[0]: row for row in table_rows("quality/traceability.tsv")}
        self.assertIn("at-most-480", trace["quality/public-surface"][2])
        for text in (read("quality/traceability-risk.tsv"),
                     read("quality/traceability.tsv")):
            self.assertNotIn("at-most-494", text)
            self.assertNotIn("494 public", text)
            self.assertNotIn("548 total", text)
            self.assertNotRegex(text, r"(?<!\d)494(?!\d)")
    # @scenario quality/documentation-integrity#Active prose truth gates stay green
    def test_active_prose_truth_gates_stay_green(self) -> None:
        for script, args in (("cmake/check_docs_links.py", ()),
                             ("cmake/check_quality_gates_docs.py", ()),
                             ("tests/quality/spec_consistency_test.py", ()),
                             ("tests/quality/quick_architecture_hygiene_test.py",
                              ("QuickArchitectureHygieneTest."
                               "test_facts_and_docs_reflect_hygiene_change",))):
            result = run(script, *args, **({"root": ROOT} if script.startswith("cmake/") else {}))
            self.assertEqual(result.returncode, 0, f"{script}: {result.stdout}{result.stderr}")
        observed = facts()
        self.assertEqual((observed["modules"], observed["headers_total"],
                          observed["headers_public"]), ("18", "534", "480"))
        for relative in ("TODO.md", "quality/traceability-risk.tsv",
                         "quality/traceability.tsv"):
            text = read(relative)
            for stale in ("9 из 10", "1652 s", "at-most-494", "494 public / 548 total"):
                self.assertNotIn(stale, text, relative)
    # @scenario quality/documentation-integrity#Risk/traceability floors and rows remain unchanged
    def test_risk_traceability_floors_and_rows_remain_unchanged(self) -> None:
        trace = table_rows("quality/traceability.tsv")
        risk = table_rows("quality/traceability-risk.tsv")
        self.assertEqual(len(trace), 253)
        self.assertEqual(len(risk), 253)
        self.assertEqual(len(table_rows("quality/ratchet.tsv")), 68)
        self.assertFalse(any(row[0].startswith("hub/") for row in trace))
        self.assertFalse(any(row[0].startswith("hub/") for row in risk))
        self.assertIn("253 capabilities bound", gate("check_traceability.py"))
        self.assertIn("5468 bound scenario(s)", gate("gen_scenario_map.py", "--check"))
        self.assertIn("68 gates accepted; 253 risk floors accepted",
                      gate("check_ratchet.py"))
    # @scenario quality/documentation-integrity#ADR 0134 records repair cleanup rule and alternatives
    def test_adr_0134_records_repair_cleanup_rule_and_alternatives(self) -> None:
        adr = read("docs/adr/0134-documentation-record-integrity.md")
        for token in ("**Status:** Accepted", "**Date:** 2026-12-29", "676b5ea0",
                      "19/548/494/54/283/23/250/1942/5956/131/423",
                      "18/534/480/54/274/22/247/1903/5840/132/424",
                      "894 → 802", "92", "successor", "480 public / 534 total",
                      "1213 s", "Rejected alternatives", "Leave the archived baseline mutated",
                      "Keep the 92 preflight ledger rows", "Rewrite archive history broadly",
                      "weaken the archived check", "Verification",
                      "scripts/run-test-matrix.sh -j 64"):
            self.assertIn(token, adr, token)
        self.assertIn("0134-documentation-record-integrity.md", read("docs/adr/README.md"))
        repair = read("docs/adr/0135-repair-record-integrity-closeout.md")
        for token in ("**Status:** Accepted", "**Date:** 2026-12-29",
                      "18/534/480/54/274/22/247/1903/5840/132/424",
                      "18/534/480/54/274/22/248/1908/5860/133/425",
                      "--diff-filter=M", "b2fba659", "989", "134", "426",
                      "Rejected alternatives", "Verification", "1211 s",
                      "382.88/327",
                      "graphify update .", "scripts/run-test-matrix.sh -j 64"):
            self.assertIn(token, repair, token)
        self.assertIn("0135-repair-record-integrity-closeout.md", read("docs/adr/README.md"))
        triage = read("docs/adr/0138-test-cycle-budget-triage.md")
        self.assertTrue(all(t in triage for t in ("**Status:** Accepted", "**Date:** 2026-12-30", "1 249 s", "PROCESSOR_AFFINITY TRUE", "PROCESSORS 64", "0138-test-cycle-budget-triage.md", "Rejected alternatives", "Verification")))
        self.assertIn("0138-test-cycle-budget-triage.md", read("docs/adr/README.md"))
    # @scenario quality/documentation-integrity#Specs and active docs record the new record policy
    def test_specs_and_active_docs_record_new_record_policy(self) -> None:
        for args in validate_forms():
            result = subprocess.run(["openspec", "validate", *args], cwd=ROOT,
                                    capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("ok", gate("check_architecture_docs.py"))
        self.assertIn("ok", gate("check_docs_links.py"))
        self.assertIn("ok", gate("check_quality_gates_docs.py"))
        tooling = " ".join(
            read("openspec/specs/quality/tooling-closeout-efficiency/spec.md").split())
        for token in ("resolve to an active change directory or archived change name/suffix",
                      "unknown/preflight", "ADR 0134 baseline repair"):
            self.assertIn(token, tooling, token)
        quality_gates = read("docs/agents/quality-gates.md")
        for token in ("802", "successor", "ADR 0134", "ADR 0135", "989",
                      "retire-nexigen-hub-preflight"):
            self.assertIn(token, quality_gates, token)
        for relative in ("AGENTS.md", "openspec/config.yaml", "README.md",
                         "CHANGELOG.md", "GLOSSARY.md", "GLOSSARY_RUS.md"):
            self.assertIn("0134", read(relative), relative)
            self.assertIn("0135", read(relative), relative)
    # @scenario quality/documentation-integrity#Documentation-integrity test binds all twenty scenarios
    def test_documentation_integrity_test_binds_twenty_scenarios(self) -> None:
        path = Path(__file__)
        text = path.read_text(encoding="utf-8")
        self.assertLessEqual(len(text.splitlines()), 500)
        annotations = re.findall(
            rf"@scenario {re.escape(CAPABILITY)}#(.+?)\s*$", text, re.M)
        self.assertEqual(len(annotations), 20)
        self.assertEqual(len(set(annotations)), 20)
        spec = read(f"openspec/specs/{CAPABILITY}/spec.md")
        headings = re.findall(r"^#### Scenario:\s*(.+?)\s*$", spec, re.M)
        self.assertEqual(len(headings), 20)
        self.assertEqual(set(annotations), set(headings))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_documentation_integrity_test"), 4)
        self.assertIn("tests/quality/documentation_integrity_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
    # @scenario quality/documentation-integrity#Traceability and risk rows bind the new capability
    def test_traceability_and_risk_rows_bind_new_capability(self) -> None:
        trace = next((row for row in table_rows("quality/traceability.tsv")
                      if row[0] == CAPABILITY), None)
        self.assertIsNotNone(trace)
        self.assertIn("nexigen_documentation_integrity_test", trace[1])
        risk = next((row for row in table_rows("quality/traceability-risk.tsv")
                     if row[0] == CAPABILITY), None)
        self.assertIsNotNone(risk)
        self.assertEqual(risk[1:3], ["standard", "100.0"])
        self.assertIn("20/20", risk[3])
        self.assertTrue(all(v in risk[3] and v in trace[2] for v in ("3 572", "ADR 0135", "ADR 0136", "ADR 0137", "ADR 0138", "ADR 0139", "ADR 0140", "ADR 0141", "ADR 0142", "ADR 0143", "ADR 0144", "ADR 0145", "ADR 0146", "ADR 0147")))
        mapped = [row for row in table_rows("quality/scenario-map.tsv") if row[0] == CAPABILITY]
        self.assertEqual(len(mapped), 20)
        self.assertIn("253 capabilities bound", gate("check_traceability.py"))
        self.assertIn("5468 bound scenario(s)", gate("gen_scenario_map.py", "--check"))
        self.assertIn("68 gates accepted; 253 risk floors accepted",
                      gate("check_ratchet.py"))
        risk_rows = table_rows("quality/traceability-risk.tsv")
        tiers = {tier: sum(1 for row in risk_rows if row[1] == tier)
                 for tier in ("critical", "standard", "low")}
        self.assertEqual(tiers, {"critical": 103, "standard": 100, "low": 50})
    # @scenario quality/documentation-integrity#Static and targeted verification passes
    def test_static_and_targeted_verification_passes(self) -> None:
        for script, args in (("check_architecture_docs.py", ()),
                             ("check_docs_links.py", ()),
                             ("check_quality_gates_docs.py", ()),
                             ("check_traceability.py", ()),
                             ("check_ratchet.py", ()),
                             ("gen_scenario_map.py", ("--check",))):
            gate(script, *args)
        for args in validate_forms():
            valid = subprocess.run(["openspec", "validate", *args], cwd=ROOT,
                                   capture_output=True, text=True, timeout=120)
            self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
        for script in ("cmake/archive_fact_corrections.py",
                       "cmake/record_archive_fact_corrections.py"):
            selftest = run(script, "--self-test")
            self.assertEqual(selftest.returncode, 0, selftest.stdout + selftest.stderr)
        self.assertIn("quality_gate_runner.py",
                      read("scripts/run-quality-gates.sh"))
        self.assertTrue((ROOT / "tests/quality/documentation_integrity_test.py").is_file())
        self.assertTrue((ROOT / "tests/quality/retire_nexigen_hub_test.py").is_file())
    # @scenario quality/documentation-integrity#Debug Release TSan and ASan matrix passes
    def test_debug_release_tsan_asan_matrix_passes(self) -> None:
        matrix = table_rows("quality/test-matrix.tsv")
        self.assertEqual(len(matrix), 8)
        self.assertEqual({row[0] for row in matrix},
                         {"debug-nocom", "debug-com", "release-nocom", "release-com",
                          "tsan-nocom", "tsan-com", "asan-nocom", "asan-com"})
        runner = read("scripts/run-test-matrix.sh") + read("cmake/run_test_matrix.py")
        for token in ("-j 64", "sequential", "test-matrix-summary.tsv", "build-matrix"):
            self.assertIn(token, runner)
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com"):
            self.assertIn(token, validate)
        self.assertIn("Debug", read("quality/test-matrix.tsv"))
        self.assertIn("Release", read("quality/test-matrix.tsv"))
        self.assertIn("TSAN", read("quality/test-matrix.tsv"))
        self.assertIn("ASAN", read("quality/test-matrix.tsv"))
    # @scenario quality/documentation-integrity#Coverage and quality floors remain intact
    def test_coverage_and_quality_floors_remain_intact(self) -> None:
        for script, args in (("check_ratchet.py", ("--self-test",)),
                             ("check_ratchet.py", ()),
                             ("gen_scenario_map.py", ("--check",)),
                             ("check_quality_gates_docs.py", ())):
            gate(script, *args)
        self.assertEqual(len(table_rows("quality/ratchet.tsv")), 68)
        observed = facts()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "276", "cli_tools": "22",
            "capabilities": "253", "requirements": "1940", "scenarios": "5975",
            "adrs": "146", "archived_changes": "442",
        }
        self.assertEqual(observed, expected)
    # @scenario quality/documentation-integrity#Single-pass ledger closeout leaves clean tree
    def test_single_pass_ledger_closeout_leaves_clean_tree(self) -> None:
        ledger_text = read("quality/archive-fact-corrections.tsv")
        self.assertTrue(ledger_text.startswith(
            corrections.CORRECTIONS_VERSION_HEADER + "\n" + corrections.CORRECTIONS_HEADER + "\n"))
        rows = table_rows("quality/archive-fact-corrections.tsv")
        self.assertFalse(any("preflight" in row[3] for row in rows))
        for row in rows:
            self.assertTrue(corrections.successor_resolves(ROOT, row[3]), row[3])
        docs_rows = [row for row in rows if row[3] == "docs-record-integrity"]
        fix_rows = [row for row in rows if row[3] == "fix-record-integrity-closeout"]
        seam_rows = [row for row in rows if row[3] == "com-transport-backend-seam"]
        refresh_rows = [row for row in rows if row[3] == "refresh-release-bar-evidence"]
        triage_rows = [row for row in rows if row[3] == "test-cycle-budget-triage"]
        self.assertEqual((len(docs_rows), len(rows), len(fix_rows)), (93, 3572, 94))
        self.assertEqual((len(seam_rows), len(refresh_rows), len(triage_rows)), (95, 96, 97))
        final = ["18", "534", "480", "54", "274", "22", "248", "1908",
                 "5860", "134", "426"]
        for row in fix_rows:
            self.assertEqual(row[5:16], final)
        current = ["18", "534", "480", "54", "276", "22", "249", "1913",
                   "5880", "135", "427"]
        for row in seam_rows:
            self.assertEqual(row[5:16], current)
        refresh = ["18", "534", "480", "54", "276", "22", "249", "1913",
                   "5880", "136", "428"]
        for row in refresh_rows:
            self.assertEqual(row[5:16], refresh)
        self.assertTrue(all(row[5:16] == ["18", "534", "480", "54", "276", "22", "249", "1913", "5880", "137", "429"] for row in triage_rows))
        archived_tasks = ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity/tasks.md"
        self.assertIn("graphify update .", read(
            "docs/adr/0134-documentation-record-integrity.md") +
            (archived_tasks.read_text(encoding="utf-8") if archived_tasks.is_file()
             else read("openspec/changes/docs-record-integrity/tasks.md")) +
            read("docs/adr/0135-repair-record-integrity-closeout.md"))
if __name__ == "__main__":
    unittest.main()
