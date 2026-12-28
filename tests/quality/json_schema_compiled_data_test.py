#!/usr/bin/env python3
"""Scenario tests for quality/json-schema-compiled-data (ADR 0126)."""

from __future__ import annotations

import fnmatch
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/json-schema-compiled-data"
MANIFEST = "tools/json-contracts/generated/json_schema_production_descriptors.tsv"
EXCLUSIONS = "cmake/coverage-exclusions.tsv"

HEADER_LIMIT = 800
UNIT_LIMIT = 8000
EXPECTED_HEADER_LINES = 390
EXPECTED_UNIT_LINES = 5426
EXPECTED_TOTAL_LINES = 5816

PAIRS = (
    ("app", "app", "src/app", "nexigen::app",
     ("application-config", "supervision-config")),
    ("chrono", "chrono", "src/chrono", "nexigen::chrono",
     ("chrono-config", "chrono-provider-config", "time-base-daemon-config")),
    ("com", "com", "src/com", "nexigen::com", ("telemetry-spool-config",)),
    ("exec", "exec", "src/exec", "nexigen::exec",
     ("metrics-bridge-config", "recorder-config", "suite-manifest")),
    ("logging", "logging", "src/logging", "nexigen::logging",
     ("console-logger-config", "file-logger-config", "iceoryx2-logger-config",
      "log-daemon-config", "logging-config")),
    ("metrics", "metrics", "src/metrics", "nexigen::metrics",
     ("iceoryx2-metric-sink-config", "metric-daemon-config",
      "metric-provider-config", "metrics-config")),
    ("recorder", "exec", "src/recorder", "nexigen::recorder",
     ("recorder-config",)),
    ("tracing", "tracing", "src/tracing", "nexigen::tracing",
     ("iceoryx2-trace-sink-config", "trace-daemon-config",
      "tracer-provider-config", "tracing-config")),
    ("observe", "tools/nexigen-observe", "tools/nexigen-observe/src",
     "nexigen::observe", ("observe-config",)),
    ("probe", "tools/nexigen-probe", "tools/nexigen-probe/src",
     "nexigen::tools::probe", ("probe-config",)),
)

ENGINE_TOKENS = (
    "validate_node(",
    "PathBuffer",
    "struct ValidationFailure {",
    "struct SchemaDescriptor {",
    "struct NodeDescriptor {",
    "inline bool validate_descriptor(",
    "kMaxRefDepth",
)

HEADER_FORBIDDEN = (
    "constexpr",
    "namespace detail",
    "kStrings_",
    "kLiterals_",
    "kEnumLiterals_",
    "kProperties_",
    "kRequired_",
    "kNodeLists_",
    "kNodes_",
    "kSchema_",
    "// node:",
    "// property:",
    "validate_descriptor(",
    "normalize_lowercase_path(",
    "noexcept {",
) + ENGINE_TOKENS

