#!/usr/bin/env python3
"""Surface and guard scenario tests for quality/json-schema-compiled-data (ADR 0126).

Scenarios 1-12 (generated declaration headers, compiled units, ceilings,
manifest and drift guards). Shared helpers live in the support module (ADR 0127).
"""

from __future__ import annotations

import re
import unittest

from json_schema_compiled_data_support import (
    CAPABILITY,
    ENGINE_TOKENS,
    EXPECTED_HEADER_LINES,
    EXPECTED_TOTAL_LINES,
    EXPECTED_UNIT_LINES,
    HEADER_FORBIDDEN,
    HEADER_LIMIT,
    MANIFEST,
    PAIRS,
    ROOT,
    UNIT_LIMIT,
    assert_selftest,
    manifest_rows,
    pair_paths,
    profile_map,
    read,
    run_gate,
    run_script,
)


class JsonSchemaCompiledDataTest(unittest.TestCase):
    def test_each_owner_has_a_declaration_header_and_compiled_unit(self) -> None:
        # @scenario quality/json-schema-compiled-data#Each owner has a declaration header and compiled unit
        self.assertEqual(len(PAIRS), 10)
        for owner, _manifest_owner, base, namespace, schemas in PAIRS:
            header_path, source_path = pair_paths(owner)
            for relative in (header_path, source_path):
                self.assertTrue((ROOT / relative).is_file(), relative)
                self.assertTrue((ROOT / relative).stat().st_size > 0, relative)
            header = read(header_path)
            source = read(source_path)
            self.assertIn(f"namespace {namespace}::generated_json_schema {{",
                          header)
            self.assertIn(f"namespace {namespace}::generated_json_schema {{",
                          source)
            for schema in schemas:
                self.assertRegex(header, rf"schema: {re.escape(schema)}@\d+")
                self.assertRegex(source, rf"schema: {re.escape(schema)}@\d+")
                symbol = "validate_" + schema.replace("-", "_")
                self.assertIn(f"bool {symbol}(", header)
                self.assertIn(f"bool {symbol}(", source)

    def test_generated_headers_are_declaration_only(self) -> None:
        # @scenario quality/json-schema-compiled-data#Generated headers are declaration-only
        rows_by_owner = profile_map()
        for owner, manifest_owner, _base, namespace, schemas in PAIRS:
            header_path, _source_path = pair_paths(owner)
            header = read(header_path)
            self.assertIn("#include <nexigen/core/json_field.hpp>", header)
            self.assertIn("#include <nlohmann/json.hpp>", header)
            self.assertIn(
                "using ValidationFailure = "
                "::nexigen::core::detail::json_schema::ValidationFailure;",
                header)
            self.assertIn(f"namespace {namespace}::generated_json_schema {{",
                          header)
            for schema in schemas:
                self.assertRegex(header, rf"schema: {re.escape(schema)}@\d+")
                base_symbol = "validate_" + schema.replace("-", "_")
                self.assertIn(f"bool {base_symbol}(", header)
            for row in rows_by_owner[manifest_owner]:
                if row["schema"] not in schemas:
                    continue
                self.assertIn(f"bool {row['validator_symbol']}(", header)
                if row["normalizer_symbol"] != "-":
                    self.assertIn(
                        f"void {row['normalizer_symbol']}(nlohmann::json& value) noexcept;",
                        header)
            for token in HEADER_FORBIDDEN:
                self.assertNotIn(token, header, f"{header_path}: {token}")
            self.assertNotIn("inline bool validate_", header)
            self.assertNotIn("inline void normalize_", header)

    def test_compiled_units_own_descriptor_tables_and_definitions(self) -> None:
        # @scenario quality/json-schema-compiled-data#Compiled units own descriptor tables and definitions
        rows_by_owner = profile_map()
        all_sources = ""
        for owner, manifest_owner, _base, namespace, schemas in PAIRS:
            header_path, source_path = pair_paths(owner)
            source = read(source_path)
            all_sources += source
            self.assertIn('#include "json_schema_validation.hpp"', source)
            self.assertIn(f"namespace {namespace}::generated_json_schema {{",
                          source)
            self.assertIn("namespace detail {", source)
            self.assertIn("constexpr", source)
            self.assertIn("// fields:", source)
            self.assertIn("// property:", source)
            self.assertIn("// node:", source)
            for table in ("kStrings_", "kLiterals_", "kEnumLiterals_",
                          "kProperties_", "kRequired_", "kNodeLists_",
                          "kNodes_", "kSchema_"):
                self.assertIn(table, source, f"{source_path}: {table}")
            for schema in schemas:
                base_symbol = "validate_" + schema.replace("-", "_")
                self.assertIn(f"bool {base_symbol}(", source)
                self.assertRegex(source, rf"schema: {re.escape(schema)}@\d+")
            for row in rows_by_owner[manifest_owner]:
                if row["schema"] not in schemas:
                    continue
                self.assertIn(f"bool {row['validator_symbol']}(", source)
                if row["normalizer_symbol"] != "-":
                    self.assertIn(
                        f"void {row['normalizer_symbol']}(nlohmann::json& value) noexcept {{",
                        source)
            self.assertIn("detail::validate_descriptor(", source)
            if owner == "exec":
                self.assertIn("// profile: manifest", source)
                self.assertIn("detail::normalize_lowercase_path(value,", source)
                self.assertIn("std::string_view(\"apps[].startup_configs[]."
                              "dependencies[].state\", 45u)", source)
            for token in ENGINE_TOKENS + ("inline bool validate_",):
                self.assertNotIn(token, source, f"{source_path}: {token}")
            for token in ("ifstream", "fopen"):
                self.assertNotIn(token, source)
            self.assertNotIn("python", source.lower())
            self.assertNotIn("nexigen/tools/contracts",
                             read(header_path) + source)
        self.assertIn("// profile: manifest", all_sources)
        for archive in ("src", "tools"):
            for path_root in (ROOT / archive,):
                for path in path_root.rglob("json_schema_validation.hpp"):
                    relative = path.relative_to(ROOT).as_posix()
                    self.assertFalse(relative.startswith("include/"))

    def test_generated_units_stay_private_and_owner_local(self) -> None:
        # @scenario quality/json-schema-compiled-data#Generated units stay private and owner-local
        include_root = ROOT / "include"
        for path in include_root.rglob("*"):
            self.assertNotIn("json_schema_validation", path.name, str(path))
        for source in list((ROOT / "src").rglob("*.cpp")) + list(
                (ROOT / "tools").rglob("*.cpp")):
            relative = source.relative_to(ROOT).as_posix()
            if "/generated/" in relative:
                continue
            text = source.read_text(encoding="utf-8", errors="ignore")
            if "generated/json_schema_validation.hpp" not in text:
                continue
            if relative.startswith("src/"):
                module = relative.split("/", 2)[1]
                expected = f"src/{module}/generated/json_schema_validation.hpp"
                include = "#include \"generated/json_schema_validation.hpp\""
                exec_include = "#include \"../generated/json_schema_validation.hpp\""
                self.assertTrue(include in text or exec_include in text,
                                relative)
                self.assertTrue(expected.endswith("json_schema_validation.hpp"))
            else:
                tool = relative.split("/", 2)[1]
                self.assertEqual(tool in ("nexigen-observe", "nexigen-probe"),
                                 True, relative)
        for cmake in list((ROOT / "src").rglob("CMakeLists.txt")) + [
                ROOT / "tools/nexigen-observe/CMakeLists.txt",
                ROOT / "tools/nexigen-probe/CMakeLists.txt"]:
            text = cmake.read_text(encoding="utf-8")
            self.assertNotIn("generated/json_schema_validation.hpp", text,
                             str(cmake))
        recorder_source = read("src/recorder/generated/json_schema_validation.cpp")
        self.assertIn("namespace nexigen::recorder", recorder_source)
        self.assertNotIn("nexigen::exec", recorder_source)
        self.assertNotIn("src/exec", recorder_source)
        facts = run_gate("check_architecture_docs.py", "--show-facts")
        self.assertIn("modules: 19", facts)
        self.assertIn("cli_tools: 23", facts)
        self.assertIn("headers_public: 500", facts)
        self.assertEqual(len([line for line in read(
            "cmake/public-surface.tsv").splitlines()
            if line and not line.startswith("#")]), 6)
        run_gate("check_layering.py")
        run_gate("check_detail_privacy.py")
        self.assertFalse(any(path.is_file() and "json_schema_validation" in
                             path.name for path in include_root.rglob("*")))

    def test_measured_header_and_unit_volumes_stay_below_ceilings(self) -> None:
        # @scenario quality/json-schema-compiled-data#Measured header and unit volumes stay below ceilings
        headers = {path: len(read(path).splitlines())
                   for path in [pair_paths(owner)[0] for owner, *_ in PAIRS]}
        units = {path: len(read(path).splitlines())
                 for path in [pair_paths(owner)[1] for owner, *_ in PAIRS]}
        self.assertEqual(sum(headers.values()), EXPECTED_HEADER_LINES)
        self.assertEqual(sum(units.values()), EXPECTED_UNIT_LINES)
        self.assertGreater(EXPECTED_HEADER_LINES, 0)
        self.assertGreater(EXPECTED_UNIT_LINES, 0)
        self.assertLessEqual(sum(headers.values()), HEADER_LIMIT)
        self.assertLessEqual(sum(units.values()), UNIT_LIMIT)
        self.assertEqual(sum(headers.values()) + sum(units.values()),
                         EXPECTED_TOTAL_LINES)
        report = run_gate("check_json_contract_generated.py", "--report")
        self.assertIn(f"production_header_lines={EXPECTED_HEADER_LINES}", report)
        self.assertIn(f"production_unit_lines={EXPECTED_UNIT_LINES}", report)
        self.assertIn(f"production_lines={EXPECTED_TOTAL_LINES}", report)
        self.assertIn("production_engine_copies=0", report)
        self.assertIn("production_validators=24", report)
        self.assertIn("production_profiles=26", report)
        self.assertIn("production_normalizers=1", report)
        self.assertIn("production_owners=9", report)
        adr = read("docs/adr/0126-compiled-schema-data.md")
        self.assertIn(str(EXPECTED_HEADER_LINES), adr)
        self.assertIn(str(EXPECTED_UNIT_LINES), adr)
        self.assertIn("800", adr)
        self.assertIn("8 000", adr)
        for owner, _manifest_owner, _base, _namespace, _schemas in PAIRS:
            header_path, unit_path = pair_paths(owner)
            self.assertIn(
                f"| {owner} | {headers[header_path]} | {units[unit_path]} |",
                adr)

    def test_oversized_header_or_unit_fails_closed(self) -> None:
        # @scenario quality/json-schema-compiled-data#Oversized header or unit fails closed
        generator = "\n".join(read(path) for path in (
            "cmake/generate_json_schema_contracts.py",
            "cmake/json_contract_model.py",
            "cmake/json_contract_compiler.py",
            "cmake/json_contract_render.py",
            "cmake/json_contract_guard.py",
        ))
        self.assertIn(f"MAX_PRODUCTION_HEADER_LINES = {HEADER_LIMIT}", generator)
        self.assertIn(f"MAX_PRODUCTION_UNIT_LINES = {UNIT_LIMIT}", generator)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures")

    def test_tables_or_definitions_in_a_header_fail_closed(self) -> None:
        # @scenario quality/json-schema-compiled-data#Tables or definitions in a header fail closed
        generator = "\n".join(read(path) for path in (
            "cmake/generate_json_schema_contracts.py",
            "cmake/json_contract_model.py",
            "cmake/json_contract_compiler.py",
            "cmake/json_contract_render.py",
            "cmake/json_contract_guard.py",
        ))
        for token in ("kNodes_", "kSchema_", "constexpr", "validate_descriptor(",
                      "normalize_lowercase_path(", "namespace detail",
                      "noexcept {"):
            self.assertIn(f'"{token}"', generator)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures")

    def test_engine_reintroduction_in_either_output_fails_closed(self) -> None:
        # @scenario quality/json-schema-compiled-data#Engine reintroduction in either output fails closed
        report = run_gate("check_json_contract_generated.py", "--report")
        self.assertIn("production_engine_copies=0", report)
        generator = "\n".join(read(path) for path in (
            "cmake/generate_json_schema_contracts.py",
            "cmake/json_contract_model.py",
            "cmake/json_contract_compiler.py",
            "cmake/json_contract_render.py",
            "cmake/json_contract_guard.py",
        ))
        for token in ENGINE_TOKENS:
            self.assertIn(f'"{token}"', generator)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures")

    def test_write_mode_emits_paired_outputs_and_manifest_v3(self) -> None:
        # @scenario quality/json-schema-compiled-data#Write mode emits paired outputs and manifest v3
        rows = manifest_rows()
        self.assertEqual(len(rows), 26)
        self.assertEqual(sum(1 for row in rows if row["source"].endswith(
            "generated/json_schema_validation.cpp")), 26)
        self.assertEqual(sum(1 for row in rows if row["header"].endswith(
            "generated/json_schema_validation.hpp")), 26)
        for row in rows:
            self.assertEqual(
                row["source"], row["header"].replace(".hpp", ".cpp"))
            self.assertRegex(row["sha256"], r"^[0-9a-f]{64}$")
        test_support = read("tools/json-contracts/generated/"
                            "json_schema_descriptors.tsv")
        self.assertIn("# json_descriptors 1", test_support)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_generator_emits_descriptors_for_every_schema")
        self.assertEqual(run_script("cmake/generate_json_schema_contracts.py",
                                    "--root", str(ROOT), "--check").returncode,
                         0)

    def test_paired_outputs_are_deterministic_and_portable(self) -> None:
        # @scenario quality/json-schema-compiled-data#Paired outputs are deterministic and portable
        files = []
        for owner, *_ in PAIRS:
            files.extend(pair_paths(owner))
        files.append(MANIFEST)
        for relative in files:
            text = read(relative)
            self.assertNotIn(str(ROOT), text)
            self.assertNotIn("/tmp/", text)
            self.assertIsNone(re.search(r"\d{4}-\d{2}-\d{2}T\d{2}:", text))
        result = run_script("cmake/generate_json_schema_contracts.py",
                            "--root", str(ROOT), "--check")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_generated_output_is_deterministic")
        report = run_gate("check_json_contract_generated.py", "--report")
        self.assertIn("production_engine_copies=0", report)
        self.assertIn(f"production_header_lines={EXPECTED_HEADER_LINES}", report)
        self.assertIn(f"production_unit_lines={EXPECTED_UNIT_LINES}", report)
        self.assertIn("production owner=exec", report)

    def test_drift_in_either_paired_file_or_manifest_fails_closed(self) -> None:
        # @scenario quality/json-schema-compiled-data#Drift in either paired file or manifest fails closed
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_production_drift_check_fails_stale_and_hand_edit",
                        "test_production_manifest_owner_header_symbol_mismatch_fails")

    def test_invalid_schema_fails_generation_without_partial_writes(self) -> None:
        # @scenario quality/json-schema-compiled-data#Invalid schema fails generation without partial writes
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_unsupported_keyword_or_malformed_schema_fails_generation")


if __name__ == "__main__":
    unittest.main()
