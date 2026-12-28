#!/usr/bin/env python3
"""Fixture scenarios for JSON schema profile/normalizer enforcement gate (ADR 0111)."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_json_schema_enforcement.py"
GENERATOR = REPO_ROOT / "cmake" / "generate_json_schema_contracts.py"
ADR = "0109-json-schema-conformance.md"
CATALOG_HEADER = "# schema\towner\tversion\tschema_file\tkind\tconsumers\tstatus\tadr"
PROFILES_HEADER = "# schema_profiles 1\n# schema\tprofile\trequired\tallow_empty\tlowercase\n"
PLATFORM_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
PRODUCTION_MANIFEST = (
    "tools/json-contracts/generated/json_schema_production_descriptors.tsv")
PROFILE_CONTRACT_ADR = "0123-shared-json-schema-runtime.md"
PROFILE_CONTRACT_ROW = (
    "json-schema-profiles\ttools/nexigen-observe\tjson-schema-profiles\t1\t"
    f"quality/json-schema-profiles.tsv\tschema_profiles 1\t{PROFILE_CONTRACT_ADR}")
PROBES_HEADER = "# coverage_probes 1\n# probe\tschema\tdirection\ttest_target\tfixture\n"
COVERAGE_HEADER = "# field_coverage 1\n# schema\tpath\tdirection\tprobe\n"
PARSER_HEADER = """#include <string>
#include <nlohmann/json.hpp>
#include "generated/json_schema_validation.hpp"

