#!/usr/bin/env python3
"""Tests for capability quality/quick-architecture-hygiene (ADR 0129).

Covers `_ident` deduplication, shared chrono fault injection, refreshed
positive-floor risk reasons, ADR/CHANGELOG/TODO text and records.
"""

from __future__ import annotations
import ast
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/quick-architecture-hygiene"
MARKER = "@" + "scenario"
sys.path.insert(0, str(CMAKE))
import gen_scenario_map as scenario_map  # noqa: E402

STALE_21 = {
    "app/compile-surface": ("low", "21.21"), "app/policies": ("standard", "59.37"),
    "app/settings": ("standard", "3.84"),
    "chrono/chronod-observability": ("standard", "100.0"),
    "com/compiled-units": ("low", "25.0"), "exec/telemetry": ("standard", "100.0"),
    "logging/composite-logger": ("standard", "11.76"),
    "logging/config-json": ("standard", "42.85"),
    "logging/console-logger": ("standard", "15.15"),
    "logging/iceoryx2-logger": ("standard", "32.43"),
    "logging/logger-options": ("standard", "50.0"),
    "metrics/iceoryx2-metric-sink": ("standard", "60.71"),
    "metrics/metric-labels": ("standard", "100.0"),
    "metrics/metrics-settings": ("standard", "57.14"),
    "metrics/observable-counter": ("standard", "100.0"),
    "metrics/policy-enums": ("standard", "42.1"),
    "metrics/snapshot-format": ("standard", "13.63"),
    "phm/observability": ("standard", "100.0"),
    "quality/public-surface": ("low", "30.76"),
    "tracing/iceoryx2-trace-sink": ("standard", "11.62"),
    "tracing/tracing-settings": ("standard", "60.0"),
}
STALE_REASON_RE = re.compile(r"measured 0/\d+")
BOUND_RE = re.compile(r"measured (\d+)/(\d+) scenarios bound")


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def run(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run([sys.executable, str(ROOT / relative), *args],
                          cwd=ROOT, capture_output=True, text=True, timeout=120)


def gate(script: str, *args: str) -> str:
    result = run(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, (
        f"{script} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def risk_lines() -> list[tuple[int, list[str]]]:
    lines = read("quality/traceability-risk.tsv").splitlines()
    return [(n, line.split("\t")) for n, line in enumerate(lines, 1)
            if line.strip() and not line.startswith("#")]


def stale_reason_diagnostics(text: str) -> list[str]:
    diagnostics: list[str] = []
    for number, line in enumerate(text.splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) < 4:
            continue
        try:
            floor = float(cells[2])
        except ValueError:
            continue
        if floor > 0 and STALE_REASON_RE.search(cells[3]):
            diagnostics.append(f"{cells[0]}:{number}: stale positive-floor reason")
    return diagnostics


def annotation_headings(path: Path) -> list[str]:
    pattern = re.compile(rf"{re.escape(MARKER)} {re.escape(CAPABILITY)}#(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pattern.search(line)) is not None]


def spec_headings(path: Path) -> list[str]:
    pattern = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pattern.match(line.strip())) is not None]


def archived() -> bool:
    return (ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file()


class QuickArchitectureHygieneTest(unittest.TestCase):
    # @scenario quality/quick-architecture-hygiene#`_ident` has one definition and one owner
    def test_ident_single_definition_and_owner(self) -> None:
        modules = sorted(CMAKE.glob("json_contract_*.py"))
        self.assertEqual({path.name for path in modules}, {
            "json_contract_model.py", "json_contract_compiler.py",
            "json_contract_render.py", "json_contract_guard.py"})
        owners: dict[str, list[str]] = {}
        for path in modules:
            tree = ast.parse(path.read_text(encoding="utf-8"))
            for node in tree.body:
                if isinstance(node, ast.FunctionDef) and node.name.startswith("_"):
                    owners.setdefault(node.name, []).append(path.name)
        self.assertEqual(owners.get("_ident"), ["json_contract_model.py"])
        duplicates = {name: files for name, files in owners.items() if len(files) > 1}
        self.assertEqual(duplicates, {})
        render = ast.parse(read("cmake/json_contract_render.py"))
        imported: set[str] = set()
        graph: dict[str, set[str]] = {}
        local = {path.stem for path in modules}
        for path in modules:
            name = path.stem
            tree = ast.parse(path.read_text(encoding="utf-8"))
            edges: set[str] = set()
            for node in ast.walk(tree):
                if isinstance(node, ast.ImportFrom) and node.module in local:
                    edges.add(node.module)
            graph[name] = edges
            if name == "json_contract_render":
                for node in ast.walk(render):
                    if isinstance(node, ast.ImportFrom) and node.module == "json_contract_model":
                        imported.update(alias.name for alias in node.names)
        self.assertIn("_ident", imported)
        self.assertNotIn("_ident", {node.name for node in render.body
                                    if isinstance(node, ast.FunctionDef)})
        visiting: set[str] = set()
        visited: set[str] = set()

        def visit(node: str) -> None:
            self.assertNotIn(node, visiting, f"import cycle at {node}")
            if node in visited:
                return
            visiting.add(node)
            for child in graph.get(node, set()):
                visit(child)
            visiting.remove(node)
            visited.add(node)

        for name in local:
            visit(name)

    # @scenario quality/quick-architecture-hygiene#Deduplication keeps generated outputs byte-identical
    def test_generator_outputs_byte_identical(self) -> None:
        check = run("cmake/generate_json_schema_contracts.py", "--root", str(ROOT), "--check")
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)
        self.assertIn("28 schema(s)", check.stdout)
        report = gate("check_json_contract_generated.py", "--report")
        for token in ("production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9",
                      "production_engine_copies=0", "production_header_lines=390",
                      "production_unit_lines=5426", "production_lines=5816"):
            self.assertIn(token, report)
        negative = run(
            "tests/quality/json_contract_generated_gate_test.py",
            "JsonContractGeneratedGateTest."
            "test_unsupported_keyword_or_malformed_schema_fails_generation")
        self.assertEqual(negative.returncode, 0, negative.stdout + negative.stderr)

    # @scenario quality/quick-architecture-hygiene#Existing tooling and schema suites remain equivalent
    def test_existing_tooling_and_schema_suites_equivalent(self) -> None:
        for relative, limit in (
                ("cmake/json_contract_model.py", 600),
                ("cmake/json_contract_compiler.py", 600),
                ("cmake/json_contract_render.py", 600),
                ("cmake/json_contract_guard.py", 600),
                ("cmake/generate_json_schema_contracts.py", 200)):
            lines = len(read(relative).splitlines())
            self.assertLessEqual(lines, limit, relative)
        suites = ["tests/quality/json_contract_generated_gate_test.py",
                  "tests/quality/json_schema_compiled_data_test.py"]
        if archived():
            suites += ["tests/quality/json_schema_runtime_test.py",
                       "tests/quality/json_schema_compiled_data_ownership_test.py"]
        for suite in suites:
            result = run(suite)
            self.assertEqual(result.returncode, 0,
                             f"{suite}: {result.stdout}{result.stderr}")
        self.assertTrue((ROOT / "cmake/json_contract_model.py").is_file())
        self.assertEqual(len(list(CMAKE.glob("json_contract_*.py"))), 4)

    # @scenario quality/quick-architecture-hygiene#No production or surface drift from helper cleanup
    def test_no_production_or_surface_drift(self) -> None:
        budget = gate("check_build_budget.py")
        for token in ("494 public header(s)", "header ratio 0.946", "json reach 1.4%"):
            self.assertIn(token, budget)
        self.assertIn("ok", gate("check_public_surface.py"))
        self.assertIn("ok", gate("check_header_closure.py"))
        self.assertIn("ok", gate("check_header_size.py"))
        self.assertIn("ok", gate("check_layering.py"))

    # @scenario quality/quick-architecture-hygiene#Public timestamp header has no test-only global
    def test_public_timestamp_header_has_no_test_global(self) -> None:
        header = read("include/nexigen/chrono/timestamp.hpp")
        self.assertNotIn("g_clock_fault_for_test", header)
        self.assertIn("#include <nexigen/core/fault_injection.hpp>", header)
        self.assertIn("core::fault_injection::fault(", header)
        self.assertIn("core::fault_injection::FaultPoint::Chrono_clock_gettime", header)
        self.assertLess(header.index("core::fault_injection::fault("),
                        header.index("::clock_gettime(CLOCK_MONOTONIC_RAW"))
        self.assertLess(len(header.splitlines()), 1000)
    # @scenario quality/quick-architecture-hygiene#Chrono fault tests use only the shared hook
    def test_chrono_fault_tests_use_only_shared_hook(self) -> None:
        files = (
            "tests/chrono/chrono_test.cpp",
            "tests/chrono/chrono_provider_test.cpp",
            "tests/chrono/provider_counters_test.cpp",
            "tests/chrono/chrono_test_support.hpp")
        for relative in files:
            self.assertNotIn("g_clock_fault_for_test", read(relative), relative)
        support = read("tests/chrono/chrono_test_support.hpp")
        self.assertIn("g_clock_fault", support)
        self.assertIn("chrono_fault_hook", support)
        for relative in files[:3]:
            self.assertIn("set_fault_hook", read(relative), relative)
        chrono = read("tests/chrono/chrono_test.cpp")
        for annotation in (
                "chrono/timestamp#Clock failure is non-fatal",
                "chrono/stamp-source#Calibration failure is reported, not fatal",
                "chrono/stamp-source#Clock read failure during sampling",
                "chrono/stamp-source#Offset sampling on a failed clock"):
            self.assertIn(annotation, chrono)
        provider = read("tests/chrono/chrono_provider_test.cpp")
        self.assertIn("chrono/provider#Calibration failure is surfaced and retrievable",
                      provider)
        counters = read("tests/chrono/provider_counters_test.cpp")
        self.assertIn("chrono/provider#Calibration failure increments the counter", counters)

    # @scenario quality/quick-architecture-hygiene#Non-fault builds compile out the hook with no clock regression
    def test_non_fault_builds_compile_out_hook(self) -> None:
        fault = read("include/nexigen/core/fault_injection.hpp")
        self.assertIn("#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)", fault)
        self.assertIn("constexpr bool fault(FaultPoint) noexcept", fault)
        self.assertIn("return false;", fault)
        header = read("include/nexigen/chrono/timestamp.hpp")
        self.assertEqual(header.count("::clock_gettime(CLOCK_MONOTONIC_RAW"), 1)
        code = "\n".join(line.split("//", 1)[0] for line in header.splitlines())
        self.assertNotRegex(code, r"\b(new|delete|malloc|free|mutex)\b")
        self.assertIn("ok", gate("check_header_closure.py"))
        self.assertIn("ok", gate("check_header_size.py"))
        self.assertIn("ok", gate("check_json_free.py"))
        budget = gate("check_build_budget.py")
        self.assertIn("494 public header(s)", budget)
        self.assertIn("closure(s) over 50", budget)

    # @scenario quality/quick-architecture-hygiene#All chrono clock failure paths share one fault point
    def test_all_chrono_failure_paths_share_fault_point(self) -> None:
        for relative in ("include/nexigen/chrono/timestamp.hpp",
                         "src/chrono/utc_offset.cpp",
                         "src/chrono/time_sync_monitor.cpp"):
            text = read(relative)
            self.assertIn("core::fault_injection::fault(", text, relative)
            self.assertIn("FaultPoint::Chrono_clock_gettime", text, relative)
        for base in ("include", "src"):
            for path in (ROOT / base).rglob("*"):
                if path.is_file() and path.suffix in (".hpp", ".h", ".cpp"):
                    self.assertNotIn("g_clock_fault_for_test",
                                     path.read_text(encoding="utf-8"), str(path))

    # @scenario quality/quick-architecture-hygiene#Twenty-one stale reasons are refreshed from current data
    def test_twenty_one_stale_reasons_refreshed(self) -> None:
        known = scenario_map.scenarios(ROOT)
        rows, errors, _share = scenario_map.build(ROOT)
        self.assertEqual(errors, [])
        shares = scenario_map.capability_shares(known, rows)
        risk = {cells[0]: (number, cells) for number, cells in risk_lines()}
        for capability, (tier, floor) in STALE_21.items():
            self.assertIn(capability, risk)
            number, cells = risk[capability]
            self.assertEqual((cells[1], cells[2]), (tier, floor), capability)
            reason = cells[3]
            self.assertNotIn("measured 0/", reason, capability)
            self.assertNotIn("at baseline", reason, capability)
            match = BOUND_RE.search(reason)
            self.assertIsNotNone(match, f"{capability}:{number}: {reason}")
            bound, total, _pct = shares[capability]
            self.assertEqual((int(match.group(1)), int(match.group(2))),
                             (bound, total), capability)

    # @scenario quality/quick-architecture-hygiene#Registry row and floor integrity stay unchanged
    def test_registry_row_and_floor_integrity(self) -> None:
        rows = risk_lines()
        baseline = [(n, c) for n, c in rows if c[0] != CAPABILITY]
        self.assertEqual(len(baseline), 249)
        tiers = {"critical": 0, "standard": 0, "low": 0}
        for _number, cells in baseline:
            tiers[cells[1]] += 1
        self.assertEqual(tiers, {"critical": 103, "standard": 95, "low": 51})
        risk = {cells[0]: cells for _number, cells in rows}
        for capability, (tier, floor) in STALE_21.items():
            self.assertEqual((risk[capability][1], risk[capability][2]),
                             (tier, floor), capability)
        self.assertIn("risk floors accepted", gate("check_ratchet.py"))
        if archived():
            check = gate("gen_scenario_map.py", "--check")
            self.assertIn("capabilities_below_floor 0", check)
            self.assertIn("ok", gate("check_quality_gates_docs.py"))

    # @scenario quality/quick-architecture-hygiene#Repository guard rejects stale positive-floor reasons
    def test_repository_guard_rejects_stale_positive_floor_reasons(self) -> None:
        repository = read("quality/traceability-risk.tsv")
        self.assertEqual(stale_reason_diagnostics(repository), [])
        fixture = (
            "# capability\ttier\tfloor\treason\n"
            "demo/stale\tstandard\t50.0\tfixture; measured 0/10 scenarios bound\n"
            "demo/current\tstandard\t50.0\tfixture; measured 5/10 scenarios bound\n"
            "demo/zero\tlow\t0.0\tfixture; measured 0/10 scenarios bound at baseline\n")
        diagnostics = stale_reason_diagnostics(fixture)
        self.assertEqual(len(diagnostics), 1)
        self.assertIn("demo/stale:2", diagnostics[0])
        self.assertEqual(stale_reason_diagnostics(
            "\n".join(line for line in fixture.splitlines()
                      if not line.startswith("demo/stale"))), [])
    # @scenario quality/quick-architecture-hygiene#Risk docs and summary remain synchronized
    def test_risk_docs_and_summary_synchronized(self) -> None:
        if archived():
            self.assertIn("ok", gate("check_quality_gates_docs.py"))
        self.assertIn("ok", gate("check_docs_links.py"))
        self.assertIn("risk floors accepted", gate("check_ratchet.py"))
        if archived():
            result = run("tests/quality/traceability_risk_test.py")
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/quick-architecture-hygiene#ADR 0128 summary no longer contradicts the closure audit
    def test_adr_0128_summary_accurate(self) -> None:
        adr = read("docs/adr/0128-critical-traceability-closure.md")
        summary = adr.split("## Closure audit", 1)[0]
        normalized = " ".join(summary.lower().split())
        self.assertNotIn(
            "no production api, header, schema, platform contract or build budget changes",
            normalized)
        self.assertIn("no new public api signatures", normalized)
        self.assertIn("existing production header/src/tool fixes", normalized)
        self.assertIn("Correction note (2026-12-28)", adr)
        for token in ("Gauge::to_string()", "ResourceGroupConfig::from_json",
                      "CanMessage::validate()", "lifecycle_diagnostics",
                      "std::atomic<bool>", "Chrono_clock_gettime"):
            self.assertIn(token, adr)

    # @scenario quality/quick-architecture-hygiene#Ownership test line references match the file
    def test_ownership_line_references_match_file(self) -> None:
        ownership = ROOT / "tests/quality/json_schema_compiled_data_ownership_test.py"
        lines = len(ownership.read_text(encoding="utf-8").splitlines())
        self.assertEqual(lines, 368)
        adr127 = read("docs/adr/0127-tooling-closeout-efficiency.md")
        self.assertIn("json_schema_compiled_data_ownership_test.py` (368 lines)", adr127)
        self.assertIn("Correction note (2026-12-28)", adr127)
        changelog = read("CHANGELOG.md")
        self.assertIn("ownership (368 lines, 8 scenarios)", changelog)
        adr129 = read("docs/adr/0129-quick-architecture-hygiene.md")
        for token in ("Accepted", "2026-12-28", "0129", "368",
                      "Rejected alternatives", "Verification"):
            self.assertIn(token, adr129)
        self.assertIn("0129-quick-architecture-hygiene.md",
                      read("docs/adr/README.md"))

    # @scenario quality/quick-architecture-hygiene#TODO top block no longer claims current baseline failures
    def test_todo_top_block_current_status(self) -> None:
        todo = read("TODO.md")
        top = todo.split("## Слои модулей", 1)[0]
        self.assertIn("superseded", top.lower())
        self.assertIn("build-matrix/test-matrix-summary.tsv", top)
        self.assertIn("docs/agents/quality-gates.md", top)
        unchecked = [line for line in top.splitlines()
                     if line.lstrip().startswith("- [ ]")]
        self.assertEqual(len(unchecked), 1, unchecked)
        self.assertIn("nexigen-hub", unchecked[0])
        self.assertIn("src/hub/web_assets.cpp", unchecked[0])
        self.assertIn("## Слои модулей", todo)
        for stale in ("ниже\n  зарегистрированных floor'ов", "ThreadSanitizer data race"):
            self.assertNotIn(stale, top)

    # @scenario quality/quick-architecture-hygiene#Documentation gates accept the corrections
    def test_documentation_gates_accept_corrections(self) -> None:
        self.assertIn("ok", gate("check_docs_links.py"))
        result = run("tests/quality/spec_consistency_test.py")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("0129", read("docs/adr/README.md"))
        if archived():
            self.assertIn("ok", gate("check_architecture_docs.py"))
            check = run("cmake/check_architecture_docs.py", "--root", str(ROOT),
                        "--check-change-facts", "openspec/changes/quick-architecture-hygiene")
            if (ROOT / "openspec/changes/quick-architecture-hygiene").is_dir():
                self.assertEqual(check.returncode, 0, check.stdout + check.stderr)

    # @scenario quality/quick-architecture-hygiene#Hygiene test and CTest register all twenty scenarios
    def test_hygiene_test_and_ctest_register_twenty_scenarios(self) -> None:
        path = ROOT / "tests/quality/quick_architecture_hygiene_test.py"
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        headings = spec_headings(
            (ROOT / "openspec/specs" / CAPABILITY / "spec.md"
             if archived() else
             ROOT / "openspec/changes/quick-architecture-hygiene/specs"
             / CAPABILITY / "spec.md"))
        self.assertEqual(len(headings), 20)
        annotations = annotation_headings(path)
        self.assertEqual(len(annotations), 20)
        self.assertEqual(set(annotations), set(headings))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_quick_architecture_hygiene_test"), 4)
        self.assertIn("tests/quality/quick_architecture_hygiene_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    # @scenario quality/quick-architecture-hygiene#Traceability and risk rows bind the new capability
    def test_traceability_and_risk_rows_bind_new_capability(self) -> None:
        trace = next((line for line in read("quality/traceability.tsv").splitlines()
                      if line.startswith(CAPABILITY + "\t")), "")
        self.assertIn("nexigen_quick_architecture_hygiene_test", trace)
        risk = next((cells for _n, cells in risk_lines()
                     if cells[0] == CAPABILITY), [])
        self.assertTrue(risk, "missing hygiene risk row")
        self.assertEqual(risk[1:3], ["standard", "100.0"])
        self.assertIn("20/20", risk[3])
        if archived():
            bound = [line for line in read("quality/scenario-map.tsv").splitlines()
                     if line.startswith(CAPABILITY + "\t")]
            self.assertEqual(len(bound), 20)
            self.assertIn("capabilities bound to existing tests",
                          gate("check_traceability.py"))
            self.assertIn("capabilities_below_floor 0",
                          gate("gen_scenario_map.py", "--check"))
            self.assertIn("risk floors accepted", gate("check_ratchet.py"))
        else:
            path = (ROOT / "openspec/changes/quick-architecture-hygiene/specs"
                    / CAPABILITY / "spec.md")
            self.assertEqual(len(spec_headings(path)), 20)
            self.assertEqual(len(annotation_headings(
                ROOT / "tests/quality/quick_architecture_hygiene_test.py")), 20)

    # @scenario quality/quick-architecture-hygiene#Facts and documentation records reflect the hygiene change
    def test_facts_and_docs_reflect_hygiene_change(self) -> None:
        self.assertIn("0129", read("docs/adr/README.md"))
        self.assertIn("quick-architecture-hygiene", read("CHANGELOG.md"))
        for relative in ("AGENTS.md", "openspec/config.yaml", "GLOSSARY.md",
                         "GLOSSARY_RUS.md", "docs/agents/quality-gates.md",
                         "docs/agents/architecture-rules.md"):
            self.assertIn("0129", read(relative), relative)
        if archived():
            facts = gate("check_architecture_docs.py", "--show-facts")
            values = dict(line.split(": ", 1) for line in facts.splitlines()
                          if ": " in line)
            closed = (ROOT / "openspec/specs/quality/public-surface-exception-closure/spec.md").is_file()
            wide = (ROOT / "openspec/specs/quality/wide-header-closure/spec.md").is_file()
            self.assertEqual(values, {
                "modules": "19", "headers_total": "548", "headers_public": "494",
                "headers_detail": "54", "source_cpp": "283", "cli_tools": "23",
                "capabilities": "250" if wide else "249" if closed else "248",
                "requirements": "1942" if wide else "1937" if closed else "1932",
                "scenarios": "5958" if wide else "5938" if closed else "5918",
                "adrs": "131",
                "archived_changes": "423" if wide else "422" if closed else "421"})
            self.assertIn("ok", gate("check_architecture_docs.py"))
            self.assertIn("ok", gate("check_docs_links.py"))
            self.assertIn("ok", gate("check_quality_gates_docs.py"))

    # @scenario quality/quick-architecture-hygiene#Final sequential verification passes with clean ledger closeout
    def test_final_sequential_verification_clean_closeout(self) -> None:
        counts = {path.name: len(annotation_headings(path))
                  for path in [ROOT / "tests/quality/quick_architecture_hygiene_test.py"]}
        self.assertEqual(sum(counts.values()), 20)
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        matrix = [line for line in read("quality/test-matrix.tsv").splitlines()
                  if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)
        ledger_path = ROOT / "quality/archive-fact-corrections.tsv"
        self.assertTrue(ledger_path.is_file())
        header = ledger_path.read_text(encoding="utf-8").splitlines()[:2]
        self.assertEqual(header[0], "# archive_fact_corrections 1")
        keys: list[tuple[str, str, str]] = []
        for line in ledger_path.read_text(encoding="utf-8").splitlines()[2:]:
            if line.strip() and not line.startswith("#"):
                cells = line.split("\t")
                if cells[3] == "quick-architecture-hygiene" and cells[1] == "2026-12-28":
                    keys.append((cells[0], cells[3], cells[1]))
        self.assertEqual(len(keys), len(set(keys)))
        adr = read("docs/adr/0129-quick-architecture-hygiene.md")
        for token in ("run-test-matrix.sh", "coverage-com", "Debug", "Release",
                      "TSan", "ASan", "record_archive_fact_corrections.py"):
            self.assertIn(token.lower(), adr.lower(), token)


if __name__ == "__main__":
    unittest.main()
