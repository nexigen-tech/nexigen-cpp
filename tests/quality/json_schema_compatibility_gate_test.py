#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_json_schema_compatibility.py (quality/json-schema-contracts)."""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_json_schema_compatibility.py"
CATALOG_HEADER = "# schema\towner\tversion\tschema_file\tkind\tconsumers\tstatus\tadr"
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
ADR = "0107-json-schema-contracts.md"
NEW_ADR = "0199-json-schema-v2.md"
REAL_SCHEMAS = (
    "observe-http-api", "observe-sse-events", "observe-host-snapshot",
    "observe-ui-preferences", "observe-config", "metrics-bridge-config",
    "suite-manifest", "logging-config", "metrics-config", "tracing-config",
    "recorder-config",
)

DEMO_HTTP_SCHEMA = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/observe/demo-http.schema.json",
    "x-nexigen-schema": "demo-http@1",
    "title": "Demo HTTP API",
    "type": "object",
    "oneOf": [
        {
            "title": "GET /one",
            "allOf": [
                {"$ref": "#/$defs/base"},
                {
                    "type": "object",
                    "additionalProperties": True,
                    "properties": {"payload": {"type": "string"}},
                    "required": ["payload"],
                },
            ],
        },
        {
            "title": "GET /two",
            "allOf": [
                {"$ref": "#/$defs/base"},
                {
                    "type": "object",
                    "additionalProperties": True,
                    "properties": {"count": {"type": "integer", "minimum": 0}},
                    "required": ["count"],
                },
            ],
        },
    ],
    "$defs": {
        "base": {
            "type": "object",
            "additionalProperties": True,
            "properties": {
                "version": {"const": 1},
                "name": {"type": "string", "minLength": 1, "maxLength": 10},
                "mode": {"type": "string", "enum": ["a", "b"]},
                "enabled": {"type": "boolean"},
            },
            "required": ["version", "name", "mode"],
        }
    },
}

DEMO_CONFIG_SCHEMA = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://nexigen.local/schemas/config/demo-config.schema.json",
    "x-nexigen-schema": "demo-config@1",
    "title": "Demo config",
    "type": "object",
    "additionalProperties": True,
    "properties": {
        "api_key": {"type": "string", "minLength": 1},
    },
    "required": ["api_key"],
}

DEMO_ROWS = [
    ("demo-http", "demo", "1", "schemas/observe/demo-http.schema.json",
     "http-json", "demo-ui,clients", "stable", ADR),
    ("demo-config", "demo", "1", "schemas/config/demo-config.schema.json",
     "config", "demo,clients", "stable", ADR),
]


def catalog_text(rows: list[tuple[str, ...]] | None = None, version: int = 1) -> str:
    lines = [f"# schemas_version {version}", CATALOG_HEADER]
    lines.extend("\t".join(row) for row in (DEMO_ROWS if rows is None else rows))
    return "\n".join(lines) + "\n"