namespace nexigen::demo {

bool parse_config(const nlohmann::json& document) noexcept {
    nlohmann::json normalized = document;
    generated_json_schema::normalize_demo_config_full(normalized);
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok =
        generated_json_schema::validate_demo_config_partial(normalized, failure);
    if (!schema_ok) {
        const std::string field(failure.path);
        const std::string message = std::string("schema: ") + failure.keyword;
        static_cast<void>(field);
        static_cast<void>(message);
        return false;
    }
    return true;
}

} // namespace nexigen::demo
"""

DEMO_CONFIG = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/config/demo-config.schema.json",
    "x-nexigen-schema": "demo-config@1",
    "type": "object",
    "additionalProperties": True,
    "properties": {
        "name": {"type": "string", "minLength": 1},
        "state": {"type": "string"},
        "nested": {
            "type": "object",
            "additionalProperties": True,
            "properties": {"flag": {"type": "boolean"}},
        },
    },
}

CONFIG_PATHS = ["name", "state", "nested", "nested.flag"]


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write("include/nexigen/demo/.keep", "")
        self.write(
            f"docs/adr/{ADR}",
            "# ADR 0109: Demo JSON schema conformance\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-26\n\n"
            "`json-schema-contracts` covers `demo-config`.\n",
        )
        self.write(
            f"docs/adr/{PROFILE_CONTRACT_ADR}",
            "# ADR 0123: Demo shared JSON schema runtime\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-27\n\n"
            "`platform-contracts` registers `json-schema-profiles`.\n",
        )
        self.write("quality/platform-contracts.tsv",
                   PLATFORM_HEADER + "\n" + PROFILE_CONTRACT_ROW + "\n")
        self.write(
            "quality/json-schemas.tsv",
            "# schemas_version 1\n" + CATALOG_HEADER + "\n"
            "demo-config\tdemo\t1\tschemas/config/demo-config.schema.json\t"
            f"config\tdemo\tstable\t{ADR}\n",
        )
        self.write("schemas/config/demo-config.schema.json",
                   json.dumps(DEMO_CONFIG, indent=2) + "\n")
        self.write(
            "quality/json-schema-profiles.tsv",
            PROFILES_HEADER
            + "demo-config\tpartial\trelaxed\t-\t-\n"
            + "demo-config\tfull\tenforced\t-\tstate\n",
        )
        self.write("quality/json-schema-field-coverage.tsv",
                   COVERAGE_HEADER + "".join(
                       f"demo-config\t{path}\tparser-partial\t"
                       "demo_config_parse_partial\n" for path in CONFIG_PATHS))
        self.write(
            "tests/contracts/fixtures/field-coverage-probes.tsv",
            PROBES_HEADER
            + "demo_config_parse_partial\tdemo-config\tparser-partial\t"
            "demo_test\tfield-coverage/demo_config_parse_partial.json\n",
        )
        self.write(
            "tests/contracts/fixtures/field-coverage/"
            "demo_config_parse_partial.json",
            json.dumps([{"name": "demo"}]),
        )
        self.write("src/demo/parser.cpp", PARSER_HEADER)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def generate(self) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GENERATOR), "--root", str(self.root), "--write"],
            capture_output=True, text=True, check=False, timeout=60)

    def gate(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *args],
            capture_output=True, text=True, check=False, timeout=60)


class JsonSchemaEnforcementGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        written = fixture.generate()
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        return fixture

    def test_valid_profiles_and_consumed_validators_pass(self) -> None:
        # @scenario quality/json-schema-enforcement#Profiles registry is strict and complete
        # @scenario quality/json-schema-enforcement#Generator emits profile validators and normalizers
        fixture = self.fixture()
        result = fixture.gate("--report")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("json-schema-enforcement: profiles=2 config_schemas=1", result.stdout)
        self.assertIn("schema=demo-config profile=full", result.stdout)
        self.assertIn("profile_version=1", result.stdout)
        self.assertIn("profile_contract=json-schema-profiles", result.stdout)
        self.assertIn(f"adr={PROFILE_CONTRACT_ADR}", result.stdout)
        header = (fixture.root / (
            "src/demo/generated/json_schema_validation.hpp")).read_text(encoding="utf-8")
        source = (fixture.root / (
            "src/demo/generated/json_schema_validation.cpp")).read_text(encoding="utf-8")
        self.assertIn("bool validate_demo_config_partial(", header)
        self.assertIn("void normalize_demo_config_full(", header)
        self.assertNotIn("detail::validate_descriptor", header)
        self.assertNotIn("constexpr", header)
        self.assertIn("bool validate_demo_config_partial(", source)
        self.assertIn("void normalize_demo_config_full(", source)
        self.assertIn("detail::validate_descriptor", source)
        self.assertIn("constexpr", source)
        manifest = (fixture.root / PRODUCTION_MANIFEST).read_text(encoding="utf-8")
        self.assertIn("# production_descriptors 3", manifest)
        rows = [line.split("\t") for line in manifest.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(len(rows), 2)
        for row in rows:
            self.assertEqual(len(row), 12)
            self.assertEqual(row[4], "src/demo/generated/json_schema_validation.hpp")
            self.assertEqual(row[5], "src/demo/generated/json_schema_validation.cpp")

    def test_ignored_validator_result_variants_fail(self) -> None:
        # @scenario quality/json-schema-enforcement#Static enforcement gate rejects ignored validators
        variants = [
            ("static_cast<void>",
             "static_cast<void>("
             "generated_json_schema::validate_demo_config_partial(normalized, failure));"),
            ("(void) cast",
             "(void)generated_json_schema::validate_demo_config_partial(normalized, failure);"),
            ("bare call",
             "generated_json_schema::validate_demo_config_partial(normalized, failure);"),
            ("unused result",
             "const bool ignored = "
             "generated_json_schema::validate_demo_config_partial(normalized, failure);"),
            ("positive condition",
             "if (generated_json_schema::validate_demo_config_partial("
             "normalized, failure)) { return false; }"),
        ]
        for name, replacement in variants:
            with self.subTest(variant=name):
                fixture = self.fixture()
                (fixture.root / "src/demo/parser.cpp").write_text(
                    PARSER_HEADER.replace(
                        "    const bool schema_ok =\n"
                        "        generated_json_schema::validate_demo_config_partial("
                        "normalized, failure);",
                        "    " + replacement),
                    encoding="utf-8")
                result = fixture.gate()
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn("validate_demo_config_partial", result.stdout)
                fixture.cleanup()

    def test_missing_validator_and_normalizer_calls_fail(self) -> None:
        # @scenario quality/json-schema-enforcement#Removal of hand-coded special cases is gated
        fixture = self.fixture()
        parser = fixture.root / "src/demo/parser.cpp"
        parser.write_text(
            PARSER_HEADER.replace(
                "    const bool schema_ok =\n"
                "        generated_json_schema::validate_demo_config_partial("
                "normalized, failure);\n"
                "    if (!schema_ok) {\n"
                "        const std::string field(failure.path);\n"
                "        const std::string message = std::string(\"schema: \") + "
                "failure.keyword;\n"
                "        static_cast<void>(field);\n"
                "        static_cast<void>(message);\n"
                "        return false;\n"
                "    }\n",
                "    static_cast<void>(failure.path);\n"
                "    static_cast<void>(failure.keyword);\n",
            ),
            encoding="utf-8")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("do not reference a generated validator", result.stdout)

        fixture = self.fixture()
        parser = fixture.root / "src/demo/parser.cpp"
        parser.write_text(
            PARSER_HEADER.replace(
                "    generated_json_schema::normalize_demo_config_full(normalized);\n", ""),
            encoding="utf-8")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("do not call generated normalizer 'normalize_demo_config_full'",
                      result.stdout)

    def test_legacy_helper_regression_and_bad_profile_paths_fail(self) -> None:
        # @scenario quality/json-schema-enforcement#Unsupported profile declaration fails generation
        fixture = self.fixture()
        parser = fixture.root / "src/demo/parser.cpp"
        parser.write_text(
            PARSER_HEADER
            + "\nnamespace nexigen::demo {\n"
            + "void normalize_dependency_state() {}\n"
            + "} // namespace nexigen::demo\n",
            encoding="utf-8")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("legacy parser special-case helper 'normalize_dependency_state'",
                      result.stdout)

        fixture = self.fixture()
        fixture.write(
            "quality/json-schema-profiles.tsv",
            PROFILES_HEADER
            + "demo-config\tpartial\trelaxed\t-\t-\n"
            + "demo-config\tmanifest\tenforced\tmissing_path\t-\n",
        )
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("allow_empty path 'missing_path'", result.stdout)
        self.assertIn("profile 'manifest'", result.stdout)

        fixture = self.fixture()
        fixture.write(
            "quality/json-schema-profiles.tsv",
            PROFILES_HEADER
            + "demo-config\tpartial\tenforced\t-\t-\n",
        )
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("partial profile must be 'relaxed'", result.stdout)

    def test_profiles_cover_partial_recursion_and_value_constraints(self) -> None:
        fixture = self.fixture()
        written = fixture.generate()
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        header = (fixture.root / "src/demo/generated/json_schema_validation.hpp").read_text(
            encoding="utf-8")
        source = (fixture.root / "src/demo/generated/json_schema_validation.cpp").read_text(
            encoding="utf-8")
        self.assertIn("validate_demo_config_partial", header)
        self.assertIn("#include <nexigen/core/json_field.hpp>", header)
        self.assertIn(
            "using ValidationFailure = "
            "::nexigen::core::detail::json_schema::ValidationFailure;",
            header)
        self.assertIn("validate_demo_config_full", header)
        self.assertNotIn("detail::validate_descriptor", header)
        self.assertNotIn("constexpr", header)
        self.assertIn('#include "json_schema_validation.hpp"', source)
        self.assertIn("detail::validate_descriptor(detail::kSchema_demo_config",
                      source)
        self.assertIn("value, failure, true);", source)
        self.assertIn("constexpr", source)
        self.assertNotIn("validate_node(", header + source)
        self.assertNotIn("PathBuffer", header + source)
        self.assertNotIn("kMaxRefDepth", header + source)

    def test_partial_coverage_gaps_fail(self) -> None:
        # @scenario quality/json-schema-enforcement#Partial coverage manifest covers every config schema property
        fixture = self.fixture()
        manifest = fixture.root / "quality/json-schema-field-coverage.tsv"
        lines = manifest.read_text(encoding="utf-8").splitlines()
        manifest.write_text(
            "\n".join(line for line in lines if "nested.flag" not in line) + "\n",
            encoding="utf-8")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("property path 'nested.flag' is missing parser-partial coverage",
                      result.stdout)

        fixture = self.fixture()
        probes = fixture.root / "tests/contracts/fixtures/field-coverage-probes.tsv"
        probes.write_text(probes.read_text(encoding="utf-8").replace(
            "\tparser-partial\t", "\tparser\t"),
            encoding="utf-8")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("missing parser-partial probe", result.stdout)

        fixture = self.fixture()
        (fixture.root / "tests/contracts/fixtures/field-coverage/"
         "demo_config_parse_partial.json").unlink()
        result = fixture.gate()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("fixture is missing", result.stdout)

    def test_profile_contract_sync_and_version_checks(self) -> None:
        fixture = self.fixture()
        missing = fixture.gate()
        fixture.write("quality/platform-contracts.tsv", PLATFORM_HEADER + "\n")
        missing = fixture.gate()
        self.assertEqual(missing.returncode, 1, missing.stdout + missing.stderr)
        self.assertIn("missing 'json-schema-profiles' contract row", missing.stdout)

        fixture = self.fixture()
        fixture.write("quality/platform-contracts.tsv",
                      PLATFORM_HEADER + "\n" + PROFILE_CONTRACT_ROW + "\n"
                      + PROFILE_CONTRACT_ROW + "\n")
        duplicate = fixture.gate()
        self.assertEqual(duplicate.returncode, 1,
                         duplicate.stdout + duplicate.stderr)
        self.assertIn("duplicate row for contract 'json-schema-profiles'",
                      duplicate.stdout)

        fixture = self.fixture()
        drift_row = PROFILE_CONTRACT_ROW.replace("schema_profiles 1",
                                                 "schema_profiles 2")
        fixture.write("quality/platform-contracts.tsv",
                      PLATFORM_HEADER + "\n" + drift_row + "\n")
        drift = fixture.gate()
        self.assertEqual(drift.returncode, 1, drift.stdout + drift.stderr)
        self.assertIn("json-schema-profiles", drift.stdout)
        self.assertIn("marker", drift.stdout)
        self.assertIn("schema_profiles 1", drift.stdout)

        fixture = self.fixture()
        fixture.write("quality/json-schema-profiles.tsv",
                      PROFILES_HEADER.replace("schema_profiles 1", "schema_profiles 2")
                      + "demo-config\tpartial\trelaxed\t-\t-\n"
                      + "demo-config\tfull\tenforced\t-\tstate\n")
        mismatch = fixture.gate()
        self.assertEqual(mismatch.returncode, 1,
                         mismatch.stdout + mismatch.stderr)
        self.assertIn("does not match", mismatch.stdout)
        self.assertIn("json-schema-profiles", mismatch.stdout)

        fixture = self.fixture()
        fixture.write("quality/platform-contracts.tsv",
                      "# wrong header\n")
        malformed = fixture.gate()
        self.assertEqual(malformed.returncode, 1,
                         malformed.stdout + malformed.stderr)
        self.assertIn("platform-contracts:", malformed.stdout)
        self.assertIn("first non-empty line must be", malformed.stdout)

        fixture = self.fixture()
        fixture.write(f"docs/adr/{PROFILE_CONTRACT_ADR}",
                      "# ADR 0123\n\n- **Status:** Proposed\n\n"
                      "platform-contracts json-schema-profiles\n")
        bad_adr = fixture.gate()
        self.assertEqual(bad_adr.returncode, 1, bad_adr.stdout + bad_adr.stderr)
        self.assertIn("is not Accepted", bad_adr.stdout)

        fixture = self.fixture()
        fixture.write(f"docs/adr/{PROFILE_CONTRACT_ADR}",
                      "# ADR 0123\n\n- **Status:** Accepted\n\n"
                      "platform-contracts only\n")
        missing_contract = fixture.gate()
        self.assertEqual(missing_contract.returncode, 1,
                         missing_contract.stdout + missing_contract.stderr)
        self.assertIn("does not mention 'json-schema-profiles'",
                      missing_contract.stdout)

    def test_profile_baseline_semantic_change_ratchet(self) -> None:
        fixture = self.fixture()
        baseline = (
            PROFILES_HEADER
            + "demo-config\tpartial\trelaxed\t-\t-\n"
            + "demo-config\tfull\tenforced\t-\tstate\n")
        fixture.write("baseline-profiles.tsv", baseline)
        unchanged = fixture.gate("--baseline", "baseline-profiles.tsv")
        self.assertEqual(unchanged.returncode, 0,
                         unchanged.stdout + unchanged.stderr)
        fixture.write("quality/json-schema-profiles.tsv",
                      PROFILES_HEADER
                      + "demo-config\tpartial\trelaxed\t-\t-\n"
                      + "demo-config\tfull\tenforced\t-\tname\n")
        no_bump = fixture.gate("--baseline", "baseline-profiles.tsv")
        self.assertEqual(no_bump.returncode, 1,
                         no_bump.stdout + no_bump.stderr)
        self.assertIn("semantic profile change", no_bump.stdout)
        self.assertIn("version greater than baseline 1", no_bump.stdout)
        self.assertIn("demo-config/full", no_bump.stdout)

        new_adr = "0124-demo-profiles-v2.md"
        fixture.write(f"docs/adr/{new_adr}",
                      "# ADR 0124: Demo profiles v2\n\n"
                      "- **Status:** Accepted\n"
                      "- **Date:** 2026-12-27\n\n"
                      "`platform-contracts` updates `json-schema-profiles` to v2.\n")
        bumped_row = (
            "json-schema-profiles\ttools/nexigen-observe\tjson-schema-profiles\t2\t"
            "quality/json-schema-profiles.tsv\tschema_profiles 2\t" + new_adr)
        fixture.write("quality/platform-contracts.tsv",
                      PLATFORM_HEADER + "\n" + bumped_row + "\n")
        fixture.write("quality/json-schema-profiles.tsv",
                      PROFILES_HEADER.replace("schema_profiles 1", "schema_profiles 2")
                      + "demo-config\tpartial\trelaxed\t-\t-\n"
                      + "demo-config\tfull\tenforced\t-\tname\n")
        bumped = fixture.gate("--baseline", "baseline-profiles.tsv")
        self.assertEqual(bumped.returncode, 0, bumped.stdout + bumped.stderr)
        self.assertIn("profile_version=2", bumped.stdout)

        fixture.write("baseline-profiles.tsv",
                      baseline.replace("schema_profiles 1", "schema_profiles 2"))
        fixture.write("quality/platform-contracts.tsv",
                      PLATFORM_HEADER + "\n" + PROFILE_CONTRACT_ROW + "\n")
        fixture.write("quality/json-schema-profiles.tsv",
                      PROFILES_HEADER
                      + "demo-config\tpartial\trelaxed\t-\t-\n"
                      + "demo-config\tfull\tenforced\t-\tstate\n")
        decreased = fixture.gate("--baseline", "baseline-profiles.tsv")
        self.assertEqual(decreased.returncode, 1,
                         decreased.stdout + decreased.stderr)
        self.assertIn("version decreased from 2 to 1", decreased.stdout)

        fixture = self.fixture()
        removed_baseline = (
            PROFILES_HEADER
            + "demo-config\tpartial\trelaxed\t-\t-\n"
            + "demo-config\tfull\tenforced\t-\tstate\n"
            + "demo-config\tmanifest\tenforced\t-\t-\n")
        fixture.write("baseline-profiles.tsv", removed_baseline)
        removed = fixture.gate("--baseline", "baseline-profiles.tsv")
        self.assertEqual(removed.returncode, 1, removed.stdout + removed.stderr)
        self.assertIn("semantic profile change", removed.stdout)
        self.assertIn("demo-config/manifest", removed.stdout)
        self.assertIn("version greater than baseline 1", removed.stdout)

        fixture = self.fixture()
        fixture.write("bad-baseline.tsv", "not a profile registry\n")
        malformed = fixture.gate("--baseline", "bad-baseline.tsv")
        self.assertEqual(malformed.returncode, 2,
                         malformed.stdout + malformed.stderr)
        self.assertIn("invalid profiles baseline", malformed.stderr)
        missing = fixture.gate("--baseline", "does-not-exist.tsv")
        self.assertEqual(missing.returncode, 2, missing.stdout + missing.stderr)
        self.assertIn("cannot read baseline", missing.stderr)

    def test_gate_registered_in_quality_gates_and_ctest(self) -> None:
        # @scenario quality/json-schema-enforcement#Enforcement gate runs in runner and CTest
        runner = (REPO_ROOT / "cmake/quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn('"check_json_schema_enforcement"', runner)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for name in ("nexigen_json_schema_enforcement_gate",
                     "nexigen_json_schema_enforcement_gate_selftest"):
            self.assertGreaterEqual(cmake.count(name), 2)
        self.assertIn("cmake/check_json_schema_enforcement.py", cmake)
        self.assertIn("tests/quality/json_schema_enforcement_gate_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    def test_traceability_docs_and_canonical_verification_contract(self) -> None:
        # @scenario quality/json-schema-enforcement#Traceability and scenario map bind enforcement
        # @scenario quality/json-schema-enforcement#ADR and docs record profiles, diagnostics and enforcement
        # @scenario quality/json-schema-enforcement#Canonical verification passes sequentially
        traceability = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        row = next((line for line in traceability.splitlines()
                    if line.startswith("quality/json-schema-enforcement\t")), "")
        self.assertTrue(row, "missing enforcement traceability row")
        for test_name in ("nexigen_json_schema_enforcement_gate",
                          "nexigen_json_schema_enforcement_gate_selftest",
                          "nexigen_json_schema_conformance_tests",
                          "nexigen_json_contract_generated_gate_selftest",
                          "nexigen_json_schema_field_coverage_gate_selftest",
                          "nexigen_json_schema_engine_test"):
            self.assertIn(test_name, row)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        risk_row = next((line for line in risk.splitlines()
                         if line.startswith("quality/json-schema-enforcement\t")), "")
        self.assertTrue(risk_row.startswith(
            "quality/json-schema-enforcement\tstandard\t100.0\t"), risk_row)
        self.assertIn("23/23", risk_row)
        spec_paths = [
            REPO_ROOT / "openspec/specs/quality/json-schema-enforcement/spec.md",
            REPO_ROOT / ("openspec/changes/json-schema-enforcement/specs/quality/"
                         "json-schema-enforcement/spec.md"),
        ]
        spec_text = next((path.read_text(encoding="utf-8") for path in spec_paths
                          if path.is_file()), "")
        self.assertEqual(spec_text.count("### Requirement:"), 5)
        self.assertEqual(spec_text.count("#### Scenario:"), 23)
        adr = (REPO_ROOT / "docs/adr/0111-json-schema-enforcement.md").read_text(
            encoding="utf-8")
        self.assertIn("Status:** Accepted", adr)
        self.assertIn("2026-12-26", adr)
        self.assertIn("json-schema-enforcement", adr)
        self.assertIn("json-schema-contracts", adr)
        self.assertIn("Rejected alternatives", adr)
        self.assertIn("0111", (REPO_ROOT / "docs/adr/README.md").read_text(encoding="utf-8"))
        doc = (REPO_ROOT / "docs/agents/json-schema-enforcement.md").read_text(
            encoding="utf-8")
        for needle in ("quality/json-schema-profiles.tsv",
                       "validate_<schema>_<profile>",
                       "normalize_<schema>_<profile>",
                       "failure.path", "failure.keyword",
                       "parser-partial",
                       "check_json_schema_enforcement.py",
                       "Review checklist"):
            self.assertIn(needle, doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(encoding="utf-8")
        for needle in ("json-schema-profiles.tsv",
                       "check_json_schema_enforcement.py",
                       "parser-partial"):
            self.assertIn(needle, rules)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("docs/agents/json-schema-enforcement.md", agents)
        for relative in ("docs/agents/json-schema-production-validation.md",
                         "docs/agents/json-schema-conformance.md",
                         "docs/agents/json-schemas.md",
                         "docs/agents/platform-contracts.md",
                         "docs/agents/quality-gates.md",
                         "docs/architecture.md", "docs/observe.md",
                         "docs/exec-manifest.md", "CHANGELOG.md",
                         "GLOSSARY.md", "GLOSSARY_RUS.md"):
            self.assertTrue((REPO_ROOT / relative).is_file(), relative)
        self.assertIn("json-schema-enforcement", (
            REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))
        self.assertIn("json-schema-enforcement", (
            REPO_ROOT / "GLOSSARY.md").read_text(encoding="utf-8"))
        validate = (REPO_ROOT / "scripts/validate.sh").read_text(encoding="utf-8")
        self.assertIn("--tier", validate)
        self.assertIn("scripts/run-test-matrix.sh", (
            REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
