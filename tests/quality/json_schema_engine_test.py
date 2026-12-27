#!/usr/bin/env python3
"""Shared JSON schema engine and Python/C++ parity oracle tests (ADR 0109)."""

from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CMAKE_DIR = REPO_ROOT / "cmake"
if str(CMAKE_DIR) not in sys.path:
    sys.path.insert(0, str(CMAKE_DIR))

import json_schema_engine as engine  # noqa: E402

PARITY_DIR = REPO_ROOT / "tests" / "contracts" / "fixtures" / "parity"
PARITY_MANIFEST = PARITY_DIR / "manifest.tsv"
GATE_SOURCE = CMAKE_DIR / "check_json_schema_compatibility.py"


def load_real_schemas() -> dict[str, dict[str, object]]:
    text = (REPO_ROOT / engine.DEFAULT_REGISTRY).read_text(encoding="utf-8")
    version, rows, errors = engine.parse_catalog(text, REPO_ROOT, check_tree=True)
    if errors or version is None:
        raise AssertionError(f"invalid catalog: {errors}")
    schemas: dict[str, dict[str, object]] = {}
    for row in rows:
        schema, schema_errors = engine.load_checked_schema(REPO_ROOT, row)
        if schema is None or schema_errors:
            raise AssertionError(f"invalid schema {row['schema']}: {schema_errors}")
        schemas[str(row["schema"])] = schema
    return schemas


def load_profile_map() -> dict[tuple[str, str], dict[str, object]]:
    text = (REPO_ROOT / engine.DEFAULT_REGISTRY).read_text(encoding="utf-8")
    _version, catalog_rows, errors = engine.parse_catalog(text, REPO_ROOT, check_tree=True)
    if errors:
        raise AssertionError(f"invalid catalog: {errors}")
    _pversion, rows, errors = engine.load_profiles(REPO_ROOT, None, catalog_rows)
    if errors:
        raise AssertionError(f"invalid profiles: {errors}")
    return {(str(row["schema"]), str(row["profile"])): row for row in rows}


def parity_rows() -> list[tuple[str, str, bool, str, str, str]]:
    rows: list[tuple[str, str, bool, str, str, str]] = []
    for raw in PARITY_MANIFEST.read_text(encoding="utf-8").splitlines():
        if not raw or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        name, schema_id, ok_text, path, keyword = cells[:5]
        mode = cells[5] if len(cells) > 5 else "full"
        rows.append((name, schema_id, ok_text == "true", path, keyword, mode))
    return rows


class JsonSchemaEngineTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.schemas = load_real_schemas()

    def test_catalog_and_examples_load_through_shared_engine(self) -> None:
        # @scenario quality/json-schema-conformance#Python gate validates examples through shared engine
        self.assertEqual(len(self.schemas), 28)
        valid_total = 0
        invalid_total = 0
        for schema_id, schema in self.schemas.items():
            valid, invalid = engine.discover_examples(REPO_ROOT, schema_id)
            valid_total += len(valid)
            invalid_total += len(invalid)
            for kind, files in (("valid", valid), ("invalid", invalid)):
                for path in files:
                    instance = json.loads(path.read_text(encoding="utf-8"))
                    failures = engine.validate_instance(instance, schema, schema)
                    if kind == "valid":
                        self.assertFalse(failures, f"{path}: {failures[:1]}")
                    else:
                        self.assertTrue(failures, f"{path} was accepted")
        self.assertEqual(valid_total, 62)
        self.assertEqual(invalid_total, 114)
        gate_text = GATE_SOURCE.read_text(encoding="utf-8")
        self.assertIn("from json_schema_engine import", gate_text)
        self.assertNotIn("def validate_instance", gate_text)
        self.assertNotIn("def validate_schema_document", gate_text)

    def test_parity_fixture_corpus_matches_oracle(self) -> None:
        # @scenario quality/json-schema-conformance#Nested references and unions match across engines
        rows = parity_rows()
        profiles = load_profile_map()
        self.assertGreaterEqual(len(rows), 80)
        seen_schemas = set()
        seen_keywords = set()
        seen_modes = set()
        for name, schema_id, expect_ok, expect_path, expect_keyword, mode in rows:
            with self.subTest(fixture=name):
                self.assertIn(schema_id, self.schemas)
                seen_schemas.add(schema_id)
                seen_modes.add(mode)
                instance = json.loads((PARITY_DIR / "files" / name).read_text(encoding="utf-8"))
                if mode == "full":
                    failures = engine.validate_instance(instance, self.schemas[schema_id],
                                                        self.schemas[schema_id])
                elif mode in ("partial", "manifest"):
                    profile_name = mode
                    failures = engine.validate_with_profile(
                        instance, self.schemas[schema_id], self.schemas[schema_id],
                        profiles[(schema_id, profile_name)])
                elif mode == "normalize_full":
                    failures = engine.validate_with_profile(
                        instance, self.schemas[schema_id], self.schemas[schema_id],
                        profiles[(schema_id, "full")])
                else:
                    self.fail(f"unknown parity mode {mode}")
                if expect_ok:
                    self.assertFalse(failures, f"{name}: {failures[:1]}")
                    continue
                self.assertTrue(failures, f"{name} was accepted")
                first = failures[0]
                self.assertEqual(engine._display_path(first.path), expect_path)
                self.assertEqual(first.keyword, expect_keyword)
                seen_keywords.add(first.keyword)
        self.assertEqual(seen_schemas, set(self.schemas))
        self.assertEqual(seen_modes, {"full", "partial", "manifest", "normalize_full"})
        for keyword in ("type", "required", "additionalProperties", "enum", "const",
                        "oneOf", "anyOf", "minimum", "maximum", "minLength",
                        "maxLength", "pattern", "maxItems"):
            self.assertIn(keyword, seen_keywords)
        # The corpus also exercises local $ref/$defs, allOf, items and
        # prefixItems through valid and nested-error fixtures.
        fixture_names = {row[0] for row in rows}
        for name in ("metrics_bridge_maximum.json", "logging_ref_required.json",
                     "application_prefix_maximum.json", "application_items_type.json",
                     "suite_additional_schema.json"):
            self.assertIn(name, fixture_names)

    def test_invalid_schema_metadata_fails_closed(self) -> None:
        # @scenario quality/json-schema-conformance#Invalid schema metadata fails closed
        row = {
            "schema": "demo-config",
            "version_text": "1",
            "schema_file": "schemas/config/demo-config.schema.json",
        }
        base_schema = {
            "$schema": "https://json-schema.org/draft/2020-12/schema",
            "$id": "https://nexigen.local/schemas/config/demo-config.schema.json",
            "x-nexigen-schema": "demo-config@1",
            "type": "object",
            "properties": {"name": {"type": "string"}},
        }
        cases = [
            ("draft", {**base_schema, "$schema": "https://json-schema.org/draft/2019-09/schema"},
             "$schema must be"),
            ("id", {**base_schema, "$id": "https://example.com/wrong.json"}, "$id must be"),
            ("root", {**base_schema, "type": "array"}, "root type must be 'object'"),
            ("ref", {**base_schema, "properties": {"name": {"$ref": "https://remote/x.json"}}},
             "only local"),
            ("unresolved", {**base_schema, "properties": {"name": {"$ref": "#/$defs/missing"}}},
             "unresolved local reference"),
            ("keyword", {**base_schema, "properties": {"name": {"type": "string",
                                                               "patternProperties": {}}}},
             "unsupported JSON Schema keyword"),
            ("metadata", {**base_schema, "x-nexigen-extra": True}, "unknown x-nexigen metadata"),
            ("marker", {**base_schema, "x-nexigen-schema": "demo-config@2"},
             "x-nexigen-schema must be"),
        ]
        for name, schema, expected in cases:
            with self.subTest(name=name):
                errors = engine.validate_schema_document(schema, row, REPO_ROOT)
                self.assertTrue(errors, name)
                self.assertTrue(any(expected in message for message in errors),
                                f"{name}: {errors}")

    def test_profiles_parser_accepts_any_positive_version(self) -> None:
        _version, catalog_rows, catalog_errors = engine.parse_catalog(
            (REPO_ROOT / engine.DEFAULT_REGISTRY).read_text(encoding="utf-8"),
            REPO_ROOT, check_tree=True)
        self.assertFalse(catalog_errors)
        schemas = load_real_schemas()
        text = (REPO_ROOT / engine.DEFAULT_PROFILES).read_text(encoding="utf-8")
        bumped = text.replace("# schema_profiles 1", "# schema_profiles 7", 1)
        version, rows, errors = engine.parse_profiles(
            bumped, REPO_ROOT, catalog_rows, schemas)
        self.assertFalse(errors)
        self.assertEqual(version, 7)
        self.assertEqual(len(rows), 26)
        malformed = text.replace("# schema_profiles 1", "# schema_profiles 0", 1)
        bad_version, _bad_rows, bad_errors = engine.parse_profiles(
            malformed, REPO_ROOT, catalog_rows, schemas)
        self.assertIsNone(bad_version)
        self.assertTrue(any("# schema_profiles N" in error for error in bad_errors),
                        bad_errors)

    def test_shared_engine_validation_accepts_emitted_shape_and_rejects_drift(self) -> None:
        schema = self.schemas["metrics-bridge-config"]
        valid = {"process": "metrics_bridge"}
        self.assertFalse(engine.validate_instance(valid, schema, schema))
        invalid = {"process": "metrics_bridge", "unknown": True}
        failures = engine.validate_instance(invalid, schema, schema)
        self.assertEqual((failures[0].path, failures[0].keyword),
                         ("", "additionalProperties"))


if __name__ == "__main__":
    unittest.main()