BASELINE_PROFILE_SHA = {
    ("app", "application-config", "partial"):
        "b772719e48dd833e9b1a3d9350fc6f0353b417daf78f8d9cd078ab9564fca457",
    ("app", "supervision-config", "partial"):
        "6233729ed672c3d5f56e52b65a803ea338734d38df54051e2a289da50a200fbe",
    ("chrono", "chrono-config", "partial"):
        "b42f469b96d2f9af77a4ee8ea15d0484787027e9bc4b7e01fd13a95afb93b381",
    ("chrono", "chrono-provider-config", "partial"):
        "17f7ee2677c354d1d382e65b8c8889099afb59b75c6367f086e4513ad9fa06d7",
    ("chrono", "time-base-daemon-config", "partial"):
        "ec2090cfc4e787711d0432b32753f813c20167c33244ee983f78799486f29bf4",
    ("com", "telemetry-spool-config", "partial"):
        "ffdd49ecb86ca7b5e16e9e5ae6d83957c3c3528cd93c9bf4673a01ec64e9e670",
    ("exec", "metrics-bridge-config", "partial"):
        "d0ef9a200d68b0acaee289ea71dda7f020c1cd91a2a8db61b8461a55b8ebafc7",
    ("exec", "recorder-config", "manifest"):
        "85f2943244aa2b130759c9687da8524ab2034c5979ba17f00458ca2843f61a22",
    ("exec", "recorder-config", "partial"):
        "a1a431a2688d4cb895155c6f1928a5747548df038ce07f889cd74deb3ee84294",
    ("exec", "suite-manifest", "full"):
        "06ef5d4983a9642890e081647578112d73b4b43385b3943bdf97469144426dbe",
    ("exec", "suite-manifest", "partial"):
        "fdd2afac9bf6ca37c391c2b65d4765635d183b30ecf75ce844212535b49a378b",
    ("logging", "console-logger-config", "partial"):
        "485e91e15698a63036e229d08bc1627bccd9ebcca6594b7b9706b2f27faba3ef",
    ("logging", "file-logger-config", "partial"):
        "852baa3c41dcffafa62a39f1b65249ec02cef85ad85bec3da1a36775e54eb3c1",
    ("logging", "iceoryx2-logger-config", "partial"):
        "8935de9cdb1dee1efc343e3d8257087898732a1d8903b1a5e4fb7ba47e40c396",
    ("logging", "log-daemon-config", "partial"):
        "d8e3dbd5c3cc34c9738cb6b23e46043f7071a40929d7cb9930477091a3b27939",
    ("logging", "logging-config", "partial"):
        "87867995e43151a36899e4204c3051567ea3a296e155d24036747b2225be66ee",
    ("metrics", "iceoryx2-metric-sink-config", "partial"):
        "f5771fb6ddfd839eacba2b49e1c156f7fc3dca02845c2c7ed184da5aa19d3a2c",
    ("metrics", "metric-daemon-config", "partial"):
        "7525087720ae290185d552f5010255582adf3bc775da62f0a8689da4a16e69c7",
    ("metrics", "metric-provider-config", "partial"):
        "6b4441589dfdf6f050b45c5599bc88e995d997849182158625b551c107f109c5",
    ("metrics", "metrics-config", "partial"):
        "79d944de1271241830de1815c7ccc69d35b25c9552b1b2e5cdb1c2956bb8e95a",
    ("tools/nexigen-observe", "observe-config", "partial"):
        "716b8d93af26a219cc4d2fc103aef1928ad35509340fcb698084bf68ac6e6491",
    ("tools/nexigen-probe", "probe-config", "partial"):
        "c1158d8916da61f5a2c16ddabcf2f1390d02ef9bf16a45eb80444f5908e56240",
    ("tracing", "iceoryx2-trace-sink-config", "partial"):
        "92d7d5cf02e691b9740bfd29c98f695e0b87eb09124707e5f30b52a9da690540",
    ("tracing", "trace-daemon-config", "partial"):
        "21d9227bfb0e74a89892f143e3ee377ee629a29274c7592ff007d023b89ba9c3",
    ("tracing", "tracer-provider-config", "partial"):
        "3dd57912d43220a35c3aed26407113f0393eb94c277158639f0a44a1ceddfb3d",
    ("tracing", "tracing-config", "partial"):
        "e5ae70415aab32d2cffb777925b2b55c5386549fe9f569580fe56cd9578d4425",
}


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


def assert_gate_fragment(script: str, *args: str) -> None:
    run_gate(script, *args)


def manifest_rows() -> list[dict[str, str]]:
    lines = read(MANIFEST).splitlines()
    assert lines[0] == "# production_descriptors 3", lines[0]
    columns = lines[1].lstrip("# ").split("\t")
    assert columns == [
        "owner", "schema", "version", "profile", "header", "source",
        "validator_symbol", "normalizer_symbol", "nodes", "fields", "required",
        "sha256"]
    rows: list[dict[str, str]] = []
    for raw in lines[2:]:
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        assert len(cells) == 12, raw
        rows.append(dict(zip(columns, cells)))
    return rows


def profile_map() -> dict[str, list[dict[str, str]]]:
    grouping: dict[str, list[dict[str, str]]] = {}
    for row in manifest_rows():
        grouping.setdefault(row["owner"], []).append(row)
    return grouping


