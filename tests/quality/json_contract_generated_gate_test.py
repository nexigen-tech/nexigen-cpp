#!/usr/bin/env python3
"""Fixture scenarios for generated JSON contract descriptors and drift gate (ADR 0109)."""

from __future__ import annotations

import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GENERATOR = REPO_ROOT / "cmake" / "generate_json_schema_contracts.py"
GATE = REPO_ROOT / "cmake" / "check_json_contract_generated.py"
HEADER = ("tools/json-contracts/include/nexigen/tools/contracts/"
          "generated_json_schema_descriptors.hpp")
MANIFEST = "tools/json-contracts/generated/json_schema_descriptors.tsv"
ADR = "0109-json-schema-conformance.md"
CATALOG_HEADER = "# schema\towner\tversion\tschema_file\tkind\tconsumers\tstatus\tadr"

DEMO_CONFIG = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/config/demo-config.schema.json",
    "x-nexigen-schema": "demo-config@1",
    "type": "object",
    "additionalProperties": True,
    "properties": {
        "name": {"type": "string", "minLength": 1, "maxLength": 10},
        "mode": {"type": "string", "enum": ["a", "b"]},
        "count": {"type": "integer", "minimum": 0, "maximum": 10},
        "enabled": {"type": "boolean"},
    },
    "required": ["name"],
    "$defs": {
        "item": {
            "type": "object",
            "properties": {"payload": {"const": "ok"}},
            "required": ["payload"],
        }
    },
}

DEMO_HTTP = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/observe/demo-http.schema.json",
    "x-nexigen-schema": "demo-http@1",
    "type": "object",
    "oneOf": [
        {
            "title": "one",
            "allOf": [
                {"$ref": "#/$defs/base"},
                {
                    "type": "object",
                    "additionalProperties": True,
                    "properties": {
                        "items": {"type": "array", "items": {"$ref": "#/$defs/base"}},
                        "pair": {
                            "type": "array",
                            "prefixItems": [{"type": "integer"}],
                            "items": {"type": "string"},
                        },
                    },
                },
            ],
        },
        {
            "title": "two",
            "anyOf": [{"type": "null"}, {"type": "boolean"}],
        },
    ],
    "$defs": {
        "base": {
            "type": "object",
            "additionalProperties": True,
            "properties": {
                "version": {"const": 1},
                "mode": {"type": "string", "enum": ["x", "y"]},
                "name": {"type": "string", "minLength": 1, "maxLength": 8,
                         "pattern": "^[a-z]+$"},
            },
            "required": ["version", "mode"],
        }
    },
}

DEMO_ROWS = [
    ("demo-config", "demo", "1", "schemas/config/demo-config.schema.json",
     "config", "demo", "stable", ADR),
    ("demo-http", "demo", "1", "schemas/observe/demo-http.schema.json",
     "http-json", "demo-ui", "stable", ADR),
]


def catalog_text() -> str:
    lines = ["# schemas_version 1", CATALOG_HEADER]
    lines.extend("\t".join(row) for row in DEMO_ROWS)
    return "\n".join(lines) + "\n"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write("include/nexigen/demo/.keep", "")
        self.write(f"docs/adr/{ADR}",
                   "# ADR 0109: Demo JSON schema conformance\n\n"
                   "- **Status:** Accepted\n"
                   "- **Date:** 2026-12-26\n\n"
                   "`json-schema-contracts` and `platform-contracts` cover `demo-config` "
                   "and `demo-http`.\n")
        self.write("quality/json-schemas.tsv", catalog_text())
        self.schema("config", "demo-config", DEMO_CONFIG)
        self.schema("observe", "demo-http", DEMO_HTTP)

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def schema(self, folder: str, schema_id: str, document: dict[str, object]) -> Path:
        return self.write(f"schemas/{folder}/{schema_id}.schema.json",
                          json.dumps(document, indent=2) + "\n")

    def generator(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GENERATOR), "--root", str(self.root), *args],
            capture_output=True, text=True, check=False, timeout=60)

    def gate(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *args],
            capture_output=True, text=True, check=False, timeout=60)

    def header_bytes(self) -> bytes:
        return (self.root / HEADER).read_bytes()

    def manifest_bytes(self) -> bytes:
        return (self.root / MANIFEST).read_bytes()


class JsonContractGeneratedGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        written = fixture.generator("--write")
        self.assertEqual(written.returncode, 0, written.stdout + written.stderr)
        return fixture

    def test_generator_emits_descriptors_for_every_schema(self) -> None:
        # @scenario quality/json-schema-conformance#Generator emits descriptors for every schema
        fixture = self.fixture()
        header = (fixture.root / HEADER).read_text(encoding="utf-8")
        manifest = (fixture.root / MANIFEST).read_text(encoding="utf-8")
        self.assertIn("// ---- schema: demo-config@1 ----", header)
        self.assertIn("// ---- schema: demo-http@1 ----", header)
        self.assertIn("kSchemas[]", header)
        self.assertIn("# json_descriptors 1", manifest)
        rows = [line.split("\t") for line in manifest.splitlines()
                if line and not line.startswith("#")]
        self.assertEqual([row[0] for row in rows], ["demo-config", "demo-http"])
        for row in rows:
            self.assertEqual(len(row), 7)
            self.assertGreaterEqual(int(row[3]), 1)
            self.assertRegex(row[6], r"^[0-9a-f]{64}$")
        # PrefixItems, $defs/$ref, oneOf/anyOf/allOf are represented in the tables.
        self.assertIn("kNodeLists_demo_http", header)
        self.assertIn("kNodeLists_demo_config", header)
        report = fixture.gate("--report")
        self.assertEqual(report.returncode, 0, report.stdout + report.stderr)
        self.assertIn("schema=demo-config", report.stdout)
        self.assertIn("schema=demo-http", report.stdout)
        self.assertIn("catalog_coverage=all", report.stdout)

    def test_generated_output_is_deterministic(self) -> None:
        # @scenario quality/json-schema-conformance#Generated output is deterministic
        fixture = self.fixture()
        first_header = fixture.header_bytes()
        first_manifest = fixture.manifest_bytes()
        second = fixture.generator("--write")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        self.assertEqual(fixture.header_bytes(), first_header)
        self.assertEqual(fixture.manifest_bytes(), first_manifest)
        for blob in (first_header, first_manifest):
            text = blob.decode("utf-8")
            self.assertNotIn(str(fixture.root), text)
            self.assertNotIn("/tmp/", text)
            self.assertIsNone(re.search(r"\d{4}-\d{2}-\d{2}T\d{2}:", text))
        clean = fixture.gate()
        self.assertEqual(clean.returncode, 0, clean.stdout + clean.stderr)
        self.assertIn("json-contracts: ok", clean.stdout)

    def test_drift_check_fails_stale_generated_files(self) -> None:
        # @scenario quality/json-schema-conformance#Drift check fails stale generated files
        # @scenario quality/json-schema-conformance#Descriptor and schema drift is detected
        fixture = self.fixture()
        schema = json.loads(json.dumps(DEMO_CONFIG))
        schema["properties"]["extra_field"] = {"type": "boolean"}
        fixture.schema("config", "demo-config", schema)
        stale = fixture.gate()
        self.assertEqual(stale.returncode, 1)
        self.assertIn("schema 'demo-config'", stale.stdout)
        self.assertIn(f"stale generated header {HEADER}", stale.stdout)
        self.assertIn(f"stale generated manifest {MANIFEST}", stale.stdout)
        self.assertIn("extra_field", stale.stdout)
        self.assertIn("schemas/config/demo-config.schema.json", stale.stdout)

        # Regenerate, then hand-edit a descriptor property line in the header.
        fixture.generator("--write")
        header_path = fixture.root / HEADER
        header = header_path.read_text(encoding="utf-8")
        marker = "// ---- schema: demo-config@1 ----"
        index = header.index(marker)
        property_line = header.index("// property: name", index)
        line_end = header.index("\n", header.index("\n", property_line) + 1)
        header = (header[:line_end] + "\n    // hand edit"
                  + header[line_end:])
        header_path.write_text(header, encoding="utf-8")
        hand = fixture.gate()
        self.assertEqual(hand.returncode, 1)
        self.assertIn("schema 'demo-config'", hand.stdout)
        self.assertIn(f"stale generated header {HEADER}", hand.stdout)
        self.assertIn("field:", hand.stdout)

        # Regenerate, then edit the manifest row hash.
        fixture.generator("--write")
        manifest_path = fixture.root / MANIFEST
        manifest = manifest_path.read_text(encoding="utf-8")
        lines = manifest.splitlines()
        cells = lines[2].split("\t")
        cells[6] = "0" * 64
        lines[2] = "\t".join(cells)
        manifest_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        edited = fixture.gate()
        self.assertEqual(edited.returncode, 1)
        self.assertIn("schema 'demo-config'", edited.stdout)
        self.assertIn(f"stale generated manifest {MANIFEST}", edited.stdout)

    def test_unsupported_keyword_or_malformed_schema_fails_generation(self) -> None:
        # @scenario quality/json-schema-conformance#Unsupported keyword or malformed schema fails generation
        cases = [
            ("keyword",
             lambda document: document["properties"].update(
                 {"patternProperties": {"^x$": {"type": "string"}}}),
             "unsupported JSON Schema keyword"),
            ("nonlocal ref",
             lambda document: document["properties"].update(
                 {"name": {"$ref": "https://remote.example/schema.json"}}),
             "only local"),
            ("metadata drift",
             lambda document: document.update({"x-nexigen-schema": "demo-config@2"}),
             "x-nexigen-schema must be"),
        ]
        for name, mutate, expected in cases:
            with self.subTest(name=name):
                fixture = self.fixture()
                before_header = fixture.header_bytes()
                before_manifest = fixture.manifest_bytes()
                document = json.loads(json.dumps(DEMO_CONFIG))
                mutate(document)
                fixture.schema("config", "demo-config", document)
                result = fixture.generator("--write")
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                combined = result.stdout + result.stderr
                self.assertIn("demo-config", combined)
                self.assertIn("schemas/config/demo-config.schema.json", combined)
                self.assertIn(expected, combined)
                self.assertEqual(fixture.header_bytes(), before_header)
                self.assertEqual(fixture.manifest_bytes(), before_manifest)
        fixture = self.fixture()
        before_header = fixture.header_bytes()
        before_manifest = fixture.manifest_bytes()
        fixture.write("schemas/config/demo-config.schema.json", "{ not json")
        broken = fixture.generator("--write")
        self.assertEqual(broken.returncode, 1)
        combined = broken.stdout + broken.stderr
        self.assertIn("demo-config", combined)
        self.assertIn("cannot parse", combined)
        self.assertEqual(fixture.header_bytes(), before_header)
        self.assertEqual(fixture.manifest_bytes(), before_manifest)

    def test_generated_descriptors_stay_tool_test_only(self) -> None:
        # @scenario quality/json-schema-conformance#Generated descriptors stay tool-test-only
        self.assertFalse((REPO_ROOT / "include/nexigen/tools/contracts").exists())
        layering = (REPO_ROOT / "cmake/layering.tsv").read_text(encoding="utf-8")
        self.assertNotIn("json-contracts", layering)
        self.assertNotIn("json_contract", layering)
        tools_cmake = (REPO_ROOT / "tools/json-contracts/CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertIn("nexigen_json_contract_support", tools_cmake)
        self.assertIn("nexigen_core", tools_cmake)
        self.assertIn("nlohmann_json::nlohmann_json", tools_cmake)
        self.assertNotIn("install(", tools_cmake)
        self.assertNotIn("FILE_SET HEADERS", tools_cmake)
        for root_name in ("include", "src"):
            for path in (REPO_ROOT / root_name).rglob("*"):
                if path.is_file() and path.suffix in (".hpp", ".h", ".cpp", ".cc"):
                    text = path.read_text(encoding="utf-8", errors="ignore")
                    self.assertNotIn("nexigen/tools/contracts", text, str(path))
        for path in (REPO_ROOT / "tools").rglob("*"):
            if not path.is_file() or path.suffix not in (".hpp", ".h", ".cpp", ".cc"):
                continue
            parts = path.relative_to(REPO_ROOT / "tools").parts
            if parts[0] == "json-contracts" or (len(parts) >= 2 and parts[1] == "tests"):
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            self.assertNotIn("nexigen/tools/contracts", text, str(path))

    def test_remaining_config_schemas_are_registered(self) -> None:
        # @scenario quality/json-schema-conformance#Four remaining config schemas are registered
        catalog = (REPO_ROOT / "quality/json-schemas.tsv").read_text(encoding="utf-8")
        rows = {}
        for raw in catalog.splitlines():
            if not raw or raw.startswith("#"):
                continue
            cells = raw.split("\t")
            if len(cells) == 8:
                rows[cells[0]] = cells
        expected = {
            "chrono-config": ("chrono", "chrono,exec"),
            "supervision-config": ("app", "app,exec"),
            "application-config": ("app", "app,exec"),
            "probe-config": ("tools/nexigen-probe", "probe"),
        }
        for schema_id, (owner, consumers) in expected.items():
            with self.subTest(schema=schema_id):
                self.assertIn(schema_id, rows)
                row = rows[schema_id]
                self.assertEqual(row[1], owner)
                self.assertEqual(row[2], "1")
                self.assertEqual(row[3], f"schemas/config/{schema_id}.schema.json")
                self.assertEqual(row[4], "config")
                self.assertEqual(row[5], consumers)
                self.assertEqual(row[6], "stable")
                self.assertEqual(row[7], ADR)
                schema_path = REPO_ROOT / row[3]
                self.assertTrue(schema_path.is_file(), row[3])
                schema = json.loads(schema_path.read_text(encoding="utf-8"))
                self.assertEqual(schema["x-nexigen-schema"], f"{schema_id}@1")
                self.assertEqual(schema["$schema"],
                                 "https://json-schema.org/draft/2020-12/schema")
                self.assertEqual(schema["type"], "object")
                for kind in ("valid", "invalid"):
                    directory = (REPO_ROOT / "schemas/examples" / schema_id / kind)
                    files = [p for p in directory.glob("*.json")
                             if not p.name.endswith(".expect.json")]
                    self.assertTrue(files, f"missing {kind} examples for {schema_id}")
        self.assertEqual(len(rows), 15)
        adr = (REPO_ROOT / "docs/adr" / ADR).read_text(encoding="utf-8")
        for schema_id in expected:
            self.assertIn(schema_id, adr)

    def test_metrics_bridge_contract_row_migrates_to_schema_source(self) -> None:
        # @scenario quality/json-schema-conformance#Metrics-bridge contract row migrates to schema source
        catalog = (REPO_ROOT / "quality/json-schemas.tsv").read_text(encoding="utf-8")
        row = next((line.split("\t") for line in catalog.splitlines()
                    if line.startswith("metrics-bridge-config\t")), [])
        self.assertEqual(row[:4], ["metrics-bridge-config", "exec", "2",
                                   "schemas/config/metrics-bridge-config.schema.json"])
        self.assertEqual(row[7], ADR)
        schema = json.loads((
            REPO_ROOT / "schemas/config/metrics-bridge-config.schema.json").read_text(
                encoding="utf-8"))
        self.assertEqual(schema["x-nexigen-schema"], "metrics-bridge-config@2")
        self.assertEqual(schema["type"], "object")
        self.assertEqual(schema["additionalProperties"], False)
        self.assertEqual(schema["required"], ["process"])
        self.assertIn("max_series", schema["properties"])
        platform = (REPO_ROOT / "quality/platform-contracts.tsv").read_text(encoding="utf-8")
        contract = next((line.split("\t") for line in platform.splitlines()
                         if line.startswith("metrics-bridge-config\t")), [])
        self.assertEqual(contract[:5], [
            "metrics-bridge-config", "exec", "json-schema", "2",
            "schemas/config/metrics-bridge-config.schema.json"])
        self.assertEqual(contract[5], '"x-nexigen-schema": "metrics-bridge-config@2"')
        self.assertEqual(contract[6], ADR)
        self.assertIn(contract[5], (
            REPO_ROOT / "schemas/config/metrics-bridge-config.schema.json").read_text(
                encoding="utf-8"))
        json_catalog = next((line.split("\t") for line in platform.splitlines()
                             if line.startswith("json-schema-catalog\t")), [])
        self.assertEqual(json_catalog[3], "1")
        self.assertEqual(json_catalog[4], "quality/json-schemas.tsv")
        self.assertEqual(json_catalog[5], "schemas_version 1")

    def test_no_remaining_migration_candidates_or_payload_drift(self) -> None:
        # @scenario quality/json-schema-conformance#No remaining migration candidates or payload drift
        report = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake/check_json_schema_compatibility.py"),
             "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=60)
        self.assertEqual(report.returncode, 0, report.stdout + report.stderr)
        self.assertIn("schemas=15 schemas_version=1", report.stdout)
        self.assertIn("valid_examples=41 invalid_examples=68", report.stdout)
        self.assertIn("migration_candidates=0", report.stdout)
        self.assertIn("schema 'metrics-bridge-config' version-bumped 1->2",
                      report.stdout)
        for schema_id in ("chrono-config", "supervision-config",
                          "application-config", "probe-config"):
            self.assertIn(f"schema '{schema_id}' new", report.stdout)
        contracts = subprocess.run(
            [sys.executable, str(REPO_ROOT / "cmake/check_contract_compatibility.py"),
             "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=60)
        self.assertEqual(contracts.returncode, 0, contracts.stdout + contracts.stderr)
        self.assertIn("platform-contracts: ok (13 contract(s))", contracts.stdout)
        self.assertIn("metrics-bridge-config owner=exec kind=json-schema version=2",
                      contracts.stdout)
        generated = subprocess.run(
            [sys.executable, str(GATE), "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=60)
        self.assertEqual(generated.returncode, 0, generated.stdout + generated.stderr)
        self.assertIn("schema=metrics-bridge-config version=2", generated.stdout)
        self.assertIn("catalog_coverage=all", generated.stdout)

    def test_conformance_ctests_cover_com_and_com_free_builds(self) -> None:
        # @scenario quality/json-schema-conformance#Conformance CTests cover COM and COM-free builds
        tests_cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_executable(nexigen_json_schema_conformance_tests", tests_cmake)
        self.assertIn("add_test(NAME nexigen_json_schema_conformance_tests", tests_cmake)
        self.assertIn('LABELS "contracts;json-schema"', tests_cmake)
        observe_cmake = (REPO_ROOT / "tools/nexigen-observe/CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertIn("add_executable(nexigen_observe_json_schema_conformance_tests",
                      observe_cmake)
        self.assertIn("add_test(NAME nexigen_observe_json_schema_conformance_tests",
                      observe_cmake)
        self.assertIn("if(NEXIGEN_BUILD_TESTS)", observe_cmake)
        # Production module targets and sources never link or include the support
        # library; only the test executables do.
        for cmake in sorted((REPO_ROOT / "src").rglob("CMakeLists.txt")):
            self.assertNotIn("nexigen_json_contract_support",
                             cmake.read_text(encoding="utf-8"), str(cmake))
        for cmake in sorted((REPO_ROOT / "tools").glob("*/CMakeLists.txt")):
            if cmake.parent.name in ("nexigen-observe", "json-contracts"):
                continue
            if cmake.parent.name == "nexigen-probe":
                text = cmake.read_text(encoding="utf-8")
                self.assertNotIn("target_link_libraries(nexigen_probe_core PRIVATE "
                                 "nexigen_json_contract_support", text)
                continue
            self.assertNotIn("nexigen_json_contract_support",
                             cmake.read_text(encoding="utf-8"), str(cmake))
        contract_support_cmake = (REPO_ROOT / "tools/json-contracts/CMakeLists.txt").read_text(
            encoding="utf-8")
        self.assertIn("add_library(nexigen_json_contract_support STATIC", contract_support_cmake)
        self.assertNotIn("install(", contract_support_cmake)

    def test_drift_gate_is_registered_in_runner_and_ctest(self) -> None:
        # @scenario quality/json-schema-conformance#Drift gate is registered in runner and CTest
        runner = (REPO_ROOT / "cmake/quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn('"check_json_contract_generated"', runner)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for name in (
            "nexigen_json_contract_generated_gate",
            "nexigen_json_contract_generated_gate_selftest",
            "nexigen_json_schema_engine_test",
        ):
            self.assertIn(name, cmake)
        self.assertIn("check_json_contract_generated.py", cmake)
        self.assertIn("json_schema_engine_test.py", cmake)
        self.assertGreaterEqual(cmake.count("nexigen_json_contract_generated_gate"), 4)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    def test_traceability_and_scenario_map_bind_conformance(self) -> None:
        # @scenario quality/json-schema-conformance#Traceability and scenario map bind conformance
        traceability = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        row = next((line for line in traceability.splitlines()
                    if line.startswith("quality/json-schema-conformance\t")), "")
        self.assertTrue(row, "missing traceability row")
        for test_name in ("nexigen_json_schema_conformance_tests",
                          "nexigen_observe_json_schema_conformance_tests",
                          "nexigen_json_contract_generated_gate_selftest",
                          "nexigen_json_schema_engine_test"):
            self.assertIn(test_name, row)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        risk_row = next((line for line in risk.splitlines()
                         if line.startswith("quality/json-schema-conformance\t")), "")
        self.assertTrue(risk_row.startswith(
            "quality/json-schema-conformance\tstandard\t100.0\t"), risk_row)
        self.assertIn("24/24", risk_row)
        spec_paths = [
            REPO_ROOT / "openspec/specs/quality/json-schema-conformance/spec.md",
            REPO_ROOT / "openspec/changes/json-schema-conformance/specs/"
                        "quality/json-schema-conformance/spec.md",
        ]
        spec_text = next((path.read_text(encoding="utf-8") for path in spec_paths
                          if path.is_file()), "")
        self.assertEqual(spec_text.count("#### Scenario:"), 24)
        self.assertEqual(spec_text.count("### Requirement:"), 5)

    def test_adr_and_docs_record_schema_first_workflow(self) -> None:
        # @scenario quality/json-schema-conformance#ADR and docs record the schema-first workflow
        adr = (REPO_ROOT / "docs/adr/0109-json-schema-conformance.md").read_text(
            encoding="utf-8")
        self.assertIn("Accepted", adr)
        for token in ("platform-contracts", "json-schema-contracts", "metrics-bridge-config",
                      "chrono-config", "supervision-config", "application-config",
                      "probe-config", "Rejected alternatives", "Verification"):
            self.assertIn(token, adr)
        policy = (REPO_ROOT / "docs/agents/json-schema-conformance.md").read_text(
            encoding="utf-8")
        for token in ("generate_json_schema_contracts.py", "json_schema_engine.py",
                      "json_schema_validator.hpp", "parity", "adapter", "probe",
                      "regeneration", "migration", "Review checklist"):
            self.assertIn(token, policy)
        schemas_doc = (REPO_ROOT / "docs/agents/json-schemas.md").read_text(encoding="utf-8")
        self.assertIn("docs/agents/json-schema-conformance.md", schemas_doc)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(encoding="utf-8")
        self.assertIn("json-schema-conformance.md", rules + (REPO_ROOT / "AGENTS.md").read_text(
            encoding="utf-8"))
        self.assertIn("descriptor", rules.lower())
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("docs/agents/json-schema-conformance.md", agents)
        for relative in ("docs/agents/platform-contracts.md", "docs/agents/quality-gates.md",
                         "docs/architecture.md", "docs/observe.md", "docs/exec-manifest.md",
                         "CHANGELOG.md"):
            self.assertTrue((REPO_ROOT / relative).is_file(), relative)
        self.assertIn("metrics-bridge-config", (
            REPO_ROOT / "docs/agents/platform-contracts.md").read_text(encoding="utf-8"))
        self.assertIn("json-schema-conformance", (
            REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
