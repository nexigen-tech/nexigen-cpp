#!/usr/bin/env python3
"""Scenario tests for quality/json-schema-runtime (ADR 0123)."""

from __future__ import annotations

import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
PRODUCTION_HEADERS = sorted(
    list((ROOT / "src").glob("*/generated/json_schema_validation.hpp"))
    + list((ROOT / "tools").glob("*/src/generated/json_schema_validation.hpp")))
PRODUCTION_SOURCES = sorted(
    list((ROOT / "src").glob("*/generated/json_schema_validation.cpp"))
    + list((ROOT / "tools").glob("*/src/generated/json_schema_validation.cpp")))
ENGINE_TOKENS = (
    "validate_node(",
    "PathBuffer",
    "struct ValidationFailure {",
    "struct SchemaDescriptor {",
    "struct NodeDescriptor {",
    "inline bool validate_descriptor(",
    "kMaxRefDepth",
)
SHARED_INCLUDE = "#include <nexigen/core/json_field.hpp>"
SHARED_ALIAS = (
    "using ValidationFailure = "
    "::nexigen::core::json_schema::ValidationFailure;")


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def run_script(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(ROOT / relative), *args],
        cwd=ROOT, capture_output=True, text=True, check=False, timeout=120)


def run_gate(script: str, *args: str) -> str:
    result = run_script(f"cmake/{script}", "--root", str(ROOT), *args)
    assert result.returncode == 0, (
        f"{script} failed ({result.returncode}):\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def assert_selftest(test_file: str, *methods: str) -> None:
    result = run_script(f"tests/quality/{test_file}",
                        *([f"JsonSchemaEnforcementGateTest.{m}" for m in methods]
                          if test_file == "json_schema_enforcement_gate_test.py"
                          else [f"JsonContractGeneratedGateTest.{m}" for m in methods]))
    assert result.returncode == 0, (
        f"{test_file} {methods} failed:\n{result.stdout}{result.stderr}")


class JsonSchemaRuntimeTest(unittest.TestCase):
    def test_shared_runtime_lives_in_existing_core_header_and_unit(self) -> None:
        # @scenario quality/json-schema-runtime#Shared runtime lives in the existing core header and unit
        header = read("include/nexigen/core/json_field.hpp")
        source = read("src/core/json_field.cpp")
        for token in ("#include <string_view>", "namespace nexigen::core::json_schema",
                      "kNoIndex", "kFlagHasConst", "kFlagHasItems",
                      "kTypeObject", "kTypeNull", "kMaxRefDepth = 512U",
                      "enum class LiteralKind", "struct LiteralDescriptor",
                      "struct PropertyDescriptor", "struct NodeDescriptor",
                      "struct SchemaDescriptor", "struct ValidationFailure",
                      "char path[256]{}", "char keyword[64]{}",
                      "validate_descriptor", "normalize_lowercase_path"):
            self.assertIn(token, header)
        self.assertIn("#include <nexigen/core/json_field.hpp>", source)
        self.assertIn("bool validate_descriptor(", source)
        self.assertIn("void normalize_lowercase_path(", source)
        self.assertLessEqual(len(header.splitlines()), 1000)
        for baseline in ("configure-baseline-com.tsv", "configure-baseline-nocom.tsv"):
            text = read(f"tests/quality/fixtures/{baseline}")
            self.assertIn("${SOURCE}/src/core/json_field.cpp", text)
            for target in ("app", "chrono", "com", "logging", "metrics",
                           "recorder", "tracing"):
                target_rows = [line for line in text.splitlines()
                               if line.startswith(f"nexigen_{target}\t")]
                if not target_rows:
                    self.assertEqual(baseline, "configure-baseline-nocom.tsv")
                    self.assertEqual(target, "com")
                    continue
                self.assertTrue(any("nexigen_core" in line and "LINK_LIBRARIES" in line
                                    for line in target_rows), target_rows)
        for tool in ("nexigen-observe", "nexigen-probe"):
            self.assertIn("nexigen_core", read(f"tools/{tool}/CMakeLists.txt"))

    def test_generated_production_headers_are_declaration_only(self) -> None:
        # @scenario quality/json-schema-runtime#Generated production headers are declaration-only
        self.assertEqual(len(PRODUCTION_HEADERS), 10)
        self.assertEqual(len(PRODUCTION_SOURCES), 10)
        for path in PRODUCTION_HEADERS:
            text = path.read_text(encoding="utf-8")
            self.assertIn(SHARED_INCLUDE, text, str(path))
            self.assertIn(SHARED_ALIAS, text, str(path))
            self.assertIn("namespace nexigen::", text, str(path))
            self.assertIn("generated_json_schema {", text, str(path))
            self.assertRegex(text, r"bool validate_[a-z0-9_]+\(")
            self.assertIn("// ---- schema: ", text, str(path))
            for token in ("constexpr", "namespace detail", "kNodes_", "kSchema_",
                          "kStrings_", "kLiterals_", "validate_descriptor(",
                          "normalize_lowercase_path(", "// node:", "// property:",
                          "noexcept {"):
                self.assertNotIn(token, text, f"{path}: {token}")
            for token in ENGINE_TOKENS:
                self.assertNotIn(token, text, f"{path}: {token}")
        for path in PRODUCTION_SOURCES:
            text = path.read_text(encoding="utf-8")
            self.assertIn('#include "json_schema_validation.hpp"', text, str(path))
            self.assertIn("namespace detail {", text, str(path))
            self.assertIn("constexpr", text, str(path))
            self.assertIn("// fields:", text, str(path))
            self.assertIn("// property:", text, str(path))
            self.assertIn("// node:", text, str(path))
            self.assertRegex(text, r"bool validate_[a-z0-9_]+\(")
            for token in ENGINE_TOKENS:
                self.assertNotIn(token, text, f"{path}: {token}")

    def test_generated_header_volume_drops_below_compact_ceiling(self) -> None:
        # @scenario quality/json-schema-runtime#Generated header volume drops below the compact ceiling
        header_counts = {path: len(path.read_text(encoding="utf-8").splitlines())
                         for path in PRODUCTION_HEADERS}
        unit_counts = {path: len(path.read_text(encoding="utf-8").splitlines())
                       for path in PRODUCTION_SOURCES}
        header_total = sum(header_counts.values())
        unit_total = sum(unit_counts.values())
        self.assertEqual(header_total, 390)
        self.assertEqual(unit_total, 5426)
        self.assertLessEqual(header_total, 800)
        self.assertLessEqual(unit_total, 8000)
        manifest = read("tools/json-contracts/generated/"
                        "json_schema_production_descriptors.tsv")
        self.assertIn("# production_descriptors 3", manifest)
        rows = [line.split("\t") for line in manifest.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 26)
        for row in rows:
            self.assertEqual(len(row), 12)
            self.assertTrue(row[5].endswith("/generated/json_schema_validation.cpp"))
            self.assertRegex(row[11], r"^[0-9a-f]{64}$")
        adr0123 = read("docs/adr/0123-shared-json-schema-runtime.md")
        for token in ("5 446", "11 136", "app 216", "chrono 544", "com 136",
                      "exec 1 306", "logging 1 111", "metrics 489",
                      "recorder 423", "tracing 497", "observe 334", "probe 390"):
            self.assertIn(token, adr0123)
        adr0126 = read("docs/adr/0126-compiled-schema-data.md")
        for token in ("390", "5 426", "5426", "800", "8 000", "8000",
                      "production_descriptors 3"):
            self.assertIn(token, adr0126)

    def test_validation_behavior_and_parity_stay_identical(self) -> None:
        # @scenario quality/json-schema-runtime#Validation behavior and parity stay identical
        compatibility = run_gate("check_json_schema_compatibility.py", "--report")
        for token in ("schemas=28", "config=24", "valid_examples=62",
                      "invalid_examples=114", "migration_candidates=0"):
            self.assertIn(token, compatibility)
        generated = run_gate("check_json_contract_generated.py", "--report")
        for token in ("production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9"):
            self.assertIn(token, generated)
        self.assertIn("nodes=1073", generated)
        self.assertIn("fields=803", generated)
        self.assertIn("required=299", generated)
        self.assertTrue((ROOT / "tests/contracts/fixtures/parity/manifest.tsv").is_file())
        conformance = read("tests/CMakeLists.txt")
        self.assertIn("add_test(NAME nexigen_json_schema_conformance_tests", conformance)

    def test_surface_privacy_and_layering_stay_unchanged(self) -> None:
        # @scenario quality/json-schema-runtime#Surface, privacy and layering stay unchanged
        public = [p for p in (ROOT / "include/nexigen").rglob("*.hpp")
                  if "detail" not in p.relative_to(ROOT / "include/nexigen").parts]
        detail = [p for p in (ROOT / "include/nexigen").rglob("*.hpp")
                  if "detail" in p.relative_to(ROOT / "include/nexigen").parts]
        self.assertEqual((len(public), len(detail), len(public) + len(detail)),
                         (494, 54, 548))
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        modules = sorted(p.name for p in (ROOT / "include/nexigen").iterdir()
                         if p.is_dir())
        self.assertEqual(len(modules), 19)
        cli = [p for p in (ROOT / "tools").iterdir()
               if p.is_dir() and p.name.startswith("nexigen-")]
        self.assertEqual(len(cli), 23)
        budget = run_gate("check_build_budget.py")
        self.assertIn("494 public header(s)", budget)
        self.assertIn("header ratio 0.946 (494 headers / 522 cpp)", budget)
        self.assertIn("219 header(s)", run_gate("check_json_free.py"))
        self.assertEqual(len([line for line in read("cmake/public-surface.tsv").splitlines()
                              if line and not line.startswith("#")]), 0)
        run_gate("check_public_surface.py")
        run_gate("check_header_size.py")
        run_gate("check_layering.py")
        run_gate("check_detail_privacy.py")
        for header in PRODUCTION_HEADERS:
            relative = header.relative_to(ROOT).as_posix()
            self.assertNotIn(relative, read("CMakeLists.txt"))
            for cmake in (ROOT / "src").rglob("CMakeLists.txt"):
                self.assertNotIn("generated/json_schema_validation.hpp",
                                 cmake.read_text(encoding="utf-8"), str(cmake))
            self.assertNotIn(relative, read("cmake/install-surface.tsv")
                             if (ROOT / "cmake/install-surface.tsv").is_file() else "")
        for source in PRODUCTION_SOURCES:
            relative = source.relative_to(ROOT).as_posix()
            self.assertFalse(relative.startswith("include/"))
            self.assertNotIn(relative, read("cmake/install-surface.tsv")
                             if (ROOT / "cmake/install-surface.tsv").is_file() else "")

    def test_failure_layout_and_first_failure_order_are_preserved(self) -> None:
        # @scenario quality/json-schema-runtime#Failure layout and first-failure order are preserved
        header = read("include/nexigen/core/json_field.hpp")
        self.assertIn("char path[256]{};", header)
        self.assertIn("char keyword[64]{};", header)
        source = read("src/core/json_field.cpp")
        self.assertIn("sizeof(failure.path)", source)
        self.assertIn("sizeof(failure.keyword)", source)
        body = source[source.rindex("bool validate_node("):]
        order = ["kFlagHasRef", "check_type_and_literals", "check_number",
                 "check_string", "check_array", "check_object", "check_branches"]
        positions = [body.index(token) for token in order]
        self.assertEqual(positions, sorted(positions))
        for keyword in ("type", "required", "additionalProperties", "enum",
                        "const", "minimum", "maximum", "minLength", "maxLength",
                        "pattern", "minItems", "maxItems", "anyOf", "oneOf"):
            self.assertIn(f'"{keyword}"', source)

    def test_full_partial_manifest_and_lowercase_profiles_match_baseline(self) -> None:
        # @scenario quality/json-schema-runtime#Full, partial, manifest and lowercase profiles match baseline
        profiles = read("quality/json-schema-profiles.tsv")
        rows = [line.split("\t") for line in profiles.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 26)
        self.assertEqual(sum(1 for row in rows if row[1] == "partial"), 24)
        self.assertEqual(sum(1 for row in rows if row[1] == "full"), 1)
        self.assertEqual(sum(1 for row in rows if row[1] == "manifest"), 1)
        self.assertTrue(profiles.startswith("# schema_profiles 1\n"))
        exec_header = read("src/exec/generated/json_schema_validation.hpp")
        exec_source = read("src/exec/generated/json_schema_validation.cpp")
        for token in ("bool validate_recorder_config_manifest(",
                      "void normalize_suite_manifest_full(",
                      "bool validate_suite_manifest_partial("):
            self.assertIn(token, exec_header)
        for token in ("validate_recorder_config_manifest",
                      "normalize_suite_manifest_full",
                      "detail::normalize_lowercase_path",
                      "value, failure, true);", "value, failure, false);",
                      "validate_suite_manifest_partial"):
            self.assertIn(token, exec_source)

    def test_hostile_and_deep_documents_fail_bounded_without_throwing(self) -> None:
        # @scenario quality/json-schema-runtime#Hostile and deep documents fail bounded without throwing
        source = read("src/core/json_field.cpp")
        self.assertIn("kMaxRefDepth", source)
        self.assertIn("if (depth > kMaxRefDepth)", source)
        self.assertIn("sizeof(failure.path) - 1U", source)
        self.assertIn("sizeof(failure.keyword) - 1U", source)
        code_only = "\n".join(line.split("//", 1)[0] for line in source.splitlines())
        self.assertNotRegex(code_only, r"\bthrow\b|\btry\b|\bcatch\b")
        conformance = read("tests/contracts/json_schema_conformance_test.cpp")
        self.assertIn("test_hostile_production_validators", conformance)
        self.assertIn("std::string(4096U, 'x')", conformance)
        self.assertIn("deep = nlohmann::json{{\"nested\"", conformance)
        self.assertIn("JSON_NOEXCEPTION=1",
                      read("tests/quality/fixtures/configure-baseline-com.tsv"))

    def test_hot_paths_runtime_binaries_and_diagnostics_stay_unchanged(self) -> None:
        # @scenario quality/json-schema-runtime#Hot paths, runtime binaries and diagnostics stay unchanged
        source = read("src/core/json_field.cpp")
        source_code = "\n".join(line.split("//", 1)[0]
                                 for line in source.splitlines())
        self.assertNotIn("ifstream", source_code)
        self.assertNotIn("fopen", source_code)
        self.assertNotIn("python", source_code.lower())
        header = read("include/nexigen/core/json_field.hpp")
        self.assertIn("cold-path only", header)
        self.assertIn("must never be reached from a producer", header)
        for path in PRODUCTION_HEADERS + PRODUCTION_SOURCES:
            text = "\n".join(
                line.split("//", 1)[0]
                for line in path.read_text(encoding="utf-8").splitlines())
            self.assertNotIn("ifstream", text)
            self.assertNotIn("python", text.lower())
        conformance = read("tests/contracts/json_schema_conformance_test.cpp")
        self.assertIn("failure.path", conformance)
        self.assertIn("failure.keyword", conformance)
        self.assertIn("JSON_NOEXCEPTION=1",
                      read("tests/quality/fixtures/configure-baseline-nocom.tsv"))

    def test_profile_contract_row_and_source_marker_stay_synchronized(self) -> None:
        # @scenario quality/json-schema-runtime#Profile contract row and source marker stay synchronized
        contracts = run_gate("check_contract_compatibility.py", "--report")
        self.assertIn("platform-contracts: ok (14 contract(s))", contracts)
        self.assertIn("json-schema-profiles owner=tools/nexigen-observe "
                      "kind=json-schema-profiles version=1", contracts)
        row = next(line.split("\t") for line in read("quality/platform-contracts.tsv").splitlines()
                   if line.startswith("json-schema-profiles\t"))
        self.assertEqual(row[3], "1")
        self.assertEqual(row[4], "quality/json-schema-profiles.tsv")
        self.assertEqual(row[5], "schema_profiles 1")
        self.assertIn(row[5], read("quality/json-schema-profiles.tsv"))
        adr = read(f"docs/adr/{row[6]}")
        self.assertIn("Accepted", adr)
        self.assertIn("platform-contracts", adr)
        self.assertIn("json-schema-profiles", adr)
        enforcement = run_gate("check_json_schema_enforcement.py", "--report")
        self.assertIn("profile_version=1", enforcement)
        self.assertIn("profile_contract=json-schema-profiles", enforcement)

    def test_profile_semantic_change_requires_version_bump_and_new_adr(self) -> None:
        # @scenario quality/json-schema-runtime#Profile semantic change requires version bump and new ADR
        assert_selftest("json_schema_enforcement_gate_test.py",
                        "test_profile_baseline_semantic_change_ratchet")

    def test_version_decrease_removal_marker_drift_or_malformed_fails(self) -> None:
        # @scenario quality/json-schema-runtime#Version decrease, removal, marker drift or malformed header fails
        assert_selftest("json_schema_enforcement_gate_test.py",
                        "test_profile_contract_sync_and_version_checks",
                        "test_profile_baseline_semantic_change_ratchet")
        engine = run_script("tests/quality/json_schema_engine_test.py",
                            "JsonSchemaEngineTest.test_profiles_parser_accepts_any_positive_version")
        self.assertEqual(engine.returncode, 0, engine.stdout + engine.stderr)

    def test_existing_26_profile_behavior_and_normalizer_semantics_unchanged(self) -> None:
        # @scenario quality/json-schema-runtime#Existing 26-profile behavior and normalizer semantics are unchanged
        profiles = read("quality/json-schema-profiles.tsv")
        self.assertTrue(profiles.startswith("# schema_profiles 1\n"))
        rows = [line.split("\t") for line in profiles.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 26)
        self.assertEqual({row[0] for row in rows if row[1] == "partial"},
                         {row[0] for row in rows if row[1] != "partial"}
                         | {row[0] for row in rows if row[1] == "partial"})
        exec_header = read("src/exec/generated/json_schema_validation.hpp")
        exec_source = read("src/exec/generated/json_schema_validation.cpp")
        self.assertIn(
            'detail::normalize_lowercase_path(value, '
            'std::string_view("apps[].startup_configs[].dependencies[].state", 45u));',
            exec_source)
        self.assertIn("bool validate_recorder_config_manifest(", exec_header)
        self.assertIn("bool validate_recorder_config_manifest(", exec_source)
        self.assertIn("value, failure, false);", exec_source)

    def test_regeneration_is_deterministic_and_refreshes_all_outputs(self) -> None:
        # @scenario quality/json-schema-runtime#Regeneration is deterministic and refreshes all outputs
        check = run_script("cmake/generate_json_schema_contracts.py",
                           "--root", str(ROOT), "--check")
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)
        self.assertIn("28 schema(s)", check.stdout)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_generated_output_is_deterministic")
        for path in PRODUCTION_HEADERS + PRODUCTION_SOURCES:
            text = path.read_text(encoding="utf-8")
            self.assertNotIn(str(ROOT), text)
            self.assertNotIn("/tmp/", text)
            self.assertIsNone(re.search(r"\d{4}-\d{2}-\d{2}T\d{2}:", text))

    def test_hand_edits_and_engine_reintroduction_fail_closed(self) -> None:
        # @scenario quality/json-schema-runtime#Hand edits and engine reintroduction fail closed
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures",
                        "test_production_drift_check_fails_stale_and_hand_edit")

    def test_shared_runtime_guard_and_report_show_one_runtime_and_zero_engine_copies(self) -> None:
        # @scenario quality/json-schema-runtime#Shared-runtime guard and report show one runtime and zero engine copies
        generated = run_gate("check_json_contract_generated.py", "--report")
        self.assertIn("production_runtime=nexigen/core/json_field.hpp", generated)
        self.assertIn("production_engine_copies=0", generated)
        self.assertIn("production_header_lines=390", generated)
        self.assertIn("production_unit_lines=5426", generated)
        self.assertIn("production_lines=5816", generated)
        self.assertLessEqual(390, 800)
        self.assertLessEqual(5426, 8000)
        generator = "\n".join(read(path) for path in (
            "cmake/generate_json_schema_contracts.py",
            "cmake/json_contract_model.py",
            "cmake/json_contract_compiler.py",
            "cmake/json_contract_render.py",
            "cmake/json_contract_guard.py",
        ))
        self.assertIn("MAX_PRODUCTION_HEADER_LINES = 800", generator)
        self.assertIn("MAX_PRODUCTION_UNIT_LINES = 8000", generator)
        self.assertIn("PRODUCTION_SHARED_RUNTIME_INCLUDE", generator)
        for token in ENGINE_TOKENS:
            self.assertIn(f'"{token}"', generator)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures")

    def test_com_free_tools_off_and_link_graph_configurations_stay_valid(self) -> None:
        # @scenario quality/json-schema-runtime#COM-free, tools-off and link-graph configurations stay valid
        for baseline in ("configure-baseline-com.tsv", "configure-baseline-nocom.tsv"):
            text = read(f"tests/quality/fixtures/{baseline}")
            self.assertIn("${SOURCE}/src/core/json_field.cpp", text)
        self.assertEqual(len(PRODUCTION_HEADERS), 10)
        self.assertEqual(len(PRODUCTION_SOURCES), 10)
        self.assertTrue((ROOT / "tools/nexigen-observe/src/generated/"
                         "json_schema_validation.hpp").is_file())
        self.assertTrue((ROOT / "tools/nexigen-observe/src/generated/"
                         "json_schema_validation.cpp").is_file())
        self.assertTrue((ROOT / "tools/nexigen-probe/src/generated/"
                         "json_schema_validation.hpp").is_file())
        self.assertTrue((ROOT / "tools/nexigen-probe/src/generated/"
                         "json_schema_validation.cpp").is_file())
        for baseline in ("configure-baseline-com.tsv", "configure-baseline-nocom.tsv"):
            text = read(f"tests/quality/fixtures/{baseline}")
            for target in ("app", "chrono", "exec_manifest", "logging", "metrics",
                           "recorder", "tracing"):
                row = next(line for line in text.splitlines()
                           if line.startswith(f"nexigen_{target}\t"
                                              "STATIC_LIBRARY\tSOURCES\t"))
                self.assertIn(
                    f"src/{target if target != 'exec_manifest' else 'exec'}/"
                    "generated/json_schema_validation.cpp", row)
        com_baseline = read("tests/quality/fixtures/configure-baseline-com.tsv")
        self.assertIn("src/com/generated/json_schema_validation.cpp", com_baseline)
        self.assertIn("src/generated/json_schema_validation.cpp", com_baseline)
        self.assertNotIn("nexigen_probe_core\tSTATIC_LIBRARY\tSOURCES",
                         com_baseline)
        for cmake in sorted((ROOT / "src").rglob("CMakeLists.txt")):
            text = cmake.read_text(encoding="utf-8")
            self.assertNotIn("generated/json_schema_validation.hpp", text, str(cmake))
            self.assertNotIn("NEXIGEN_BUILD_PROBE", text, str(cmake))
        run_gate("check_layering.py")
        run_gate("check_link_graph.py")
        run_gate("check_detail_privacy.py")

    def test_traceability_floors_and_facts_record_the_runtime_consolidation(self) -> None:
        # @scenario quality/json-schema-runtime#Traceability, floors and facts record the runtime consolidation
        traceability = read("quality/traceability.tsv")
        row = next((line for line in traceability.splitlines()
                    if line.startswith("quality/json-schema-runtime\t")), "")
        self.assertTrue(row, "missing quality/json-schema-runtime traceability row")
        self.assertIn("nexigen_json_schema_runtime_test", row)
        risk = read("quality/traceability-risk.tsv")
        risk_row = next((line for line in risk.splitlines()
                         if line.startswith("quality/json-schema-runtime\t")), "")
        self.assertTrue(risk_row.startswith(
            "quality/json-schema-runtime\tstandard\t100.0\t"), risk_row)
        self.assertIn("20/20", risk_row)
        self.assertEqual(run_script("cmake/check_traceability.py",
                                    "--root", str(ROOT)).returncode, 0)
        self.assertEqual(run_script("cmake/gen_scenario_map.py", "--check",
                                    "--root", str(ROOT)).returncode, 0)
        self.assertEqual(run_script("cmake/check_ratchet.py",
                                    "--root", str(ROOT)).returncode, 0)
        facts = run_gate("check_architecture_docs.py", "--show-facts")
        closed = (ROOT / "openspec/specs/quality/public-surface-exception-closure/spec.md").is_file()
        wide = (ROOT / "openspec/specs/quality/wide-header-closure/spec.md").is_file()
        expected = {
            "modules": 19, "headers_total": 548, "headers_public": 494,
            "headers_detail": 54, "source_cpp": 283, "cli_tools": 23,
            "capabilities": 250 if wide else 249 if closed else 248,
            "requirements": 1942 if wide else 1937 if closed else 1932,
            "scenarios": 5958 if wide else 5938 if closed else 5918,
            "adrs": 131, "archived_changes": 423 if wide else 422 if closed else 421,
        }
        for key, value in expected.items():
            self.assertIn(f"{key}: {value}", facts, (key, facts))

    def test_adr_rules_and_documentation_record_the_runtime_and_profile_contract(self) -> None:
        # @scenario quality/json-schema-runtime#ADR, rules and documentation record the shared runtime and profile contract
        adr = read("docs/adr/0123-shared-json-schema-runtime.md")
        for token in ("Status:** Accepted", "2026-12-27", "shared", "json_field.hpp",
                      "src/core/json_field.cpp", "json-schema-profiles",
                      "platform-contracts", "Rejected alternatives", "Migration",
                      "Verification", "0.9823182711198428", "5 446", "6 000"):
            self.assertIn(token, adr)
        self.assertIn("0123", read("docs/adr/README.md"))
        rules = read("docs/agents/architecture-rules.md")
        for token in ("nexigen::core::json_schema", "json-schema-profiles",
                      "engine_copies=0", "ADR 0123"):
            self.assertIn(token, rules)
        adr126 = read("docs/adr/0126-compiled-schema-data.md")
        for token in ("Status:** Accepted", "2026-12-28", "390", "5 426",
                      "800", "8 000", "production_descriptors 3",
                      "0.9578544061302682", "Rejected alternatives", "Migration",
                      "Verification"):
            self.assertIn(token, adr126)
        self.assertIn("0126", read("docs/adr/README.md"))
        for relative in (
            "docs/agents/json-schema-production-validation.md",
            "docs/agents/json-schema-enforcement.md",
            "docs/agents/json-schema-conformance.md",
            "docs/agents/json-schemas.md",
            "docs/agents/platform-contracts.md",
            "docs/agents/quality-gates.md",
            "docs/architecture.md",
            "AGENTS.md", "CHANGELOG.md", "GLOSSARY.md", "GLOSSARY_RUS.md",
        ):
            text = read(relative)
            self.assertIn("ADR 0123", text, relative)
            self.assertIn("ADR 0126", text, relative)
        self.assertIn("json-schema-profiles",
                      read("docs/agents/platform-contracts.md"))
        self.assertIn("json_schema_runtime_test",
                      read("docs/agents/quality-gates.md"))
        run_gate("check_docs_links.py")

    def test_final_sequential_verification_and_full_matrix_pass(self) -> None:
        # @scenario quality/json-schema-runtime#Final sequential verification and full matrix pass
        validate = read("scripts/validate.sh")
        self.assertIn("--tier", validate)
        self.assertIn("ci", validate)
        runner = ROOT / "scripts/run-test-matrix.sh"
        self.assertTrue(runner.is_file())
        rows = [line for line in read("quality/test-matrix.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 8)
        configs = {row.split("\t")[0] for row in rows}
        self.assertEqual(configs, {
            "debug-nocom", "debug-com", "release-nocom", "release-com",
            "tsan-nocom", "tsan-com", "asan-nocom", "asan-com",
        })
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_json_schema_runtime_test"), 4)
        self.assertIn("tests/quality/json_schema_runtime_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)


if __name__ == "__main__":
    unittest.main()
