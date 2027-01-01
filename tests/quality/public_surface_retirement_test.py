#!/usr/bin/env python3
"""Scenario tests for capability quality/public-surface-retirement (ADR 0130).

Covers the folded com event helpers/sequence tracker, the synchro
sync_faults definitions-support demotion, lowered public ceilings, active
specs/docs/tests, negative fixtures and records/closeout verification.
"""

from __future__ import annotations
import functools
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CAPABILITY = "quality/public-surface-retirement"
MARKER = "@" + "scenario"


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def _run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    cmd += list(args)
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=120)
@functools.lru_cache(maxsize=None)
def _run_repo(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return _run(relative, *args, root=ROOT)
def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    if root is not None and Path(root).resolve() == ROOT.resolve():
        return _run_repo(relative, *args)
    return _run(relative, *args, root=root)


def gate(script: str, *args: str) -> str:
    result = run(f"cmake/{script}", *args, root=ROOT)
    assert result.returncode == 0, (
        f"{script} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def headings(path: Path) -> list[str]:
    pattern = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pattern.match(line.strip())) is not None]


def annotations(path: Path) -> list[str]:
    pattern = re.compile(rf"{re.escape(MARKER)} {re.escape(CAPABILITY)}#(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pattern.search(line)) is not None]


def archived() -> bool:
    return (ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file()


class PublicSurfaceRetirementTest(unittest.TestCase):
    # @scenario quality/public-surface-retirement#Old header is removed and declarations move into event header
    def test_old_header_removed_and_declarations_moved(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/com/event_time_source.hpp").exists())
        header = read("include/nexigen/com/event/event_header.hpp")
        self.assertIn("namespace nexigen::com::detail", header)
        self.assertIn("#include <nexigen/com/pubsub/error.hpp>", header)
        for symbol in ("event_now_ns", "make_event_epoch", "next_event_set_id"):
            self.assertIn(symbol, header)
        for relative in (
                "include/nexigen/com/event/event_consumer_set.hpp",
                "include/nexigen/com/event/event_producer.hpp",
                "tests/com/com_failures_test_support.hpp"):
            self.assertNotIn("nexigen/com/event_time_source.hpp", read(relative))
        self.assertIn("#include <nexigen/com/event/event_header.hpp>",
                      read("include/nexigen/com/event/event_consumer_set.hpp"))
        self_relative = Path(__file__).resolve().relative_to(ROOT).as_posix()
        for folder in ("include", "src", "tests", "tools", "examples"):
            for path in (ROOT / folder).rglob("*"):
                if not path.is_file() or path.suffix not in {
                        ".hpp", ".cpp", ".h", ".py", ".sh", ".tsv", ".txt", ".cmake"}:
                    continue
                if path.resolve() == (ROOT / self_relative).resolve():
                    continue
                self.assertNotIn("nexigen/com/event_time_source.hpp",
                                 path.read_text(encoding="utf-8", errors="ignore"), str(path))

    # @scenario quality/public-surface-retirement#Definitions and event behavior stay identical
    def test_definitions_and_behavior_identical(self) -> None:
        source = read("src/com/event_time_source.cpp")
        self.assertIn("#include <nexigen/com/event/event_header.hpp>", source)
        for symbol in ("event_now_ns", "make_event_epoch", "next_event_set_id"):
            self.assertIn(symbol, source)
        self.assertIn("CLOCK_MONOTONIC_RAW", source)
        self.assertNotIn("event_time_source.hpp", read("src/com/CMakeLists.txt"))
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 276)
        self.assertEqual(len(list((ROOT / "include/nexigen/com/event").glob("*.hpp"))), 11)

    # @scenario quality/public-surface-retirement#Event vocabulary and closure budgets stay valid
    def test_event_vocabulary_and_budgets_valid(self) -> None:
        groups = read("cmake/com-groups.tsv")
        self.assertIn("com/event/event_header.hpp\tvocabulary", groups)
        header = read("include/nexigen/com/event/event_header.hpp")
        self.assertNotIn("nlohmann/json.hpp", header)
        self.assertIn("ok", gate("check_com_dependencies.py"))
        self.assertIn("ok", gate("check_json_free.py"))
        self.assertIn("ok", gate("check_header_closure.py"))
        self.assertIn("ok", gate("check_header_size.py"))
        self.assertEqual(len([line for line in read(
            "cmake/header-closure-budget.tsv").splitlines()
            if line and not line.startswith("#")]), 42)
        self.assertEqual(len([line for line in read(
            "cmake/header-size-budget.tsv").splitlines()
            if line and not line.startswith("#")]), 0)
        self.assertLess(len(header.splitlines()), 1000)

    # @scenario quality/public-surface-retirement#Registries drop the retired header
    def test_registries_drop_event_time_source(self) -> None:
        self.assertNotIn("com/event_time_source.hpp", read("cmake/com-groups.tsv"))
        self.assertNotIn("event_time_source.hpp", read("cmake/public-surface.tsv"))
        rows = [line for line in read("cmake/com-groups.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 64)
        self.assertIn("ok", gate("check_public_surface.py"))
        self.assertIn("ok", gate("check_com_dependencies.py"))

    # @scenario quality/public-surface-retirement#Tracker declarations move into event consumer header
    def test_tracker_declarations_move_into_consumer(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/com/event_sequence_tracker.hpp").exists())
        consumer = read("include/nexigen/com/event/event_consumer.hpp")
        for token in ("struct SequenceObservation", "class EventSequenceTracker",
                      "namespace nexigen::com::detail", "#include <array>",
                      "#include <cstddef>",
                      "#include <nexigen/com/event/event_consumer_stats.hpp>",
                      "#include <nexigen/com/event/event_header.hpp>",
                      "#include <nexigen/com/pubsub/loss_reason.hpp>"):
            self.assertIn(token, consumer)
        self.assertNotIn("event_sequence_tracker.hpp", consumer)
        self.assertIn("#include <nexigen/com/event/event_consumer.hpp>",
                      read("src/com/event_sequence_tracker.cpp"))
        for relative in ("tests/com/com_test_support.hpp",
                         "tests/com/event_system_test_support.hpp"):
            self.assertNotIn("nexigen/com/event_sequence_tracker.hpp", read(relative))
        self.assertIn("event_consumer.hpp", read("tests/com/event_system_test_support.hpp"))

    # @scenario quality/public-surface-retirement#Sequence tracking behavior stays identical
    def test_sequence_tracking_behavior_identical(self) -> None:
        source = read("src/com/event_sequence_tracker.cpp")
        for token in ("TransportGap", "ProducerRestart", "UnexpectedSequenceReset",
                      "Duplicate", "observe_publisher", "record_delivery"):
            self.assertIn(token, source)
        support = read("tests/com/com_test_support.hpp")
        self.assertIn("event_consumer.hpp", support)
        test_source = read("tests/com/com_failures_wave1_events_test.cpp")
        self.assertIn("test_wave1_event_sequence_tracker", test_source)

    # @scenario quality/public-surface-retirement#Event consumer header stays within budgets
    def test_event_consumer_header_budgets(self) -> None:
        consumer = read("include/nexigen/com/event/event_consumer.hpp")
        self.assertLess(len(consumer.splitlines()), 1000)
        self.assertIn("com/event/event_consumer.hpp\tvocabulary", read("cmake/com-groups.tsv"))
        self.assertIn("ok", gate("check_com_dependencies.py"))
        self.assertIn("ok", gate("check_header_closure.py"))
        self.assertNotIn("nlohmann/json.hpp", consumer)

    # @scenario quality/public-surface-retirement#Retired tracker disappears from registries
    def test_tracker_disappears_from_registries(self) -> None:
        self.assertNotIn("event_sequence_tracker.hpp", read("cmake/public-surface.tsv"))
        self.assertNotIn("com/event_sequence_tracker.hpp", read("cmake/com-groups.tsv"))
        rows = [line for line in read("cmake/public-surface.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(rows, [])
        output = gate("check_public_surface.py")
        self.assertIn("480 public header(s), 0 listed", output)

    # @scenario quality/public-surface-retirement#Header moves and all includes update
    def test_sync_faults_moves_and_includes_update(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/synchro/sync_faults.hpp").exists())
        new = ROOT / "include/nexigen/synchro/detail/sync_faults.hpp"
        self.assertTrue(new.is_file())
        text = new.read_text(encoding="utf-8")
        self.assertIn("namespace nexigen::synchro::detail", text)
        self.assertEqual(len(text.splitlines()), 287)
        for relative in (
                "include/nexigen/synchro/detail/sync_consumer_impl.hpp",
                "include/nexigen/synchro/detail/sync_generator_impl.hpp",
                "tests/synchro/consumer_test.cpp",
                "tests/synchro/generator_test.cpp",
                "tests/synchro/runner_test.cpp"):
            self.assertIn("#include <nexigen/synchro/detail/sync_faults.hpp>",
                          read(relative), relative)
            self.assertNotIn("<nexigen/synchro/sync_faults.hpp>", read(relative), relative)

    # @scenario quality/public-surface-retirement#Definitions-support registry and CMake install stay consistent
    def test_definitions_support_registry_and_cmake(self) -> None:
        rows = [line.split("\t") for line in read("cmake/definitions-support.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 12)
        self.assertEqual(sum(1 for row in rows if row[1] == "both"), 4)
        self.assertEqual(sum(1 for row in rows if row[1] == "com_only"), 8)
        synchro = [row for row in rows if row[2] == "synchro"]
        self.assertEqual(len(synchro), 4)
        new = next(row for row in rows
                   if row[0] == "nexigen/synchro/detail/sync_faults.hpp")
        self.assertEqual(new[1:4], ["com_only", "synchro", "0130"])
        self.assertIn("hybrid sync test fault helpers", new[4])
        cmake = read("src/synchro/CMakeLists.txt")
        self.assertNotIn('synchro/sync_faults.hpp', cmake)
        self.assertIn('"../../include/nexigen/synchro/detail/sync_faults.hpp"', cmake)
        self.assertIn("ok (12 headers: 4 both, 8 com_only)",
                      gate("check_definitions_support.py"))

    # @scenario quality/public-surface-retirement#Synchro fault behavior remains unchanged
    def test_synchro_fault_behavior_unchanged(self) -> None:
        header = read("include/nexigen/synchro/detail/sync_faults.hpp")
        self.assertIn("NEXIGEN_SYNCHRO_TESTING", header)
        for test_name in ("consumer_test.cpp", "generator_test.cpp", "runner_test.cpp"):
            text = read(f"tests/synchro/{test_name}")
            self.assertIn("synchro/detail/sync_faults.hpp", text, test_name)
        self.assertIn("nexigen_synchro_tests",
                      read("tests/CMakeLists.txt"))

    # @scenario quality/public-surface-retirement#Public surface drops the synchro row
    def test_public_surface_drops_synchro_row(self) -> None:
        self.assertNotIn("sync_faults.hpp", read("cmake/public-surface.tsv"))
        output = gate("check_public_surface.py")
        self.assertIn("480 public header(s), 0 listed", output)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "include/nexigen/com").mkdir(parents=True)
            (root / "cmake").mkdir()
            (root / "cmake/public-surface.tsv").write_text(
                "# header\tmodule\treason\tdeadline\n"
                "nexigen/synchro/detail/sync_faults.hpp\tsynchro\tstale\t2027-03-31\n",
                encoding="utf-8")
            result = run("cmake/check_public_surface.py", root=root)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("stale row", result.stdout)

    # @scenario quality/public-surface-retirement#Public counts and ratio ceilings match exact measurements
    def test_public_counts_and_ratio_match(self) -> None:
        budget = gate("check_build_budget.py")
        for token in ("480 public header(s)", "header ratio 0.8618 (480 headers / 557 cpp)",
                      "json reach 1.5% (7 of 480 headers)",
                      "json direct 6 of 480 headers", "0 closure(s) over 50"):
            self.assertIn(token, budget)
        rows = {line.split("\t")[0]: line.split("\t")
                for line in read("quality/build-budget.tsv").splitlines()
                if line and not line.startswith("#")}
        self.assertEqual(rows["public_headers"][1:3], ["480", "480"])
        self.assertEqual(rows["header_ratio"][1:3], ["0.8617594254937163", "0.8617594254937163"])
        self.assertEqual(rows["public_headers"][4], "0133-retire-nexigen-hub.md")
        self.assertEqual(rows["header_ratio"][4], "0145-decompose-tool-monoliths-wave2.md")
        self.assertIn("ok", gate("check_public_surface.py"))
        self.assertIn("ok (12 headers: 4 both, 8 com_only)",
                      gate("check_definitions_support.py"))
        self.assertIn("ok (64 header(s)", gate("check_com_dependencies.py"))

    # @scenario quality/public-surface-retirement#Active specs track the new shrink-only targets
    def test_active_specs_track_targets(self) -> None:
        result = run("tests/quality/spec_consistency_test.py", root=ROOT)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        public = read("openspec/specs/quality/public-surface/spec.md")
        self.assertIn("at most 480 (at least 97 removals/consolidations)", public)
        compile_surface = read("openspec/specs/app/compile-surface/spec.md")
        self.assertIn("ceiling (480)", compile_surface)
        packaging = read("openspec/specs/packaging/spec.md")
        for token in ("twelve rows, four `both`, eight `com_only`",
                      "four synchro/detail support headers",
                      "all twelve in a COM build"):
            self.assertIn(token, packaging)
        for relative in ("openspec/specs/quality/public-surface/spec.md",
                         "openspec/specs/app/compile-surface/spec.md",
                         "openspec/specs/packaging/spec.md"):
            for line in read(relative).splitlines():
                if len(line) > 500 and not line.startswith(("#", "|", "-")):
                    self.fail(f"long spec line in {relative}: {line}")

    # @scenario quality/public-surface-retirement#Facts update only for retired headers and records
    def test_facts_update_and_docs_embed(self) -> None:
        facts = gate("check_architecture_docs.py", "--show-facts")
        values = dict(line.split(": ", 1) for line in facts.splitlines() if ": " in line)
        closed = (ROOT / "openspec/specs/quality/public-surface-exception-closure/spec.md").is_file()
        wide = (ROOT / "openspec/specs/quality/wide-header-closure/spec.md").is_file()
        retired = (ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "276", "cli_tools": "22",
            "adrs": "144", "capabilities": "251", "requirements": "1928",
            "scenarios": "5931", "archived_changes": "440",
        }
        self.assertEqual(values, expected)
        if archived():
            self.assertIn("ok", gate("check_architecture_docs.py"))

    # @scenario quality/public-surface-retirement#Remaining ceilings and JSON metrics stay within budget
    def test_remaining_ceilings_within_budget(self) -> None:
        self.assertIn("ok (42 header(s)", gate("check_header_closure.py"))
        self.assertIn("ok (0 budget row(s))", gate("check_header_size.py"))
        self.assertIn("209 header(s)", gate("check_json_free.py"))
        self.assertIn("0 closure(s) over 50", gate("check_build_budget.py"))
        self.assertIn("ok", gate("check_layering.py"))
        self.assertIn("ok", gate("check_detail_privacy.py"))
        budget = read("quality/build-budget.tsv")
        for row in ("json_reach_share\t1.5\t1.5",
                    "json_direct_carriers\t6\t6",
                    "header_closure_over_50\t0\t0"):
            self.assertIn(row, budget)

    # @scenario quality/public-surface-retirement#New test and CTest register all twenty scenarios
    def test_new_test_and_ctest_register_scenarios(self) -> None:
        path = ROOT / "tests/quality/public_surface_retirement_test.py"
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        spec_path = (ROOT / "openspec/specs" / CAPABILITY / "spec.md"
                     if archived() else
                     ROOT / "openspec/changes/retire-low-risk-public-surface/specs"
                     / CAPABILITY / "spec.md")
        spec_names = headings(spec_path)
        self.assertEqual(len(spec_names), 20)
        names = annotations(path)
        self.assertEqual(len(names), 20)
        self.assertEqual(set(names), set(spec_names))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_public_surface_retirement_test"), 4)
        self.assertIn("tests/quality/public_surface_retirement_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    # @scenario quality/public-surface-retirement#Existing active tests and fixtures match the new counts
    def test_existing_tests_match_new_counts(self) -> None:
        expectations = {
            "tests/quality/public_surface_compression_test.py": [
                "len(public_headers()) == 480", "len(detail_headers()) == 54",
                "== 534", "480 public header(s)",
                "header ratio 0.8618 (480 headers / 557 cpp)",
                r"public_headers\t480\t", r"header_ratio\t0.8617594254937163\t",
                "== 64", "== 0", "== 12"],
            "tests/quality/config_api_gate_test.py": ["len(public_headers), 480"],
            "tests/quality/json_contract_generated_gate_test.py": [
                '"headers_public: 480"', '"headers_total: 534"'],
            "tests/quality/json_schema_runtime_test.py": [
                "(480, 54, 534)", "480 public header(s)",
                "header ratio 0.8618 (480 headers / 557 cpp)"],
            "tests/quality/json_schema_compiled_data_test.py": [
                '"headers_public: 480"'],
            "tests/quality/json_schema_compiled_data_ownership_test.py": [
                "headers_total: 534", "0.8618"],
            "tests/quality/quick_architecture_hygiene_test.py": ["480 public header(s)"],
            "tests/quality/test_suite_retirement_test.py": [
                '"headers_total": 534', '"headers_public": 480',
                '"headers_detail": 54', r"public_headers\t480\t480",
                r"header_ratio\t0.8617594254937163\t0.8617594254937163"],
            "tests/quality/archive_fact_corrections_test.py": [
                '"headers_total": "534"', '"headers_public": "480"'],
            "tests/quality/critical_scenario_traceability_test.py": [
                '"headers_total": "534"', '"headers_public": "480"'],
            "tests/quality/quality_gates_docs_gate_test.py": ["7 / 480"],
            "tests/quality/definitions_support_test.py": [
                "nexigen/synchro/detail/sync_faults.hpp",
                "12 headers: 4 both, 8 com_only"],
        }
        for relative, needles in expectations.items():
            text = read(relative)
            for needle in needles:
                self.assertIn(needle, text, (relative, needle))
        self.assertIn("500", read("docs/adr/0122-compress-public-surface.md"))
        result = run("tests/quality/definitions_support_test.py")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/public-surface-retirement#Traceability and risk rows bind the capability
    def test_traceability_and_risk_bind_capability(self) -> None:
        trace = next((line for line in read("quality/traceability.tsv").splitlines()
                      if line.startswith(CAPABILITY + "\t")), "")
        self.assertIn("nexigen_public_surface_retirement_test", trace)
        risk = next((line.split("\t") for line in read(
            "quality/traceability-risk.tsv").splitlines() if line.startswith(CAPABILITY + "\t")),
            [])
        self.assertTrue(risk, "missing retirement risk row")
        self.assertEqual(risk[1:3], ["standard", "100.0"])
        self.assertIn("20/20", risk[3])
        if archived():
            self.assertIn("capabilities bound to existing tests",
                          gate("check_traceability.py"))
            self.assertIn("capabilities_below_floor 0",
                          gate("gen_scenario_map.py", "--check"))
            self.assertIn("risk floors accepted", gate("check_ratchet.py"))
            bound = [line for line in read("quality/scenario-map.tsv").splitlines()
                     if line.startswith(CAPABILITY + "\t")]
            self.assertEqual(len(bound), 20)
            self.assertEqual(len([line for line in read(
                "quality/traceability-risk.tsv").splitlines()
                if line and not line.startswith("#")]), 251)
        else:
            spec_path = (ROOT / "openspec/changes/retire-low-risk-public-surface/specs"
                         / CAPABILITY / "spec.md")
            self.assertEqual(len(headings(spec_path)), 20)

    # @scenario quality/public-surface-retirement#Final sequential verification passes with clean ledger closeout
    def test_final_sequential_verification_and_closeout(self) -> None:
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        matrix = [line for line in read("quality/test-matrix.tsv").splitlines()
                  if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)
        adr = read("docs/adr/0130-retire-low-risk-public-surface.md")
        for token in ("Accepted", "2026-12-28", "0130", "497", "551", "54",
                      "0.9521072796934866", "12 rows", "65 rows", "3 rows",
                      "Rejected alternatives", "Verification", "Migration",
                      "run-test-matrix.sh", "coverage-com", "Debug", "Release",
                      "TSan", "ASan", "record_archive_fact_corrections.py"):
            self.assertIn(token, adr, token)
        self.assertIn("0130-retire-low-risk-public-surface.md",
                      read("docs/adr/README.md"))
        for relative in ("CHANGELOG.md", "AGENTS.md", "openspec/config.yaml",
                         "GLOSSARY.md", "GLOSSARY_RUS.md",
                         "docs/agents/quality-gates.md",
                         "docs/agents/architecture-rules.md"):
            self.assertIn("0130", read(relative), relative)
        ledger_lines = read("quality/archive-fact-corrections.tsv").splitlines()
        self.assertEqual(ledger_lines[0], "# archive_fact_corrections 1")
        keys: list[tuple[str, str, str]] = []
        for line in ledger_lines[2:]:
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            if cells[3] == "retire-low-risk-public-surface" and cells[1] == "2026-12-28":
                keys.append((cells[0], cells[3], cells[1]))
        self.assertEqual(len(keys), len(set(keys)))
        if archived():
            self.assertTrue(keys, "missing archive-fact closeout snapshot rows")


if __name__ == "__main__":
    unittest.main()