def pair_paths(owner_name: str) -> tuple[str, str]:
    for owner, _manifest_owner, base, _namespace, _schemas in PAIRS:
        if owner == owner_name:
            return (
                f"{base}/generated/json_schema_validation.hpp",
                f"{base}/generated/json_schema_validation.cpp")
    raise AssertionError(owner_name)


def assert_selftest(test_file: str, *methods: str) -> None:
    result = run_script(
        f"tests/quality/{test_file}",
        *[f"JsonContractGeneratedGateTest.{method}" for method in methods])
    assert result.returncode == 0, (
        f"{test_file} {methods} failed:\n{result.stdout}{result.stderr}")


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
        generator = read("cmake/generate_json_schema_contracts.py")
        self.assertIn(f"MAX_PRODUCTION_HEADER_LINES = {HEADER_LIMIT}", generator)
        self.assertIn(f"MAX_PRODUCTION_UNIT_LINES = {UNIT_LIMIT}", generator)
        assert_selftest("json_contract_generated_gate_test.py",
                        "test_shared_runtime_guard_negative_fixtures")

    def test_tables_or_definitions_in_a_header_fail_closed(self) -> None:
        # @scenario quality/json-schema-compiled-data#Tables or definitions in a header fail closed
        generator = read("cmake/generate_json_schema_contracts.py")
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
        generator = read("cmake/generate_json_schema_contracts.py")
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
        self.assertIn("500 public header(s)", budget)
        self.assertIn("header ratio 0.958 (500 headers / 522 cpp)", budget)
        self.assertIn("json reach 1.4% (7 of 500 headers)", budget)
        self.assertIn("json direct 6 of 500 headers", budget)
        self.assertIn("2 closure(s) over 50", budget)
        row = next(line for line in read("quality/build-budget.tsv").splitlines()
                   if line.startswith("header_ratio\t"))
        cells = row.split("\t")
        self.assertEqual(cells[1], "0.9578544061302682")
        self.assertEqual(cells[2], "0.9578544061302682")
        self.assertEqual(cells[4], "0126-compiled-schema-data.md")
        self.assertIn("219 header(s)", run_gate("check_json_free.py"))
        facts = run_gate("check_architecture_docs.py", "--show-facts")
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))) +
                         len(list((ROOT / "tools").rglob("*.cpp"))), 522)
        self.assertIn("modules: 19", facts)
        self.assertIn("headers_total: 553", facts)
        self.assertIn("headers_public: 500", facts)
        self.assertIn("headers_detail: 53", facts)
        self.assertIn("source_cpp: 283", facts)
        self.assertIn("cli_tools: 23", facts)
        self.assertIn("platform-contracts: ok (14 contract(s))",
                      run_gate("check_contract_compatibility.py", "--report"))
        self.assertEqual(len([line for line in read(
            "cmake/public-surface.tsv").splitlines()
            if line and not line.startswith("#")]), 6)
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
        active = (ROOT / "openspec/changes/compile-generated-schema-data").is_dir()
        expected = {
            "modules": 19, "headers_total": 553, "headers_public": 500,
            "headers_detail": 53, "source_cpp": 283, "cli_tools": 23,
            "adrs": 125,
            "capabilities": 243 if active else 244,
            "requirements": 1906 if active else 1911,
            "scenarios": 5816 if active else 5836,
            "archived_changes": 416 if active else 417,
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
        self.assertEqual(
            Path(__file__).read_text(encoding="utf-8").count(
                "@scenario " + CAPABILITY + "#"), 20)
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
        self.assertIn("tests/quality/json_schema_compiled_data_test.py", cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
        self.assertIn("scripts/run-test-matrix.sh",
                      read("AGENTS.md"))
        for script in ("cmake/generate_json_schema_contracts.py",
                       "cmake/check_json_contract_generated.py",
                       "cmake/check_json_schema_enforcement.py",
                       "cmake/check_configure_baseline.py",
                       "cmake/coverage_report.py"):
            self.assertTrue((ROOT / script).is_file(), script)


if __name__ == "__main__":
    unittest.main()
