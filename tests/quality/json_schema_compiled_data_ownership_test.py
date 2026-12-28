#!/usr/bin/env python3
"""Ownership and closeout scenario tests for quality/json-schema-compiled-data.

Scenarios 13-20 (CMake targets, conformance, configure baselines, coverage
exclusions, behavior, surface/build budget, traceability/facts and final
verification). Shared helpers live in the support module (ADR 0127).
"""

from __future__ import annotations

import fnmatch
import sys
import unittest
from pathlib import Path

from json_schema_compiled_data_support import (
    BASELINE_PROFILE_SHA,
    CAPABILITY,
    CMAKE,
    EXCLUSIONS,
    MANIFEST,
    PAIRS,
    ROOT,
    assert_selftest,
    manifest_rows,
    pair_paths,
    profile_map,
    read,
    run_gate,
    run_script,
)


class JsonSchemaCompiledDataOwnershipTest(unittest.TestCase):
    def test_existing_owner_targets_compile_generated_units(self) -> None:
        # @scenario quality/json-schema-compiled-data#Existing owner targets compile generated units
        expectations = {
            "src/app/CMakeLists.txt": ("nexigen_app",
                                       "generated/json_schema_validation.cpp"),
            "src/chrono/CMakeLists.txt": ("nexigen_chrono",
                                          "generated/json_schema_validation.cpp"),
            "src/exec/CMakeLists.txt": ("nexigen_exec_manifest",
                                        "generated/json_schema_validation.cpp"),
            "src/logging/CMakeLists.txt": ("nexigen_logging",
                                           "generated/json_schema_validation.cpp"),
            "src/metrics/CMakeLists.txt": ("nexigen_metrics",
                                           "generated/json_schema_validation.cpp"),
            "src/recorder/CMakeLists.txt": ("nexigen_recorder",
                                            "generated/json_schema_validation.cpp"),
            "src/tracing/CMakeLists.txt": ("nexigen_tracing",
                                           "generated/json_schema_validation.cpp"),
            "tools/nexigen-observe/CMakeLists.txt": (
                "nexigen_observe_model", "src/generated/json_schema_validation.cpp"),
            "tools/nexigen-probe/CMakeLists.txt": (
                "NEXIGEN_PROBE_CORE_SOURCES",
                "src/generated/json_schema_validation.cpp"),
        }
        for cmake_path, (marker, source) in expectations.items():
            text = read(cmake_path)
            self.assertIn(marker, text, cmake_path)
            self.assertIn(source, text, cmake_path)
            self.assertIn("nexigen_core", text, cmake_path)
        com_cmake = read("src/com/CMakeLists.txt")
        self.assertIn("GLOB_RECURSE NEXIGEN_COM_SOURCES", com_cmake)
        self.assertTrue((ROOT / "src/com/generated/json_schema_validation.cpp").is_file())
        self.assertNotIn("generated/json_schema_validation.cpp", com_cmake)
        for path in list((ROOT / "src").rglob("CMakeLists.txt")) + [
                ROOT / "tools/nexigen-observe/CMakeLists.txt",
                ROOT / "tools/nexigen-probe/CMakeLists.txt"]:
            self.assertNotIn("generated/json_schema_validation.hpp",
                             path.read_text(encoding="utf-8"), str(path))
        self.assertEqual(read("cmake/layering.tsv").count("json-schema"), 0)
        self.assertNotIn("add_library(nexigen_json_schema_compiled_data",
                         read("tests/CMakeLists.txt"))

    def test_conformance_targets_resolve_generated_units(self) -> None:
        # @scenario quality/json-schema-compiled-data#Conformance targets resolve generated units in COM-free and tools-off builds
        tests_cmake = read("tests/CMakeLists.txt")
        conformance = tests_cmake[tests_cmake.index(
            "add_executable(nexigen_json_schema_conformance_tests"):]
        self.assertIn("${PROJECT_SOURCE_DIR}/src/com/generated/"
                      "json_schema_validation.cpp", conformance)
        self.assertIn("${PROJECT_SOURCE_DIR}/tools/nexigen-observe/src/generated/"
                      "json_schema_validation.cpp", conformance)
        self.assertIn("${PROJECT_SOURCE_DIR}/tools/nexigen-probe/src/generated/"
                      "json_schema_validation.cpp", conformance)
        self.assertIn("target_link_libraries(nexigen_json_schema_conformance_tests "
                      "PRIVATE nexigen_probe_core)", conformance)
        self.assertIn("if(NEXIGEN_BUILD_PROBE)", conformance)
        self.assertIn("else()", conformance)
        observe_cmake = read("tools/nexigen-observe/CMakeLists.txt")
        self.assertIn("../nexigen-probe/src/generated/json_schema_validation.cpp",
                      observe_cmake)
        self.assertIn("nexigen_probe_core", observe_cmake)
        self.assertIn("src/generated/json_schema_validation.cpp",
                      observe_cmake.split("add_library(nexigen_observe_model")[1]
                      .split(")", 1)[0])
        main_tests = read("tests/contracts/json_schema_conformance_test.cpp")
        for owner in ("app", "chrono", "com", "exec", "logging", "metrics",
                      "recorder", "tracing"):
            self.assertIn(f"src/{owner}/generated/json_schema_validation.hpp",
                          main_tests)
        observe_tests = read(
            "tools/nexigen-observe/tests/json_schema_conformance_test.cpp")
        for owner in ("app", "chrono", "exec", "logging", "metrics",
                      "recorder", "tracing"):
            self.assertIn(f"src/{owner}/generated/json_schema_validation.hpp",
                          observe_tests)
        for text in (main_tests, observe_tests):
            self.assertIn("tools/nexigen-observe/src/generated/"
                          "json_schema_validation.hpp", text)
            self.assertIn("tools/nexigen-probe/src/generated/"
                          "json_schema_validation.hpp", text)

    def test_configure_baselines_match_generated_units(self) -> None:
        # @scenario quality/json-schema-compiled-data#Configure baselines match generated units
        com_fixture = read("tests/quality/fixtures/configure-baseline-com.tsv")
        nocom_fixture = read("tests/quality/fixtures/configure-baseline-nocom.tsv")
        module_sources = {
            "app": "src/app/generated/json_schema_validation.cpp",
            "chrono": "src/chrono/generated/json_schema_validation.cpp",
            "exec_manifest": "src/exec/generated/json_schema_validation.cpp",
            "logging": "src/logging/generated/json_schema_validation.cpp",
            "metrics": "src/metrics/generated/json_schema_validation.cpp",
            "recorder": "src/recorder/generated/json_schema_validation.cpp",
            "tracing": "src/tracing/generated/json_schema_validation.cpp",
        }
        for fixture, label in ((com_fixture, "com"), (nocom_fixture, "nocom")):
            for target, source in module_sources.items():
                row = next(line for line in fixture.splitlines()
                           if line.startswith(f"nexigen_{target}\tSTATIC_LIBRARY\tSOURCES\t"))
                self.assertIn("${SOURCE}/" + source, row, label)
            self.assertNotIn("nexigen_probe_core\tSTATIC_LIBRARY\tSOURCES",
                             fixture, label)
        self.assertIn("${SOURCE}/src/com/generated/json_schema_validation.cpp",
                      com_fixture)
        self.assertIn("src/generated/json_schema_validation.cpp", com_fixture)
        self.assertNotIn("${SOURCE}/src/com/generated/json_schema_validation.cpp",
                         nocom_fixture)
        self.assertNotIn("nexigen_observe_model\tSTATIC_LIBRARY\tSOURCES",
                         nocom_fixture)
        self.assertEqual(run_script("cmake/check_configure_baseline.py",
                                    str(ROOT / "tests/quality/fixtures/"
                                        "configure-baseline-nocom.tsv"),
                                    str(ROOT / "tests/quality/fixtures/"
                                        "configure-baseline-nocom.tsv"),
                                    "--label", "nocom").returncode, 0)
        self.assertEqual(run_script("cmake/check_configure_baseline.py",
                                    str(ROOT / "tests/quality/fixtures/"
                                        "configure-baseline-com.tsv"),
                                    str(ROOT / "tests/quality/fixtures/"
                                        "configure-baseline-com.tsv"),
                                    "--label", "com").returncode, 0)
        packaging = read("tests/packaging/packaging_contract_test.py")
        self.assertIn("install", packaging.lower())

    def test_coverage_excludes_compiled_generated_units(self) -> None:
        # @scenario quality/json-schema-compiled-data#Coverage excludes compiled generated units with valid reasons
        text = read(EXCLUSIONS)
        self.assertNotIn("json_schema_validation.hpp", text)
        self.assertIn("src/*/generated/json_schema_validation.cpp", text)
        self.assertIn("tools/*/src/generated/json_schema_validation.cpp", text)
        for line in text.splitlines():
            if line.startswith("#") or not line.strip():
                continue
            pattern, reason = line.split("\t")
            if "json_schema_validation.cpp" in pattern:
                self.assertIn("ADR 0110/0126", reason)
                self.assertIn("generated", reason.lower())
        sys.path.insert(0, str(CMAKE))
        import coverage_report  # noqa: E402
        entries, errors = coverage_report.parse_exclusions(text)
        self.assertEqual(errors, [])
        patterns = [pattern for pattern, _reason in entries]
        self.assertIn("src/*/generated/json_schema_validation.cpp", patterns)
        self.assertIn("tools/*/src/generated/json_schema_validation.cpp", patterns)
        samples = [
            "src/app/generated/json_schema_validation.cpp",
            "tools/nexigen-probe/src/generated/json_schema_validation.cpp",
        ]
        for sample in samples:
            self.assertTrue(any(fnmatch.fnmatch(sample, pattern)
                                for pattern in patterns), sample)
        for stale in (
                "src/app/generated/json_schema_validation.hpp",
                "tools/nexigen-observe/src/generated/json_schema_validation.hpp"):
            self.assertFalse(any(fnmatch.fnmatch(stale, pattern)
                                 for pattern in patterns), stale)

    def test_validation_behavior_and_profile_semantics_stay_byte_equivalent(self) -> None:
        # @scenario quality/json-schema-compiled-data#Validation behavior and profile semantics stay byte-equivalent
        compatibility = run_gate("check_json_schema_compatibility.py", "--report")
        for token in ("schemas=28", "config=24", "valid_examples=62",
                      "invalid_examples=114", "migration_candidates=0"):
            self.assertIn(token, compatibility)
        coverage = run_gate("check_json_schema_field_coverage.py", "--report")
        for token in ("paths=1141", "rows=2365", "probes=76"):
            self.assertIn(token, coverage)
        generated = run_gate("check_json_contract_generated.py", "--report")
        for token in ("nodes=1073", "fields=803", "required=299",
                      "production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9",
                      "production_engine_copies=0"):
            self.assertIn(token, generated)
        enforcement = run_gate("check_json_schema_enforcement.py", "--report")
        for token in ("profiles=26", "config_schemas=24", "validators_checked=50",
                      "normalizers_checked=1", "profile_version=1"):
            self.assertIn(token, enforcement)
        rows = manifest_rows()
        actual = {
            (row["owner"], row["schema"], row["profile"]): row["sha256"]
            for row in rows
        }
        self.assertEqual(actual, BASELINE_PROFILE_SHA)
        facade = read("include/nexigen/core/json_field.hpp")
        self.assertIn("char path[256]{};", facade)
        self.assertIn("char keyword[64]{};", facade)
        self.assertIn("kMaxRefDepth = 512U", facade)
        self.assertTrue((ROOT / "tests/contracts/fixtures/parity/manifest.tsv").is_file())

    def test_surface_and_build_budget_update_only_for_compiled_units(self) -> None:
        # @scenario quality/json-schema-compiled-data#Surface and build budget update only for compiled generated units
        budget = run_gate("check_build_budget.py")
        self.assertIn("494 public header(s)", budget)
        self.assertIn("header ratio 0.946 (494 headers / 522 cpp)", budget)
        self.assertIn("json reach 1.4% (7 of 494 headers)", budget)
        self.assertIn("json direct 6 of 494 headers", budget)
        self.assertIn("0 closure(s) over 50", budget)
        row = next(line for line in read("quality/build-budget.tsv").splitlines()
                   if line.startswith("header_ratio\t"))
        cells = row.split("\t")
        self.assertEqual(cells[1], "0.946360153256705")
        self.assertEqual(cells[2], "0.946360153256705")
        self.assertEqual(cells[4], "0131-close-public-surface-exceptions.md")
        self.assertIn("219 header(s)", run_gate("check_json_free.py"))
        facts = run_gate("check_architecture_docs.py", "--show-facts")
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))) +
                         len(list((ROOT / "tools").rglob("*.cpp"))), 522)
        self.assertIn("modules: 19", facts)
        self.assertIn("headers_total: 548", facts)
        self.assertIn("headers_public: 494", facts)
        self.assertIn("headers_detail: 54", facts)
        self.assertIn("source_cpp: 283", facts)
        self.assertIn("cli_tools: 23", facts)
        self.assertIn("platform-contracts: ok (14 contract(s))",
                      run_gate("check_contract_compatibility.py", "--report"))
        self.assertEqual(len([line for line in read(
            "cmake/public-surface.tsv").splitlines()
            if line and not line.startswith("#")]), 0)
        run_gate("check_header_size.py")
        run_gate("check_header_closure.py")

    def test_traceability_facts_and_documentation_bind_the_change(self) -> None:
        # @scenario quality/json-schema-compiled-data#Traceability, facts and documentation bind the change
        traceability = read("quality/traceability.tsv")
        row = next((line for line in traceability.splitlines()
                    if line.startswith(CAPABILITY + "\t")), "")
        self.assertTrue(row, "missing compiled-data traceability row")
        for test_name in (
                "nexigen_json_schema_compiled_data_test",
                "nexigen_json_schema_conformance_tests",
                "nexigen_json_contract_generated_gate",
                "nexigen_json_schema_enforcement_gate",
                "nexigen_json_schema_runtime_test"):
            self.assertIn(test_name, row)
        risk = read("quality/traceability-risk.tsv")
        risk_row = next((line for line in risk.splitlines()
                         if line.startswith(CAPABILITY + "\t")), "")
        self.assertTrue(risk_row.startswith(f"{CAPABILITY}\tstandard\t100.0\t"),
                        risk_row)
        self.assertIn("20/20", risk_row)
        facts = run_gate("check_architecture_docs.py", "--show-facts")
        closed = (ROOT / "openspec/specs/quality/public-surface-exception-closure/spec.md").is_file()
        expected = {
            "modules": 19, "headers_total": 548, "headers_public": 494,
            "headers_detail": 54, "source_cpp": 283, "cli_tools": 23,
            "adrs": 131, "capabilities": 250 if closed else 248, "requirements": 1942 if closed else 1932, "scenarios": 5956 if closed else 5918, "archived_changes": 423 if closed else 421,
        }
        for key, value in expected.items():
            self.assertIn(f"{key}: {value}", facts, (key, facts))
        for relative in (
                "docs/adr/0126-compiled-schema-data.md",
                "docs/adr/README.md", "CHANGELOG.md", "AGENTS.md",
                "openspec/config.yaml", "GLOSSARY.md", "GLOSSARY_RUS.md",
                "docs/agents/json-schema-production-validation.md",
                "docs/agents/json-schema-enforcement.md",
                "docs/agents/json-schema-conformance.md",
                "docs/agents/json-schemas.md",
                "docs/agents/quality-gates.md",
                "docs/agents/architecture-rules.md",
                "docs/architecture.md", "docs/project-brief.md",
                "docs/project-overview.md", "docs/project-overview-rus.md",
                "docs/agents/config-api.md", "README.md"):
            self.assertIn("0126", read(relative), relative)
        for relative in (
                "docs/adr/0126-compiled-schema-data.md",
                "AGENTS.md", "openspec/config.yaml",
                "docs/agents/json-schema-production-validation.md",
                "docs/agents/json-schema-enforcement.md",
                "docs/agents/json-schema-conformance.md",
                "docs/agents/json-schemas.md",
                "docs/agents/quality-gates.md",
                "docs/agents/architecture-rules.md",
                "docs/architecture.md", "GLOSSARY.md", "GLOSSARY_RUS.md"):
            self.assertIn("json_schema_validation.cpp", read(relative), relative)
        self.assertIn("ADR 0126",
                      read("docs/adr/0126-compiled-schema-data.md"))
        self.assertIn("production_descriptors 3",
                      read("docs/agents/json-schema-production-validation.md"))
        self.assertIn("800", read("docs/agents/quality-gates.md"))
        self.assertIn("8 000", read("docs/agents/quality-gates.md"))
        self.assertEqual(run_script("cmake/check_docs_links.py",
                                    "--root", str(ROOT)).returncode, 0)
        self.assertEqual(run_script("cmake/check_traceability.py",
                                    "--root", str(ROOT)).returncode, 0)
        self.assertEqual(run_script("cmake/gen_scenario_map.py", "--check",
                                    "--root", str(ROOT)).returncode, 0)
        self.assertEqual(run_script("cmake/check_ratchet.py",
                                    "--root", str(ROOT)).returncode, 0)

    def test_final_sequential_verification_and_full_matrix_pass(self) -> None:
        # @scenario quality/json-schema-compiled-data#Final sequential verification and full matrix pass
        scenario_counts = [
            (ROOT / "tests/quality" / name).read_text(encoding="utf-8").count(
                "@scenario " + CAPABILITY + "#")
            for name in ("json_schema_compiled_data_support.py",
                         "json_schema_compiled_data_test.py",
                         "json_schema_compiled_data_ownership_test.py")]
        self.assertEqual(scenario_counts, [0, 12, 8])
        self.assertEqual(sum(scenario_counts), 20)
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        runner = ROOT / "scripts/run-test-matrix.sh"
        self.assertTrue(runner.is_file())
        rows = [line for line in read("quality/test-matrix.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 8)
        self.assertEqual({row.split("\t")[0] for row in rows}, {
            "debug-nocom", "debug-com", "release-nocom", "release-com",
            "tsan-nocom", "tsan-com", "asan-nocom", "asan-com",
        })
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(
            cmake.count("nexigen_json_schema_compiled_data_test"), 4)
        self.assertGreaterEqual(
            cmake.count("nexigen_json_schema_compiled_data_ownership_test"), 4)
        self.assertIn("tests/quality/json_schema_compiled_data_test.py", cmake)
        self.assertIn(
            "tests/quality/json_schema_compiled_data_ownership_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        self.assertIn("scripts/run-test-matrix.sh",
                      read("AGENTS.md"))
        for script in ("cmake/generate_json_schema_contracts.py",
                       "cmake/json_contract_model.py",
                       "cmake/json_contract_compiler.py",
                       "cmake/json_contract_render.py",
                       "cmake/json_contract_guard.py",
                       "cmake/check_json_contract_generated.py",
                       "cmake/check_json_schema_enforcement.py",
                       "cmake/check_configure_baseline.py",
                       "cmake/coverage_report.py"):
            self.assertTrue((ROOT / script).is_file(), script)


if __name__ == "__main__":
    unittest.main()
