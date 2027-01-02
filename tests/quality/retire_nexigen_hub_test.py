#!/usr/bin/env python3
"""Scenario tests for capability quality/retire-nexigen-hub (ADR 0133)."""

from __future__ import annotations

import functools, re, subprocess, sys, tempfile, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
CAPABILITY = "quality/retire-nexigen-hub"
MARKER = "@" + "scenario"
sys.path.insert(0, str(ROOT / "cmake"))
sys.path.insert(0, str(ROOT / "tests" / "quality"))
from quality_test_support import run_repo_script, run_test_suite_in_process  # noqa: E402
def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")
def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    return subprocess.run(cmd + list(args), cwd=ROOT, capture_output=True, text=True, timeout=240)

@functools.lru_cache(maxsize=None)
def gate(script: str, *args: str) -> str:
    result = run_repo_script(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, f"{script} failed:\n{result.stdout}{result.stderr}"
    return result.stdout + result.stderr

def headings(path: Path) -> list[str]:
    pat = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
    return [m.group(1) for l in path.read_text().splitlines() if (m := pat.match(l.strip()))]
def annotations(path: Path) -> list[str]:
    pat = re.compile(rf"{re.escape(MARKER)} {re.escape(CAPABILITY)}#(.+?)\s*$")
    return [m.group(1) for l in path.read_text().splitlines() if (m := pat.search(l))]
def archived_change() -> bool:
    return (ROOT / "openspec/changes/archive/2026-12-29-retire-nexigen-hub").is_dir()

def spec_path() -> Path:
    main = ROOT / "openspec/specs" / CAPABILITY / "spec.md"
    if main.is_file():
        return main
    return ROOT / "openspec/changes/retire-nexigen-hub/specs" / CAPABILITY / "spec.md"

def facts() -> dict[str, str]:
    output = gate("check_architecture_docs.py", "--show-facts")
    result: dict[str, str] = {}
    for line in output.splitlines():
        if ": " in line:
            key, value = line.split(": ", 1)
            result[key.strip()] = value.strip()
    return result

def table_rows(relative: str) -> list[list[str]]:
    return [l.split("\t") for l in read(relative).splitlines() if l and not l.startswith("#")]

def adapter_card(root: Path) -> None:
    (root / "CMakeLists.txt").write_text(
        "cmake_minimum_required(VERSION 3.25)\nproject(packaging_fixture NONE)\n"
        "option(NEXIGEN_BUILD_TOOLS \"tools\" ON)\n"
        "if(NEXIGEN_BUILD_TOOLS)\n  add_subdirectory(tools)\nendif()\n",
        encoding="utf-8")
    (root / "tools").mkdir()
    (root / "tools" / "CMakeLists.txt").write_text(
        "add_custom_target(nexigen-export)\n"
        "install(CODE \"message(STATUS \\\"nexigen-export\\\")\")\n",
        encoding="utf-8")
class RetireNexigenHubTest(unittest.TestCase):
    # @scenario quality/retire-nexigen-hub#Hub sources targets and capability specs are gone
    def test_hub_sources_targets_and_specs_are_gone(self) -> None:
        for relative in ("include/nexigen/hub", "src/hub", "tools/nexigen-hub",
                         "tests/hub", "tests/packaging/consumer/hub_json.cpp",
                         "openspec/specs/hub", "docs/nexigen-hub.md",
                         "docs/articles/hub.md"):
            self.assertFalse((ROOT / relative).exists(), relative)
        self.assertTrue((ROOT / "tools/nexigen-observe/main.cpp").is_file())
        self.assertFalse((ROOT / "include/nexigen/observe").exists())
        cmake = read("CMakeLists.txt")
        self.assertNotIn("add_subdirectory(src/hub)", cmake)
        self.assertNotIn("nexigen_hub", cmake)
        self.assertNotIn("EXPORT_NAME hub", cmake)
        tools = read("tools/CMakeLists.txt")
        self.assertNotIn("add_executable(nexigen-hub", tools)
        self.assertNotIn("install(TARGETS nexigen-hub", tools)
        self.assertNotIn("nexigen_hub", tools)
    # @scenario quality/retire-nexigen-hub#Installed package and tools omit hub
    def test_installed_package_and_tools_omit_hub(self) -> None:
        smoke = read("tests/packaging/smoke_test.sh")
        for token in ("nexigen-export", "nexigen-exec", "nexigen-hub",
                      "nexigen::hub", "nexigen_hub", "for required_module in core chrono"):
            self.assertIn(token, smoke)
        self.assertNotIn("for required_module in core chrono logging metrics tracing "
                         "diagnostics app exec hub", smoke)
        consumer = read("tests/packaging/consumer/CMakeLists.txt")
        self.assertNotIn("nexigen::hub", consumer)
        self.assertNotIn("nexigen_hub_json_consumer", consumer)
        self.assertNotIn("nexigen_hub_json_consumer", smoke)
        contract = read("tests/packaging/packaging_contract_test.py")
        self.assertIn('TOOL_TARGETS = ("nexigen-export",)', contract)
        with tempfile.TemporaryDirectory(prefix="nexigen-packaging-") as tmp:
            base = Path(tmp)
            good = base / "good"
            good.mkdir()
            adapter_card(good)
            result = subprocess.run(
                [sys.executable, str(ROOT / "tests/packaging/packaging_contract_test.py"),
                 "--source-dir", str(good), "--build-dir", str(base), "--cmake", "cmake"],
                cwd=ROOT, capture_output=True, text=True, timeout=180)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            bad = base / "bad"
            bad.mkdir()
            adapter_card(bad)
            with (bad / "tools" / "CMakeLists.txt").open("a", encoding="utf-8") as stream:
                stream.write('add_custom_target(nexigen-hub)\n'
                             'install(CODE "message(STATUS \\"nexigen-hub\\")")\n')
            rejected = subprocess.run(
                [sys.executable, str(ROOT / "tests/packaging/packaging_contract_test.py"),
                 "--source-dir", str(bad), "--build-dir", str(base), "--cmake", "cmake"],
                cwd=ROOT, capture_output=True, text=True, timeout=180)
            self.assertEqual(rejected.returncode, 1, rejected.stdout + rejected.stderr)
            self.assertIn("retired nexigen-hub", rejected.stdout)
    # @scenario quality/retire-nexigen-hub#Module graph and facts reflect eighteen modules
    def test_module_graph_and_facts_reflect_eighteen_modules(self) -> None:
        self.assertIn("ok", gate("check_layering.py"))
        graph = gate("check_link_graph.py")
        self.assertIn("18 module(s)", graph)
        self.assertNotIn("nexigen_hub", read("cmake/link-targets.tsv"))
        layering = table_rows("cmake/layering.tsv")
        self.assertEqual(len(layering), 18)
        self.assertNotIn("hub", {row[0] for row in layering})
        observed = facts()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "276", "cli_tools": "22",
            "capabilities": "253", "requirements": "1940", "scenarios": "5975",
            "adrs": "146", "archived_changes": "442",
        }
        for key, value in expected.items():
            self.assertEqual(observed[key], value, key)
        self.assertIn("ok (480 public header(s), 0 listed)",
                      gate("check_public_surface.py"))
    # @scenario quality/retire-nexigen-hub#Hub tests and scheduling entries are gone
    def test_hub_tests_and_scheduling_entries_are_gone(self) -> None:
        tests = read("tests/CMakeLists.txt")
        for token in ("nexigen_hub_tests", "nexigen_hub_cli_tests",
                      "nexigen_hub_help", "hub/main.cpp", "src/hub"):
            self.assertNotIn(token, tests)
        coverage = read("cmake/Coverage.cmake")
        self.assertNotIn(" hub ", coverage)
        self.assertNotIn("nexigen_hub_tests", coverage)
        self.assertNotIn("nexigen_(exec|hub", coverage)
        self.assertNotIn('"hub"', read("cmake/coverage_report.py"))
        matrix = table_rows("quality/test-matrix.tsv")
        self.assertEqual(len(matrix), 8)
        self.assertIn("sequential", read("scripts/run-test-matrix.sh").lower())
        self.assertNotIn("nexigen-hub", read("scripts/run-test-matrix.sh"))
    # @scenario quality/retire-nexigen-hub#HTTP parser header and fuzz artifacts are deleted
    def test_http_parser_and_fuzz_artifacts_are_deleted(self) -> None:
        for relative in ("include/nexigen/core/http_parse.hpp",
                         "tests/fuzz/http_parse_fuzz.cpp",
                         "tests/fuzz/corpus/http_parse"):
            self.assertFalse((ROOT / relative).exists(), relative)
        self.assertNotIn("http_parse.hpp", read("src/core/CMakeLists.txt"))
        self.assertNotIn("http_parse", read("cmake/Fuzzers.cmake"))
        self.assertNotIn("http_parse", read("scripts/run-fuzz-matrix.sh"))
        self.assertNotIn("http_parse", read(".github/workflows/ci.yml"))
        self.assertNotIn("http_parse", read("cmake/check_fuzz_status.py"))
        for directory in ("include", "src", "tools"):
            for path in (ROOT / directory).rglob("*"):
                if path.is_file():
                    self.assertNotIn("http_parse", path.read_text(encoding="utf-8", errors="ignore"),
                                     str(path))
    # @scenario quality/retire-nexigen-hub#Five remaining fuzz targets stay registered
    def test_five_remaining_fuzz_targets_stay_registered(self) -> None:
        expected = {"eds_sdo", "nxrec_reader", "mcap_chunk", "settings_json",
                    "schema_descriptor"}
        status = read("cmake/check_fuzz_status.py")
        self.assertIn('TARGETS = ("eds_sdo", "nxrec_reader", "mcap_chunk", "settings_json",\n'
                      '           "schema_descriptor")', status)
        script = read("scripts/run-fuzz-matrix.sh")
        for target in expected:
            self.assertIn(f'"{target}:nexigen_{target}_fuzz"', script)
        self.assertNotIn("http_parse", script)
        self.assertIn("for target in eds_sdo nxrec_reader mcap_chunk settings_json schema_descriptor;",
                      read(".github/workflows/ci.yml"))
        self.assertEqual(run("cmake/check_fuzz_status.py", "--self-test").returncode, 0)
    # @scenario quality/retire-nexigen-hub#Fuzz contract and docs move from six to five
    def test_fuzz_contract_and_docs_move_to_five(self) -> None:
        spec = read("openspec/specs/quality/definition-of-done/spec.md")
        self.assertIn("Five fuzz targets SHALL exist: CANopen SDO/EDS, the nxrec/nxvid "
                      "reader, MCAP\nchunk decoding, settings JSON and schema descriptors.",
                      spec)
        self.assertIn("all five targets build and replay their committed corpora", spec)
        fuzz_readme = read("tests/fuzz/README.md")
        self.assertTrue(fuzz_readme.startswith("# Fuzz targets\n\nFive libFuzzer targets"))
        self.assertNotIn("http_parse", fuzz_readme)
        self.assertNotIn("Six libFuzzer", fuzz_readme)
        for relative in ("README.md", "docs/agents/quality-gates.md",
                         "docs/project-brief.md", "docs/project-overview-rus.md",
                         "docs/architecture.md"):
            text = read(relative)
            self.assertNotRegex(text, r"[Ss]ix fuzz|6 fuzz|шесть fuzz|6 fuzz-цел")
        self.assertIn("nexigen_eds_sdo_fuzz", read("README.md"))
    # @scenario quality/retire-nexigen-hub#Removed parser leaves clean public and JSON evidence
    def test_removed_parser_leaves_clean_public_and_json_evidence(self) -> None:
        self.assertIn("ok (480 public header(s), 0 listed)",
                      gate("check_public_surface.py"))
        self.assertIn("209 header(s)", gate("check_json_free.py"))
        self.assertEqual(len(table_rows("cmake/json-free-headers.txt")), 209)
        self.assertNotIn("http_parse", read("cmake/json-free-headers.txt"))
        self.assertNotIn("http_parse", read("cmake/header-cost-sample.txt"))
        self.assertNotIn("http_parse", read("quality/header-cost.tsv"))
        output = gate("check_build_budget.py")
        self.assertIn("480 public header(s)", output)
        self.assertIn("json reach 1.5% (7 of 480 headers)", output)
        self.assertIn("json direct 6 of 480 headers", output)
    # @scenario quality/retire-nexigen-hub#Build-budget rows equal measured post-hub values
    def test_build_budget_rows_equal_measured_post_hub_values(self) -> None:
        output = gate("check_build_budget.py")
        for token in ("480 public header(s)", "480 headers / 557 cpp",
                      "json reach 1.5% (7 of 480 headers)",
                      "json direct 6 of 480 headers", "0 closure(s) over 50"):
            self.assertIn(token, output)
        rows = {row[0]: row for row in table_rows("quality/build-budget.tsv")}
        self.assertEqual(rows["public_headers"][1:3], ["480", "480"])
        self.assertEqual(rows["header_ratio"][1:3], ["0.8617594254937163", "0.8617594254937163"])
        self.assertEqual(rows["json_reach_share"][1:3], ["1.5", "1.5"])
        self.assertEqual(rows["json_direct_carriers"][1:3], ["6", "6"])
        self.assertEqual(rows["header_closure_over_50"][1:3], ["0", "0"])
        self.assertEqual(rows["public_headers"][4], "0133-retire-nexigen-hub.md")
        self.assertEqual(rows["json_reach_share"][4], "0133-retire-nexigen-hub.md")
        self.assertEqual(rows["header_ratio"][4], "0145-decompose-tool-monoliths-wave2.md")
        self.assertEqual(run("cmake/check_build_budget.py", "--self-test").returncode, 0)
    # @scenario quality/retire-nexigen-hub#ADR-backed ratchet row retirement is fail-closed
    def test_adr_backed_ratchet_retirement_is_fail_closed(self) -> None:
        self.assertIn("68 gates accepted", gate("check_ratchet.py"))
        self.assertEqual(run("cmake/check_ratchet.py", "--self-test").returncode, 0)
        ratchet = table_rows("quality/ratchet.tsv")
        self.assertEqual(len(ratchet), 68)
        self.assertFalse(any(row[0] == "coverage.module" and row[1] == "hub"
                             for row in ratchet))
        self.assertFalse(any(row[0] == "traceability.scenario" and row[1] == "hub"
                             for row in ratchet))
        adr = read("docs/adr/0133-retire-nexigen-hub.md")
        for token in ("coverage.module hub", "traceability.scenario hub", "**Status:** Accepted"):
            self.assertIn(token, adr)
        with tempfile.TemporaryDirectory(prefix="nexigen-ratchet-") as tmp:
            root = Path(tmp)
            (root / "quality").mkdir()
            (root / "docs" / "adr").mkdir(parents=True)
            header = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
            baseline = header + "coverage.total\t-\t90.0\t90.0\t-\t-\n" \
                "coverage.module\thub\t97.5\t97.5\t-\t-\n"
            current = header + "coverage.total\t-\t90.0\t90.0\t-\t-\n"
            risk = "# capability\ttier\tfloor\treason\n"
            (root / "quality" / "ratchet.tsv").write_text(current, encoding="utf-8")
            (root / "baseline.tsv").write_text(baseline, encoding="utf-8")
            (root / "quality" / "traceability-risk.tsv").write_text(risk, encoding="utf-8")
            (root / "risk-base.tsv").write_text(risk, encoding="utf-8")
            args = ("--root", str(root), "--baseline", str(root / "baseline.tsv"),
                    "--risk-file", str(root / "quality/traceability-risk.tsv"),
                    "--risk-baseline", str(root / "risk-base.tsv"))
            (root / "docs" / "adr" / "0001-retire.md").write_text(
                "- **Status:** Accepted\nRetires `coverage.module hub`.\n", encoding="utf-8")
            accepted = run("cmake/check_ratchet.py", *args)
            self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
            (root / "docs" / "adr" / "0001-retire.md").write_text(
                "- **Status:** Proposed\nRetires `coverage.module hub`.\n", encoding="utf-8")
            proposed = run("cmake/check_ratchet.py", *args)
            self.assertEqual(proposed.returncode, 1, proposed.stdout + proposed.stderr)
            self.assertIn("coverage.module hub was removed", proposed.stdout)
            (root / "docs" / "adr" / "0001-retire.md").write_text(
                "- **Status:** Accepted\nRetires `coverage.module hub_extra`.\n", encoding="utf-8")
            partial = run("cmake/check_ratchet.py", *args)
            self.assertEqual(partial.returncode, 1, partial.stdout + partial.stderr)
            self.assertIn("coverage.module hub was removed", partial.stdout)
    # @scenario quality/retire-nexigen-hub#Traceability and risk registries drop hub capabilities
    def test_traceability_and_risk_registries_drop_hub(self) -> None:
        self.assertIn("253 capabilities bound", gate("check_traceability.py"))
        self.assertIn("5468 bound scenario(s)", gate("gen_scenario_map.py", "--check"))
        self.assertIn("68 gates accepted; 253 risk floors accepted", gate("check_ratchet.py"))
        risk = table_rows("quality/traceability-risk.tsv")
        self.assertEqual(len(risk), 253)
        tiers = {tier: sum(1 for row in risk if row[1] == tier)
                 for tier in ("critical", "standard", "low")}
        self.assertEqual(tiers, {"critical": 103, "standard": 100, "low": 50})
        self.assertFalse(any(row[0].startswith("hub/") for row in risk))
        trace = table_rows("quality/traceability.tsv")
        self.assertFalse(any(row[0].startswith("hub/") for row in trace))
        new_risk = [row for row in risk if row[0] == CAPABILITY]
        self.assertEqual(new_risk[0][1:3], ["standard", "100.0"])
        new_trace = [row for row in trace if row[0] == CAPABILITY]
        self.assertIn("nexigen_retire_nexigen_hub_test", new_trace[0][1])
        mapped = [row for row in table_rows("quality/scenario-map.tsv") if row[0] == CAPABILITY]
        self.assertEqual((len(mapped), len(table_rows("quality/scenario-map.tsv"))), (20, 5468))
    # @scenario quality/retire-nexigen-hub#Supporting quality evidence is refreshed without stale hub rows
    def test_supporting_quality_evidence_is_refreshed(self) -> None:
        for fixture in ("tests/quality/fixtures/configure-baseline-com.tsv",
                        "tests/quality/fixtures/configure-baseline-nocom.tsv"):
            text = read(fixture)
            self.assertNotIn("nexigen_hub", text)
            self.assertNotIn("src/hub", text)
        sample = read("cmake/measure_build_budget.py")
        self.assertNotIn("src/hub", sample)
        self.assertIn("src/exec/instance/instance_lifecycle.cpp", sample)
        self.assertEqual(len(re.findall(r'"[^"]+\.cpp"',
                                         re.search(r"SAMPLE = \((.*?)\)", sample, re.S).group(1))), 5)
        self.assertNotIn("hub", read("quality/shim-budget.tsv"))
        tidy = table_rows("cmake/tidy-baseline.tsv")
        self.assertEqual((len(tidy), sum(int(row[2]) for row in tidy)), (79, 230))
        self.assertFalse(any("tests/hub" in row[0] for row in tidy))
        cost_lines = [line for line in read("quality/header-cost.tsv").splitlines() if line]
        self.assertTrue(cost_lines[0].startswith(
            "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5"))
        rows = [line.split("\t") for line in cost_lines[2:]]
        self.assertEqual(len(rows), 48)
        self.assertTrue(all(len(row) == 9 for row in rows))
        for row in rows:
            self.assertNotIn("hub/", row[0])
            self.assertLess(float(row[1]), 5000.0, row[0])
            self.assertLess(float(row[2]), 5000.0, row[0])
            self.assertLess(float(row[3]), 5000.0, row[0])
        sample_rows = [line for line in read("cmake/header-cost-sample.txt").splitlines()
                       if line and not line.startswith("#")]
        self.assertEqual(len(sample_rows), 48)
        self.assertFalse(any(line.startswith("hub/") for line in sample_rows))
        self.assertEqual(run("cmake/measure_header_cost.py", "--self-test").returncode, 0)
        self.assertEqual(run("tests/quality/measurement_calibration_test.py").returncode, 0)
    # @scenario quality/retire-nexigen-hub#Active specs and diagrams are hub-free and strict-valid
    def test_active_specs_and_diagrams_are_hub_free(self) -> None:
        self.assertIn("ok (18 modules", gate("check_architecture_docs.py"))
        self.assertTrue((ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file())
        self.assertFalse((ROOT / "openspec/specs/hub").exists())
        spec = read("openspec/specs/quality/definition-of-done/spec.md")
        self.assertIn("Five fuzz targets", spec)
        architecture = read("docs/architecture.md")
        self.assertNotIn("nexigen::hub", architecture)
        self.assertNotIn("nexigen_hub", architecture)
        self.assertNotIn("HUB[", architecture)
        self.assertNotIn("hub<br/>", architecture)
        self.assertIn("nexigen-observe", architecture)
        self.assertIn("| `modules` | 18 |" if archived_change() else "| `modules` | 18 |",
                      architecture)
        facts_block = gate("check_architecture_docs.py", "--show-facts")
        for token in ("modules: 18", "headers_total: 534", "headers_public: 480",
                      "headers_detail: 54", "source_cpp: 276", "cli_tools: 22",
                      "capabilities: 253", "requirements: 1940", "scenarios: 5975"):
            self.assertIn(token, facts_block)
    # @scenario quality/retire-nexigen-hub#Active prose and navigation have no broken hub references
    def test_active_prose_and_navigation_have_no_hub_links(self) -> None:
        self.assertIn("ok", gate("check_docs_links.py"))
        self.assertIn("ok", gate("check_quality_gates_docs.py"))
        self.assertFalse((ROOT / "docs/nexigen-hub.md").exists())
        self.assertFalse((ROOT / "docs/articles/hub.md").exists())
        self.assertNotIn("articles/hub.md", read("mkdocs.yml"))
        for relative in ("README.md", "docs/architecture.md", "docs/project-brief.md",
                         "docs/project-overview.md", "docs/project-overview-rus.md",
                         "docs/agents/quality-gates.md", "docs/agents/architecture-rules.md",
                         "docs/articles/platform.md", "docs/articles/logging.md"):
            text = read(relative)
            self.assertNotIn("nexigen-hub.md", text, relative)
            self.assertNotIn("articles/hub.md", text, relative)
            self.assertNotIn("(hub.md)", text, relative)
        for relative in ("README.md", "docs/architecture.md", "docs/project-brief.md",
                         "docs/project-overview.md", "docs/project-overview-rus.md",
                         "docs/articles/platform.md", "docs/articles/logging.md"):
            text = read(relative)
            self.assertNotIn("nexigen-hub", text, relative)
            self.assertNotIn("nexigen::hub", text, relative)
            self.assertNotIn("nexigen_hub", text, relative)
        observe = read("docs/observe.md")
        self.assertIn("sole observability console", observe)
        self.assertIn("nexigen-hub", observe)  # explicit retired-dependency note
        self.assertNotIn("does not link `nexigen_probe_protocol`, any probe binary,\n"
                         "or `nexigen_hub`", observe)
    # @scenario quality/retire-nexigen-hub#TODO keeps historical status and drops the hub dashboard item
    def test_todo_keeps_history_and_drops_hub_dashboard_item(self) -> None:
        todo = read("TODO.md")
        self.assertIn("2026-12-25, superseded", todo)
        self.assertIn("Остаточные риски после", todo)
        self.assertNotIn("- [ ] Полноценный пульт управления (дашборд) для `nexigen-hub`",
                         todo)
        self.assertNotRegex(todo, r"- \[ \][^\n]*nexigen-hub")
        self.assertIn("P0-3", todo)
        self.assertIn("Wave 3", todo)
        self.assertIn("1.5 %", todo)
        self.assertIn("7 / 480", todo)
        spec = read("openspec/specs/quality/quick-architecture-hygiene/spec.md")
        self.assertIn("retired `nexigen-hub` dashboard item is absent", spec)
        hygiene = read("tests/quality/quick_architecture_hygiene_test.py")
        self.assertNotIn('self.assertIn("nexigen-hub", unchecked[0])', hygiene)
        self.assertEqual(run_test_suite_in_process(
            "tests/quality/quick_architecture_hygiene_test.py").returncode, 0)
    # @scenario quality/retire-nexigen-hub#Preserved contracts and observability tool stay unchanged
    def test_preserved_contracts_and_observe_stay_unchanged(self) -> None:
        self.assertIn("ok (480 public header(s), 0 listed)",
                      gate("check_public_surface.py"))
        self.assertIn("ok", gate("check_public_surface.py", "--report"))
        self.assertIn("ok (14 contract(s))",
                      gate("check_contract_compatibility.py", "--report"))
        self.assertIn("28 schema(s)",
                      gate("check_json_schema_compatibility.py"))
        self.assertIn("types=72, members=258",
                      gate("check_config_api.py", "--report"))
        self.assertIn("ok", gate("check_host_metrics_catalog.py"))
        self.assertIn("ok", gate("check_host_facts.py"))
        guard = read("tools/nexigen-observe/tests/guard_test.sh")
        self.assertIn("nexigen_hub", guard)
        self.assertIn("forbidden probe/hub", guard)
        observe_cmake = read("tools/nexigen-observe/CMakeLists.txt")
        self.assertNotIn("nexigen_hub", observe_cmake)
        self.assertTrue((ROOT / "tests/quality/fixtures/configure-baseline-com.tsv").is_file())
        self.assertIn("tool-local", read("docs/observe.md").lower())
    # @scenario quality/retire-nexigen-hub#Retirement test and CTest bind all twenty scenarios
    def test_retirement_test_and_ctest_bind_twenty_scenarios(self) -> None:
        path = Path(__file__)
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        names = headings(spec_path())
        self.assertEqual(len(names), 20)
        declared = annotations(path)
        self.assertEqual(len(declared), 20)
        self.assertEqual(set(declared), set(names))
        self.assertEqual(len(declared), len(set(declared)))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_retire_nexigen_hub_test"), 4)
        self.assertIn("tests/quality/retire_nexigen_hub_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        self.assertIn("nexigen_retire_nexigen_hub_test",
                      read("quality/traceability.tsv"))
    # @scenario quality/retire-nexigen-hub#ADR traceability and facts record the retirement
    def test_adr_traceability_and_facts_record_retirement(self) -> None:
        self.assertIn("ok", gate("check_architecture_docs.py"))
        adr = read("docs/adr/0133-retire-nexigen-hub.md")
        for token in ("**Status:** Accepted", "**Date:** 2026-12-29",
                      "0133-retire-nexigen-hub.md", "nexigen::hub", "http_parse"):
            if token == "0133-retire-nexigen-hub.md":
                self.assertIn(token, read("docs/adr/README.md"))
            else:
                self.assertIn(token, adr)
        self.assertIn("253 capabilities bound", gate("check_traceability.py"))
        self.assertIn("5468 bound scenario(s)", gate("gen_scenario_map.py", "--check"))
        mapped = [row for row in table_rows("quality/scenario-map.tsv") if row[0] == CAPABILITY]
        self.assertEqual((len(mapped), len(table_rows("quality/scenario-map.tsv"))), (20, 5468))
        observed = facts()
        self.assertEqual(observed["adrs"], "146")
        self.assertEqual(observed["archived_changes"], "442")
        self.assertEqual(observed["capabilities"], "253")
        self.assertEqual(observed["requirements"], "1940")
        self.assertEqual(observed["scenarios"], "5975")
    # @scenario quality/retire-nexigen-hub#Final sequential verification passes without lowering
    def test_final_sequential_verification_contract_without_lowering(self) -> None:
        matrix = table_rows("quality/test-matrix.tsv")
        self.assertEqual(len(matrix), 8)
        runner = read("scripts/run-test-matrix.sh")
        self.assertIn("-j 64", runner)
        self.assertIn("sequential", runner.lower())
        validator = read("scripts/validate.sh")
        self.assertIn("coverage-com", validator)
        budget = {row[0]: row for row in table_rows("quality/build-budget.tsv")}
        self.assertEqual(budget["public_headers"][1:3], ["480", "480"])
        self.assertEqual(budget["header_ratio"][1:3], ["0.8617594254937163", "0.8617594254937163"])
        self.assertEqual(budget["json_reach_share"][1:3], ["1.5", "1.5"])
        ratchet = { (row[0], row[1]): row for row in table_rows("quality/ratchet.tsv") }
        self.assertNotIn(("coverage.module", "hub"), ratchet)
        self.assertNotIn(("traceability.scenario", "hub"), ratchet)
        self.assertGreaterEqual(float(ratchet[("coverage.total", "-")][2]), 96.6)
        self.assertGreaterEqual(float(ratchet[("traceability.scenario", "-")][2]), 68.48)
        self.assertNotIn("hub", read("cmake/Coverage.cmake"))
        self.assertGreaterEqual(len(matrix), 8)
        self.assertIn("eight-cell", read("AGENTS.md"))
    # @scenario quality/retire-nexigen-hub#Single-pass ledger closeout leaves historical records frozen
    def test_single_pass_ledger_closeout_leaves_history_frozen(self) -> None:
        ledger = read("quality/archive-fact-corrections.tsv")
        self.assertTrue(ledger.startswith("#"))
        keys: list[tuple[str, str, str]] = []
        for line in ledger.splitlines():
            if not line or line.startswith("#"):
                continue
            cells = line.split("\t")
            self.assertEqual(len(cells), 16, line)
            if cells[3] == "retire-nexigen-hub":
                keys.append((cells[0], cells[3], cells[1]))
        self.assertEqual(len(keys), len(set(keys)))
        helper = run("cmake/record_archive_fact_corrections.py", "--help")
        self.assertEqual(helper.returncode, 0, helper.stdout + helper.stderr)
        self.assertIn("--successor", helper.stdout)
        self.assertIn("--date", helper.stdout)
        self.assertTrue((ROOT / "cmake/record_archive_fact_corrections.py").is_file())
        own = [l.split("\t")[3] for l in ledger.splitlines() if "\t" in l
               and l.split("\t")[3] == "retire-nexigen-hub"]
        if archived_change():
            self.assertTrue(own)
        else:
            self.assertFalse(own)
        for archive in ("2026-12-29-close-wide-header-closures",
                        "2026-12-28-close-public-surface-exceptions"):
            facts_file = ROOT / "openspec/changes/archive" / archive / "expected-facts.tsv"
            if facts_file.is_file():
                self.assertTrue(facts_file.read_text(encoding="utf-8").startswith("#"))
if __name__ == "__main__":
    unittest.main()