def contracts_text(*, version: str = "1", marker: str = "schemas_version 1",
                   source: str = "quality/json-schemas.tsv",
                   kind: str = "json-schema-catalog", extra: str = "") -> str:
    row = (
        f"json-schema-catalog\tdemo\t{kind}\t{version}\t{source}\t{marker}\t{ADR}\n")
    return CONTRACTS_HEADER + "\n" + row + extra


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write("include/nexigen/demo/.keep", "")
        self.write(f"docs/adr/{ADR}",
                   "# ADR 0107: Demo JSON schemas\n\n"
                   "- **Status:** Accepted\n"
                   "- **Date:** 2026-12-26\n\n"
                   "`json-schema-contracts` registers `demo-http` and `demo-config`.\n")
        self.write(f"docs/adr/{NEW_ADR}",
                   "# ADR 0199: Demo JSON schemas v2\n\n"
                   "- **Status:** Accepted\n"
                   "- **Date:** 2026-12-26\n\n"
                   "`json-schema-contracts` updates `demo-http`, `demo-config` and `demo-new`.\n")
        self.catalog()
        self.contracts()
        self.schema("observe", "demo-http", DEMO_HTTP_SCHEMA)
        self.schema("config", "demo-config", DEMO_CONFIG_SCHEMA)
        self.examples("demo-http", {
            "valid/one.json": {"version": 1, "name": "one", "mode": "a", "payload": "ok"},
            "valid/two.json": {"version": 1, "name": "two", "mode": "b", "count": 3},
            "invalid/missing_name.json": {"version": 1, "mode": "a", "payload": "ok"},
            "invalid/bad_mode.json": {"version": 1, "name": "x", "mode": "c", "payload": "ok"},
        })
        self.examples("demo-config", {
            "valid/default.json": {"api_key": "abc"},
            "invalid/wrong_type.json": {"api_key": 7},
        })
        self.baseline()

    def cleanup(self) -> None:
        self._temp.cleanup()

    @property
    def baseline_dir(self) -> Path:
        return self.root / "baseline"

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def catalog(self, rows: list[tuple[str, ...]] | None = None,
                version: int = 1) -> Path:
        return self.write("quality/json-schemas.tsv",
                          catalog_text(rows, version))

    def contracts(self, **kwargs: object) -> Path:
        return self.write("quality/platform-contracts.tsv",
                          contracts_text(**kwargs))

    def schema(self, folder: str, schema_id: str,
               document: dict[str, object]) -> Path:
        return self.write(f"schemas/{folder}/{schema_id}.schema.json",
                          json.dumps(document, indent=2) + "\n")

    def examples(self, schema_id: str, files: dict[str, object]) -> None:
        for relative, content in files.items():
            path = self.root / "schemas" / "examples" / schema_id / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(json.dumps(content, indent=2) + "\n", encoding="utf-8")

    def expect(self, schema_id: str, invalid_stem: str,
               path: str, keyword: str) -> None:
        self.write(
            f"schemas/examples/{schema_id}/invalid/{invalid_stem}.expect.json",
            json.dumps({"path": path, "keyword": keyword}) + "\n")

    def baseline(self) -> Path:
        target = self.baseline_dir
        if target.exists():
            shutil.rmtree(target)
        for relative in ("quality/json-schemas.tsv",
                         "schemas/observe/demo-http.schema.json",
                         "schemas/config/demo-config.schema.json",
                         "schemas/observe/demo-new.schema.json"):
            source = self.root / relative
            if source.is_file():
                destination = target / relative
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, destination)
        contract = target / "quality/platform-contracts.tsv"
        contract.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(self.root / "quality/platform-contracts.tsv", contract)
        return target

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root),
             "--baseline", str(self.baseline_dir), *extra],
            capture_output=True, text=True, check=False, timeout=30)


class JsonSchemaCompatibilityGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def http_schema(self, fixture: Fixture) -> dict[str, object]:
        return json.loads(
            (fixture.root / "schemas/observe/demo-http.schema.json").read_text(
                encoding="utf-8"))

    def write_http(self, fixture: Fixture, schema: dict[str, object]) -> None:
        fixture.schema("observe", "demo-http", schema)

    def bump(self, fixture: Fixture, schema_id: str = "demo-http",
             version: int = 2, adr: str = NEW_ADR,
             mark: str = "compatible") -> None:
        rows = [list(row) for row in DEMO_ROWS]
        for row in rows:
            if row[0] == schema_id:
                row[2] = str(version)
                row[7] = adr
        fixture.catalog([tuple(row) for row in rows], version=version)
        fixture.contracts(version=str(version), marker=f"schemas_version {version}")
        if mark == "compatible":
            return
        schema = self.http_schema(fixture) if schema_id == "demo-http" else json.loads(
            (fixture.root / "schemas/config/demo-config.schema.json").read_text(
                encoding="utf-8"))
        schema["x-nexigen-schema"] = f"{schema_id}@{version}"
        if schema_id == "demo-http":
            self.write_http(fixture, schema)
        else:
            fixture.schema("config", "demo-config", schema)

    def test_catalog_schema_and_uniqueness(self) -> None:
        fixture = self.fixture()
        valid = fixture.run_gate("--report")
        # @scenario quality/json-schema-contracts#Catalog schema and uniqueness are validated
        self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
        self.assertIn("schemas=2", valid.stdout)
        self.assertIn("schemas_version=1", valid.stdout)
        self.assertIn("kind config=1", valid.stdout)
        self.assertIn("kind http-json=1", valid.stdout)

        rows = [list(row) for row in DEMO_ROWS]
        rows.append(rows[0])
        fixture.catalog([tuple(row) for row in rows])
        duplicate = fixture.run_gate()
        self.assertEqual(duplicate.returncode, 1)
        self.assertIn("duplicate schema id", duplicate.stdout)

        mutations = {
            1: ("", "owner is required"),
            4: ("unknown-kind", "unknown kind"),
            5: ("Bad,dup,dup", "invalid consumer token"),
            6: ("beta", "unknown status"),
            2: ("0", "positive integer"),
            7: ("0107-missing.md", "not found under docs/adr"),
            3: ("../escape.json", "repo-relative POSIX path"),
        }
        for column, (value, expected) in mutations.items():
            with self.subTest(column=column):
                bad_rows = [list(row) for row in DEMO_ROWS]
                bad_rows[0][column] = value
                fixture.catalog([tuple(row) for row in bad_rows])
                result = fixture.run_gate()
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn(expected, result.stdout)
        fixture.catalog()

        fixture.write(f"docs/adr/{ADR}",
                      "# ADR 0107\n\n- **Status:** Proposed\n\n"
                      "`json-schema-contracts` registers `demo-http` and `demo-config`.\n")
        proposed = fixture.run_gate()
        self.assertEqual(proposed.returncode, 1)
        self.assertIn("is not Accepted", proposed.stdout)

    def test_schema_files_carry_version_metadata(self) -> None:
        # @scenario quality/json-schema-contracts#Schema files carry valid version metadata
        cases = [
            ("$schema", "https://json-schema.org/draft/2019-09/schema", "$schema must be"),
            ("$id", "https://example.com/demo.schema.json", "$id must be"),
            ("type", "array", "root type must be 'object'"),
            ("x-nexigen-schema", "demo-http@2", "x-nexigen-schema must be"),
        ]
        for key, value, expected in cases:
            fixture = self.fixture()
            schema = self.http_schema(fixture)
            schema[key] = value
            self.write_http(fixture, schema)
            result = fixture.run_gate()
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn(expected, result.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["$ref"] = "https://remote.example/schema.json"
        self.write_http(fixture, schema)
        remote = fixture.run_gate()
        self.assertEqual(remote.returncode, 1)
        self.assertIn("only local", remote.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["$ref"] = "#/$defs/absent"
        self.write_http(fixture, schema)
        unresolved = fixture.run_gate()
        self.assertEqual(unresolved.returncode, 1)
        self.assertIn("unresolved local reference", unresolved.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["patternProperties"] = {}
        schema["$defs"]["base"]["x-nexigen-extra"] = True
        self.write_http(fixture, schema)
        keyword = fixture.run_gate()
        self.assertEqual(keyword.returncode, 1)
        self.assertIn("unsupported JSON Schema keyword", keyword.stdout)
        self.assertIn("unknown x-nexigen metadata", keyword.stdout)

    def test_golden_examples_validate_against_schemas(self) -> None:
        # @scenario quality/json-schema-contracts#Golden examples validate against schemas
        fixture = self.fixture()
        fixture.examples("demo-http", {
            "valid/broken.json": {"version": 1, "name": "x", "mode": "z", "payload": "ok"},
        })
        accepted_bad = fixture.run_gate()
        self.assertEqual(accepted_bad.returncode, 1)
        self.assertIn("valid/broken.json", accepted_bad.stdout)
        self.assertIn("oneOf", accepted_bad.stdout)

        fixture = self.fixture()
        fixture.examples("demo-http", {
            "invalid/actually_valid.json": {"version": 1, "name": "x", "mode": "a",
                                            "payload": "ok"},
        })
        accepted_invalid = fixture.run_gate()
        self.assertEqual(accepted_invalid.returncode, 1)
        self.assertIn("invalid/actually_valid.json was accepted", accepted_invalid.stdout)

        fixture = self.fixture()
        fixture.expect("demo-http", "missing_name", "name", "required")
        expectation = fixture.run_gate()
        self.assertEqual(expectation.returncode, 1)
        self.assertIn("did not fail at expected", expectation.stdout)

        fixture = self.fixture()
        fixture.expect("demo-http", "missing_name", "$", "oneOf")
        correct = fixture.run_gate()
        self.assertEqual(correct.returncode, 0, correct.stdout + correct.stderr)
        self.assertIn("valid_examples=3", correct.stdout)

        fixture = self.fixture()
        shutil.rmtree(fixture.root / "schemas/examples/demo-http/invalid")
        missing = fixture.run_gate()
        self.assertEqual(missing.returncode, 1)
        self.assertIn("missing examples directory", missing.stdout)

    def test_malformed_or_unknown_catalog_rows_fail(self) -> None:
        # @scenario quality/json-schema-contracts#Malformed or unknown catalog rows fail
        fixture = self.fixture()
        rows = [list(row) for row in DEMO_ROWS]
        rows[1][3] = "schemas/config/other.schema.json"
        fixture.catalog([tuple(row) for row in rows])
        drift = fixture.run_gate()
        self.assertEqual(drift.returncode, 1)
        self.assertIn("schema_file", drift.stdout)
        self.assertIn("must match", drift.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["x-nexigen-schema"] = "demo-http@9"
        self.write_http(fixture, schema)
        version_drift = fixture.run_gate()
        self.assertEqual(version_drift.returncode, 1)
        self.assertIn("x-nexigen-schema must be 'demo-http@1'", version_drift.stdout)

        fixture = self.fixture()
        fixture.catalog(version=0)
        bad_version = fixture.run_gate()
        self.assertEqual(bad_version.returncode, 1)
        self.assertIn("schemas_version", bad_version.stdout)

        fixture = self.fixture()
        fixture.write("quality/json-schemas.tsv", "bad header\n")
        bad_header = fixture.run_gate()
        self.assertEqual(bad_header.returncode, 1)
        self.assertIn("schemas_version", bad_header.stdout)

        fixture = self.fixture()
        missing_baseline = subprocess.run(
            [sys.executable, str(GATE), "--root", str(fixture.root),
             "--baseline", "does-not-exist.tsv"],
            capture_output=True, text=True, check=False, timeout=30)
        self.assertEqual(missing_baseline.returncode, 2)
        self.assertIn("cannot read baseline", missing_baseline.stderr)

    def test_platform_contract_row_stays_synchronized(self) -> None:
        # @scenario quality/json-schema-contracts#Platform contract row stays synchronized
        fixtures = [
            ("version", {"version": "2"}),
            ("source", {"source": "quality/other.tsv"}),
            ("marker", {"marker": "schemas_version 2"}),
            ("kind", {"kind": "json-schema"}),
        ]
        for name, kwargs in fixtures:
            with self.subTest(name=name):
                fixture = self.fixture()
                fixture.contracts(**kwargs)
                result = fixture.run_gate()
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn("json-schema-catalog row", result.stdout)
                self.assertIn("1", result.stdout)

        fixture = self.fixture()
        fixture.write("quality/platform-contracts.tsv", CONTRACTS_HEADER + "\n")
        missing = fixture.run_gate()
        self.assertEqual(missing.returncode, 1)
        self.assertIn("missing 'json-schema-catalog' row", missing.stdout)

        fixture = self.fixture()
        fixture.contracts(extra="legacy-config\tdemo\tjson-schema\t1\t"
                               "include/nexigen/demo/config.hpp\tmarker\t0104-demo.md\n")
        migration = fixture.run_gate("--report")
        self.assertEqual(migration.returncode, 0, migration.stdout + migration.stderr)
        self.assertIn("migration_candidates=1", migration.stdout)
        self.assertIn("migration_candidate legacy-config", migration.stdout)

        fixture = self.fixture()
        fixture.contracts(extra="demo-http\tdemo\tjson-schema\t2\t"
                               "include/nexigen/demo/config.hpp\tmarker\t0104-demo.md\n")
        mismatch = fixture.run_gate()
        self.assertEqual(mismatch.returncode, 1)
        self.assertIn("does not match catalog version 1", mismatch.stdout)

        fixture = self.fixture()
        fixture.contracts(extra="demo-http\tdemo\tjson-schema\t1\t"
                               "include/nexigen/demo/config.hpp\tmarker\t0104-demo.md\n")
        agreed = fixture.run_gate()
        self.assertEqual(agreed.returncode, 0, agreed.stdout + agreed.stderr)

    def test_removing_or_renaming_property_requires_version_bump(self) -> None:
        # @scenario quality/json-schema-contracts#Removing or renaming a property requires version bump
        fixture = self.fixture()
        schema = self.http_schema(fixture)
        del schema["$defs"]["base"]["properties"]["enabled"]
        self.write_http(fixture, schema)
        rejected = fixture.run_gate()
        self.assertEqual(rejected.returncode, 1, rejected.stdout + rejected.stderr)
        self.assertIn("property 'enabled' removed or renamed", rejected.stdout)
        self.assertIn("baseline 1", rejected.stdout)
        self.assertIn("current 1", rejected.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["properties"]["state"] = schema["$defs"]["base"]["properties"].pop("enabled")
        self.write_http(fixture, schema)
        renamed = fixture.run_gate()
        self.assertEqual(renamed.returncode, 1)
        self.assertIn("property 'enabled' removed or renamed", renamed.stdout)

        self.bump(fixture, mark="bump")
        accepted = fixture.run_gate("--report")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
        self.assertIn("breaking-versioned", accepted.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        del schema["$defs"]["base"]["properties"]["enabled"]
        self.write_http(fixture, schema)
        self.bump(fixture, adr=ADR, mark="bump")
        same_adr = fixture.run_gate()
        self.assertEqual(same_adr.returncode, 1)
        self.assertIn("requires a new accepted ADR", same_adr.stdout)

    def test_required_enum_or_constraint_tightening_requires_version_bump(self) -> None:
        # @scenario quality/json-schema-contracts#Required, enum or constraint tightening requires version bump
        cases = []

        def case(name: str, mutator, expected: str, target: str = "demo-http") -> None:
            fixture = self.fixture()
            if target == "demo-http":
                document = self.http_schema(fixture)
                mutator(document)
                self.write_http(fixture, document)
            else:
                document = json.loads(
                    (fixture.root / "schemas/config/demo-config.schema.json").read_text(
                        encoding="utf-8"))
                mutator(document)
                fixture.schema("config", "demo-config", document)
            result = fixture.run_gate()
            self.assertEqual(result.returncode, 1, f"{name}: {result.stdout}{result.stderr}")
            self.assertIn(expected, result.stdout)
            self.assertIn("baseline 1", result.stdout)
            self.assertIn("current 1", result.stdout)

        case("required", lambda s: s["$defs"]["base"].__setitem__(
            "required", ["version", "name", "mode", "enabled"]),
            "new required property 'enabled'")
        case("enum", lambda s: s["$defs"]["base"]["properties"]["mode"].__setitem__(
            "enum", ["a"]), "enum value 'b' removed")
        case("const", lambda s: s["$defs"]["base"]["properties"].__setitem__(
            "version", {"const": 2}), "const changed")
        case("union", lambda s: s["oneOf"].pop(1),
             "oneOf branch 'GET /two' removed or narrowed")
        case("type", lambda s: s["$defs"]["base"]["properties"].__setitem__(
            "enabled", {"type": "string"}), "type changed")
        case("minimum", lambda s: s["$defs"]["base"]["properties"].__setitem__(
            "name", {"type": "string", "minLength": 2}), "minLength tightened")
        case("pattern", lambda s: s["$defs"]["base"]["properties"]["name"].__setitem__(
            "pattern", "^[a-z]+$"), "pattern constraint added")
        case("additional", lambda s: s.__setitem__(
            "additionalProperties", False), "additionalProperties switched to false",
             target="demo-config")

    def test_additive_optional_change_passes_at_same_version(self) -> None:
        # @scenario quality/json-schema-contracts#Additive optional change passes at same version
        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["properties"]["optional_flag"] = {"type": "boolean"}
        schema["$defs"]["base"]["description"] = "description-only edit"
        self.write_http(fixture, schema)
        additive = fixture.run_gate("--report")
        self.assertEqual(additive.returncode, 0, additive.stdout + additive.stderr)
        self.assertIn("compatible", additive.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["properties"]["name"]["minLength"] = 0
        schema["$defs"]["base"]["required"] = ["version", "name"]
        self.write_http(fixture, schema)
        relaxed = fixture.run_gate("--report")
        self.assertEqual(relaxed.returncode, 0, relaxed.stdout + relaxed.stderr)
        self.assertIn("compatible", relaxed.stdout)

        fixture = self.fixture()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["properties"]["mode"]["enum"].append("d")
        self.write_http(fixture, schema)
        stable = fixture.run_gate()
        self.assertEqual(stable.returncode, 1)
        self.assertIn("enum value 'd' added on stable schema", stable.stdout)

        fixture = self.fixture()
        rows = [list(row) for row in DEMO_ROWS]
        rows[0][6] = "experimental"
        fixture.catalog([tuple(row) for row in rows])
        fixture.baseline()
        schema = self.http_schema(fixture)
        schema["$defs"]["base"]["properties"]["mode"]["enum"].append("d")
        self.write_http(fixture, schema)
        experimental = fixture.run_gate("--report")
        self.assertEqual(experimental.returncode, 0,
                         experimental.stdout + experimental.stderr)
        self.assertIn("compatible", experimental.stdout)

    def test_version_decrease_and_removal_rejected(self) -> None:
        # @scenario quality/json-schema-contracts#Version decrease or removal is rejected
        # Baseline at version 2, current lowered to version 1.
        fixture = self.fixture()
        baseline_catalog = fixture.root / "baseline/quality/json-schemas.tsv"
        baseline_rows = [list(row) for row in DEMO_ROWS]
        baseline_rows[0][2] = "2"
        baseline_rows[0][7] = NEW_ADR
        baseline_catalog.write_text(
            catalog_text([tuple(row) for row in baseline_rows], version=2),
            encoding="utf-8")
        lowered = fixture.run_gate()
        self.assertEqual(lowered.returncode, 1)
        self.assertIn("version decreased from baseline 2 to 1", lowered.stdout)

        fixture = self.fixture()
        rows = [list(row) for row in DEMO_ROWS]
        rows.pop(0)
        fixture.catalog([tuple(row) for row in rows])
        removed = fixture.run_gate()
        self.assertEqual(removed.returncode, 1)
        self.assertIn("schema 'demo-http' removed from catalog", removed.stdout)
        self.assertIn("baseline version 1", removed.stdout)

    def test_new_schema_and_unchanged_baseline_pass(self) -> None:
        # @scenario quality/json-schema-contracts#New schema and unchanged baseline pass
        fixture = self.fixture()
        unchanged = fixture.run_gate("--report")
        self.assertEqual(unchanged.returncode, 0, unchanged.stdout + unchanged.stderr)
        self.assertIn("schemas=2", unchanged.stdout)
        self.assertIn("unchanged", unchanged.stdout)

        new_schema = {
            "$schema": "https://json-schema.org/draft/2020-12/schema",
            "$id": "https://nexigen.local/schemas/observe/demo-new.schema.json",
            "x-nexigen-schema": "demo-new@1",
            "title": "Demo new schema",
            "type": "object",
            "additionalProperties": False,
            "properties": {"value": {"type": "string"}},
            "required": ["value"],
        }
        fixture.schema("observe", "demo-new", new_schema)
        fixture.examples("demo-new", {
            "valid/default.json": {"value": "ok"},
            "invalid/missing.json": {},
        })
        rows = [list(row) for row in DEMO_ROWS]
        rows.append(("demo-new", "demo", "1", "schemas/observe/demo-new.schema.json",
                     "http-json", "demo", "stable", NEW_ADR))
        fixture.catalog([tuple(row) for row in rows])
        added = fixture.run_gate("--report")
        self.assertEqual(added.returncode, 0, added.stdout + added.stderr)
        self.assertIn("schemas=3", added.stdout)
        self.assertIn("new", added.stdout)

    def test_gate_fixture_tests_cover_failure_modes(self) -> None:
        # @scenario quality/json-schema-contracts#Gate fixture tests cover failure modes
        fixture = self.fixture()
        cases = {
            "malformed row": lambda f: f.write(
                "quality/json-schemas.tsv", "bad\n"),
            "schema metadata drift": lambda f: self.write_http(
                f, dict(self.http_schema(f), **{"x-nexigen-schema": "demo-http@2"})),
            "invalid accepted": lambda f: f.examples(
                "demo-http", {"invalid/ok.json": {"version": 1, "name": "x",
                                                  "mode": "a", "payload": "ok"}}),
            "breaking property": lambda f: self.write_http(
                f, (lambda s: (s["$defs"]["base"]["properties"].pop("enabled"), s)[1])(
                    self.http_schema(f))),
            "version decrease": lambda f: (
                f.catalog(version=1),
                (f.root / "baseline/quality/json-schemas.tsv").write_text(
                    catalog_text(DEMO_ROWS, version=2), encoding="utf-8")),
            "platform contract": lambda f: f.contracts(version="2"),
        }
        for name, mutate in cases.items():
            with self.subTest(name=name):
                current = self.fixture()
                mutate(current)
                result = current.run_gate()
                self.assertNotEqual(result.returncode, 0,
                                    f"{name}: {result.stdout}{result.stderr}")

    def test_gate_runs_in_quality_gate_runner_and_ctest(self) -> None:
        # @scenario quality/json-schema-contracts#Gate runs in quality-gate runner and CTest
        runner = (REPO_ROOT / "cmake/quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn('"check_json_schema_compatibility"', runner)
        cmake = (REPO_ROOT / "tests/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("nexigen_json_schema_compatibility_gate", cmake)
        self.assertIn("nexigen_json_schema_compatibility_gate_selftest", cmake)
        self.assertIn("check_json_schema_compatibility.py", cmake)
        self.assertGreaterEqual(cmake.count("nexigen_json_schema_compatibility_gate"), 4)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    def test_traceability_and_scenario_map_reflect_capability(self) -> None:
        # @scenario quality/json-schema-contracts#Traceability and scenario map reflect the capability
        traceability = (REPO_ROOT / "quality/traceability.tsv").read_text(encoding="utf-8")
        self.assertIn("quality/json-schema-contracts", traceability)
        self.assertIn("nexigen_json_schema_compatibility_gate_selftest", traceability)
        risk = (REPO_ROOT / "quality/traceability-risk.tsv").read_text(encoding="utf-8")
        row = next((line for line in risk.splitlines()
                    if line.startswith("quality/json-schema-contracts\t")), "")
        self.assertTrue(row.startswith("quality/json-schema-contracts\tstandard\t100.0\t"),
                        row)
        self.assertIn("23/23", row)

    def test_adr_and_docs_record_schema_policy(self) -> None:
        # @scenario quality/json-schema-contracts#ADR and documentation record the schema policy
        adr_text = (REPO_ROOT / "docs/adr/0107-json-schema-contracts.md").read_text(
            encoding="utf-8")
        self.assertIn("Accepted", adr_text)
        self.assertIn("platform-contracts", adr_text)
        for schema_id in REAL_SCHEMAS:
            self.assertIn(schema_id, adr_text)
        policy = (REPO_ROOT / "docs/agents/json-schemas.md").read_text(encoding="utf-8")
        for token in ("quality/json-schemas.tsv", "compatibility", "golden",
                      "migration", "Review checklist", "2020-12"):
            self.assertIn(token, policy)
        rules = (REPO_ROOT / "docs/agents/architecture-rules.md").read_text(encoding="utf-8")
        self.assertIn("quality/json-schemas.tsv", rules)
        agents = (REPO_ROOT / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("docs/agents/json-schemas.md", agents)
        platform = (REPO_ROOT / "docs/agents/platform-contracts.md").read_text(
            encoding="utf-8")
        self.assertIn("json-schema-catalog", platform)
        observe = (REPO_ROOT / "docs/observe.md").read_text(encoding="utf-8")
        self.assertIn("schemas/observe", observe)
        changelog = (REPO_ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        self.assertIn("json-schema-contracts", changelog)


if __name__ == "__main__":
    unittest.main()
