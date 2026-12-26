#!/usr/bin/env python3
"""Fixture scenarios for JSON schema field coverage manifest/gate (ADR 0110)."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_json_schema_field_coverage.py"
MANIFEST = "quality/json-schema-field-coverage.tsv"
PROBES = "tests/contracts/fixtures/field-coverage-probes.tsv"
ADR = "0109-json-schema-conformance.md"
CATALOG_HEADER = "# schema\towner\tversion\tschema_file\tkind\tconsumers\tstatus\tadr"
MANIFEST_HEADER = "# field_coverage 1\n# schema\tpath\tdirection\tprobe\n"
PROBES_HEADER = "# coverage_probes 1\n# probe\tschema\tdirection\ttest_target\tfixture\n"

DEMO_CONFIG = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/config/demo-config.schema.json",
    "x-nexigen-schema": "demo-config@1",
    "type": "object",
    "additionalProperties": True,
    "properties": {
        "name": {"type": "string"},
        "nested": {
            "type": "object",
            "properties": {"flag": {"type": "boolean"}},
        },
        "items": {
            "type": "array",
            "items": {"type": "object", "properties": {"id": {"type": "integer"}}},
        },
    },
}

DEMO_HTTP = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/observe/demo-http.schema.json",
    "x-nexigen-schema": "demo-http@1",
    "type": "object",
    "additionalProperties": True,
    "properties": {"status": {"type": "string"}},
}

CATALOG_ROWS = [
    ("demo-config", "demo", "1", "schemas/config/demo-config.schema.json",
     "config", "demo", "stable", ADR),
    ("demo-http", "demo", "1", "schemas/observe/demo-http.schema.json",
     "http-json", "demo", "stable", ADR),
]

CONFIG_PATHS = ["name", "nested", "nested.flag", "items", "items[].id"]
HTTP_PATHS = ["status"]

PROBE_DEFS = [
    ("demo_config_emit_full", "demo-config", "emitter"),
    ("demo_config_parse_full", "demo-config", "parser"),
    ("demo_config_parse_partial", "demo-config", "parser-partial"),
    ("demo_http_emit_full", "demo-http", "emitter"),
]


def manifest_rows() -> list[tuple[str, str, str, str]]:
    rows: list[tuple[str, str, str, str]] = []
    for path in CONFIG_PATHS:
        rows.append(("demo-config", path, "emitter", "demo_config_emit_full"))
        rows.append(("demo-config", path, "parser", "demo_config_parse_full"))
        rows.append(("demo-config", path, "parser-partial", "demo_config_parse_partial"))
    for path in HTTP_PATHS:
        rows.append(("demo-http", path, "emitter", "demo_http_emit_full"))
    return rows


def probe_rows() -> list[tuple[str, str, str, str, str]]:
    return [(probe, schema_id, direction, "demo_conformance_tests", f"fixture/{probe}")
            for probe, schema_id, direction in PROBE_DEFS]


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write("include/nexigen/demo/.keep", "")
        self.write(f"docs/adr/{ADR}",
                   "# ADR 0109: Demo JSON schema conformance\n\n"
                   "- **Status:** Accepted\n"
                   "- **Date:** 2026-12-26\n\n"
                   "`json-schema-contracts` covers `demo-config` and `demo-http`.\n")
        self.write("quality/json-schemas.tsv", self.catalog_text())
        self.write(f"schemas/config/demo-config.schema.json",
                   json.dumps(DEMO_CONFIG, indent=2) + "\n")
        self.write(f"schemas/observe/demo-http.schema.json",
                   json.dumps(DEMO_HTTP, indent=2) + "\n")
        self.write_probes(probe_rows())
        self.write_manifest(manifest_rows())

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def catalog_text(self) -> str:
        lines = ["# schemas_version 1", CATALOG_HEADER]
        lines.extend("\t".join(row) for row in CATALOG_ROWS)
        return "\n".join(lines) + "\n"

    def write_manifest(self, rows: list[tuple[str, str, str, str]]) -> None:
        self.write(MANIFEST,
                   MANIFEST_HEADER + "\n".join("\t".join(row) for row in rows) + "\n")

    def write_probes(self, rows: list[tuple[str, str, str, str, str]]) -> None:
        if isinstance(rows, str):
            self.write(PROBES, rows)
            return
        self.write(PROBES, PROBES_HEADER + "\n".join("\t".join(row) for row in rows) + "\n")
        for row in rows:
            fixture_path = self.root / "tests" / "contracts" / "fixtures" / row[4]
            if fixture_path.is_dir():
                continue
            fixture_path.parent.mkdir(parents=True, exist_ok=True)
            fixture_path.write_text("[]\n", encoding="utf-8")

    def gate(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *args],
            capture_output=True, text=True, check=False, timeout=60)


class JsonSchemaFieldCoverageGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_coverage_manifest_maps_all_schema_properties(self) -> None:
        # @scenario quality/json-schema-production-validation#Coverage manifest maps all schema properties
        fixture = self.fixture()
        clean = fixture.gate("--report")
        self.assertEqual(clean.returncode, 0, clean.stdout + clean.stderr)
        self.assertIn("field-coverage: schema=demo-config kind=config paths=5 rows=15 "
                      "emitter=5 parser=5 partial=5", clean.stdout)
        self.assertIn("field-coverage: schema=demo-http kind=http-json paths=1 rows=1 "
                      "emitter=1 parser=0 partial=0", clean.stdout)
        self.assertIn("field-coverage: ok (2 schema(s); paths=6; rows=16; probes=4; config=1)",
                      clean.stdout)
        report = subprocess.run(
            [sys.executable, str(GATE), "--root", str(REPO_ROOT), "--report"],
            capture_output=True, text=True, check=False, timeout=60)
        self.assertEqual(report.returncode, 0, report.stdout + report.stderr)
        self.assertIn("field-coverage: ok (19 schema(s); paths=1040; rows=2062; "
                      "probes=49; config=15)", report.stdout)

    def test_emitter_probes_cover_every_outbound_property(self) -> None:
        # @scenario quality/json-schema-production-validation#Emitter probes cover every outbound property
        fixture = self.fixture()
        rows = manifest_rows()
        fixture.write_manifest(
            [row for row in rows
             if not (row[0] == "demo-http" and row[1] == "status" and row[2] == "emitter")])
        result = fixture.gate()
        self.assertEqual(result.returncode, 1)
        self.assertIn("schema 'demo-http'", result.stdout)
        self.assertIn("property path 'status' is missing emitter coverage", result.stdout)
        self.assertIn("missing probe", result.stdout)

    def test_parser_probes_cover_config_properties(self) -> None:
        # @scenario quality/json-schema-production-validation#Parser probes cover strict and lenient properties
        fixture = self.fixture()
        rows = manifest_rows()
        fixture.write_manifest(
            [row for row in rows
             if not (row[0] == "demo-config" and row[1] == "nested.flag"
                     and row[2] == "parser")])
        result = fixture.gate()
        self.assertEqual(result.returncode, 1)
        self.assertIn("schema 'demo-config'", result.stdout)
        self.assertIn("property path 'nested.flag' is missing parser coverage", result.stdout)
        self.assertIn("missing probe", result.stdout)

    def test_new_uncovered_schema_property_fails(self) -> None:
        # @scenario quality/json-schema-production-validation#New uncovered schema property fails
        fixture = self.fixture()
        schema = json.loads(json.dumps(DEMO_CONFIG))
        schema["properties"]["extra"] = {"type": "boolean"}
        fixture.write("schemas/config/demo-config.schema.json",
                      json.dumps(schema, indent=2) + "\n")
        result = fixture.gate()
        self.assertEqual(result.returncode, 1)
        self.assertIn("schema 'demo-config'", result.stdout)
        self.assertIn("property path 'extra' is missing emitter coverage", result.stdout)
        self.assertIn("property path 'extra' is missing parser coverage", result.stdout)
        self.assertIn("missing probe", result.stdout)

    def test_stale_coverage_rows_and_unknown_probe_ids_fail(self) -> None:
        # @scenario quality/json-schema-production-validation#Stale coverage rows and unknown probe ids fail
        fixture = self.fixture()
        rows = manifest_rows()
        fixture.write_manifest(rows + [("demo-config", "renamed.path", "emitter",
                                        "demo_config_emit_full")])
        stale = fixture.gate()
        self.assertEqual(stale.returncode, 1)
        self.assertIn("stale path schema 'demo-config'", stale.stdout)
        self.assertIn("path 'renamed.path'", stale.stdout)

        fixture = self.fixture()
        rows = manifest_rows()
        rows[-1] = ("demo-http", "status", "emitter", "missing_probe_id")
        fixture.write_manifest(rows)
        unknown = fixture.gate()
        self.assertEqual(unknown.returncode, 1)
        self.assertIn("unknown probe id 'missing_probe_id'", unknown.stdout)
        self.assertIn("schema 'demo-http' path 'status'", unknown.stdout)

        fixture = self.fixture()
        fixture.write_probes(probe_rows() + [
            ("extra_unused_probe", "demo-config", "emitter", "demo", "fixture")
        ])
        unused = fixture.gate()
        self.assertEqual(unused.returncode, 1)
        self.assertIn("probe 'extra_unused_probe': registered probe is not referenced",
                      unused.stdout)

    def test_duplicate_rows_and_registry_mismatches_fail(self) -> None:
        fixture = self.fixture()
        rows = manifest_rows()
        fixture.write_manifest(rows + [rows[0]])
        duplicate = fixture.gate()
        self.assertEqual(duplicate.returncode, 1)
        self.assertIn("duplicate row schema 'demo-config' path 'name' direction 'emitter'",
                      duplicate.stdout)

        fixture = self.fixture()
        probes = probe_rows()
        probes[0] = ("demo_config_emit_full", "demo-http", "emitter", "demo", "fixture")
        fixture.write_probes(probes)
        mismatch = fixture.gate()
        self.assertEqual(mismatch.returncode, 1)
        self.assertIn("probe 'demo_config_emit_full' schema 'demo-http' does not match "
                      "schema 'demo-config'", mismatch.stdout)

        fixture = self.fixture()
        fixture.write_manifest(MANIFEST_HEADER + "demo-config\tname\temitter\n")
        malformed = fixture.gate()
        self.assertEqual(malformed.returncode, 1)
        self.assertIn("expected 4 tab-separated fields", malformed.stdout)

        fixture = self.fixture()
        fixture.write_probes(PROBES_HEADER + "bad\tprobe\tschema\tx\ty\tz\n")
        bad_probe = fixture.gate()
        self.assertEqual(bad_probe.returncode, 1)
        self.assertIn("field-coverage", bad_probe.stdout)

    def test_parser_partial_rows_probes_and_fixtures_are_required(self) -> None:
        fixture = self.fixture()
        rows = manifest_rows()
        fixture.write_manifest(
            [row for row in rows
             if not (row[0] == "demo-config" and row[1] == "nested.flag"
                     and row[2] == "parser-partial")])
        missing_row = fixture.gate()
        self.assertEqual(missing_row.returncode, 1, missing_row.stdout + missing_row.stderr)
        self.assertIn("schema 'demo-config'", missing_row.stdout)
        self.assertIn("property path 'nested.flag' is missing parser-partial coverage",
                      missing_row.stdout)

        fixture = self.fixture()
        fixture.write_probes(
            [row for row in probe_rows() if row[2] != "parser-partial"])
        missing_probe = fixture.gate()
        self.assertEqual(missing_probe.returncode, 1,
                         missing_probe.stdout + missing_probe.stderr)
        self.assertIn("missing parser-partial probe", missing_probe.stdout)

        fixture = self.fixture()
        (fixture.root / "tests/contracts/fixtures/fixture/demo_config_parse_partial").unlink()
        missing_fixture = fixture.gate()
        self.assertEqual(missing_fixture.returncode, 1,
                         missing_fixture.stdout + missing_fixture.stderr)
        self.assertIn("fixture file not found", missing_fixture.stdout)

        fixture = self.fixture()
        rows = manifest_rows()
        rows.append(("demo-config", "stale.partial", "parser-partial",
                     "demo_config_parse_partial"))
        fixture.write_manifest(rows)
        stale = fixture.gate()
        self.assertEqual(stale.returncode, 1, stale.stdout + stale.stderr)
        self.assertIn("stale path schema 'demo-config'", stale.stdout)

    def test_gate_registered_in_quality_gates_and_ctest(self) -> None:
        # @scenario quality/json-schema-production-validation#Field coverage gate runs in quality gates and CTest
        runner = (REPO_ROOT / "cmake/quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn('"check_json_schema_field_coverage"', runner)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        for name in ("nexigen_json_schema_field_coverage_gate",
                     "nexigen_json_schema_field_coverage_gate_selftest"):
            self.assertGreaterEqual(cmake.count(name), 2)
        self.assertIn("cmake/check_json_schema_field_coverage.py", cmake)
        self.assertIn("tests/quality/json_schema_field_coverage_gate_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)


if __name__ == "__main__":
    unittest.main()
