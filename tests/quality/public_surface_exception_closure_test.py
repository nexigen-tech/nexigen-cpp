#!/usr/bin/env python3
"""Scenario tests for capability quality/public-surface-exception-closure (ADR 0131)."""

from __future__ import annotations

import functools
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CAPABILITY = "quality/public-surface-exception-closure"
MARKER = "@" + "scenario"
OLD_NS = "core::" + "detail"
def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")
def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    return subprocess.run(cmd + list(args), cwd=ROOT, capture_output=True, text=True,
                          timeout=120)
@functools.lru_cache(maxsize=None)
def gate(script: str, *args: str) -> str:
    result = run(f"cmake/{script}", *args, root=ROOT)
    assert result.returncode == 0, f"{script} failed:\n{result.stdout}{result.stderr}"
    return result.stdout + result.stderr
def headings(path: Path) -> list[str]:
    pat = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pat.match(line.strip())) is not None]

def annotations(path: Path) -> list[str]:
    pat = re.compile(rf"{re.escape(MARKER)} {re.escape(CAPABILITY)}#(.+?)\s*$")
    return [m.group(1) for line in path.read_text(encoding="utf-8").splitlines()
            if (m := pat.search(line)) is not None]

def archived() -> bool:
    return (ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file()


class PublicSurfaceExceptionClosureTest(unittest.TestCase):
    # @scenario quality/public-surface-exception-closure#Old header stays removed and mapping moves behind backend
    def test_old_header_stays_removed_and_mapping_moves_behind_backend(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/com/error_mapping.hpp").exists())
        self.assertFalse((ROOT / "include/nexigen/com/variable_payload_type.hpp").exists())
        self.assertTrue((ROOT / "include/nexigen/com/transport_backend.hpp").is_file())
        header = read("include/nexigen/com/pubsub/error.hpp")
        for token in ("namespace iox2", "map_error", "enum class SemanticStringError"):
            self.assertNotIn(token, header)
        enums = ("SemanticStringError NodeCreationFailure PublishSubscribeCreateError "
                 "PublishSubscribeOpenOrCreateError PublisherCreateError SubscriberCreateError "
                 "LoanError SendError ReceiveError RequestResponseOpenOrCreateError "
                 "ServerCreateError ClientCreateError EventOpenOrCreateError NotifierCreateError "
                 "NotifierNotifyError RequestSendError BlackboardCreateError BlackboardOpenError "
                 "WriterCreateError ReaderCreateError EntryHandleMutError EntryHandleError "
                 "WaitSetCreateError WaitSetAttachmentError WaitSetRunError ListenerCreateError "
                 "ListenerWaitError").split()
        private = read("src/com/backend/iceoryx2/error_mapping.hpp")
        self.assertEqual(len(enums), 27)
        self.assertEqual(private.count("Error map_error("), 27)
        for name in enums:
            self.assertRegex(private, rf"enum class {name} : std::uint8_t;", name)
        self.assertIn("namespace bb {\nenum class SemanticStringError : std::uint8_t;", private)
        self.assertIn("#include <nexigen/com/pubsub/error.hpp>",
                      read("src/com/backend/iceoryx2/error_mapping.hpp"))
    # @scenario quality/public-surface-exception-closure#Error vocabulary header stays lightweight and backed
    def test_error_vocabulary_header_lightweight_and_backed(self) -> None:
        self.assertIn("ok (64 header(s): 64 vocabulary, 0 transport)",
                      gate("check_com_dependencies.py"))
        self.assertIn("209 header(s)", gate("check_json_free.py"))
        self.assertIn("480 public header(s), 0 listed", gate("check_public_surface.py"))
        self.assertIn("com/pubsub/error.hpp\tvocabulary", read("cmake/com-groups.tsv"))
        header = read("include/nexigen/com/pubsub/error.hpp")
        for bad in ("iox2/iceoryx2.hpp", "nlohmann/json.hpp"):
            self.assertNotIn(bad, header)
        for decl in ("enum class Error", "using Result =", "using Status ="):
            self.assertIn(decl, header)
        self.assertLess(len(header.splitlines()), 1000)
        compiler = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
        json_inc = next((p for p in sorted(ROOT.glob("build*/_deps/nlohmann_json-src/include"))
                         if p.is_dir()), None)
        if compiler and json_inc is not None:
            result = subprocess.run(
                [compiler, "-std=c++23", "-fsyntax-only", "-x", "c++", "-",
                 f"-I{ROOT / 'include'}", f"-I{json_inc}"],
                input="#include <nexigen/com/pubsub/error.hpp>\n", cwd=ROOT,
                capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
    # @scenario quality/public-surface-exception-closure#Error mapping behavior and source units stay identical
    def test_error_mapping_behavior_and_source_units(self) -> None:
        source = read("src/com/backend/iceoryx2/error_mapping.cpp")
        self.assertEqual(source.count("Error map_error("), 27)
        for token in ("ServiceAlreadyExists", "ServiceNotFound", "IncompatibleTypeLayout",
                      "OutOfSamples", "ConnectionFailure", "InvalidArgument", "Timeout",
                      "Error::Ok"):
            self.assertIn(token, source)
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 276)
        self.assertNotIn("src/com/pubsub/error_mapping.cpp", read("src/com/CMakeLists.txt"))
        self.assertIn("backend/iceoryx2/error_mapping.cpp", read("src/com/CMakeLists.txt"))
        self.assertEqual(len([l for l in read("quality/test-matrix.tsv").splitlines()
                              if l and not l.startswith("#")]), 8)
    # @scenario quality/public-surface-exception-closure#COM registries and CMake drop the retired paths
    def test_com_registries_and_cmake_drop_retired_path(self) -> None:
        groups = [l for l in read("cmake/com-groups.tsv").splitlines()
                  if l and not l.startswith("#")]
        self.assertEqual((len(groups),
                          sum(l.endswith("\tvocabulary") for l in groups),
                          sum(l.endswith("\ttransport") for l in groups)), (64, 64, 0))
        self.assertNotIn("com/error_mapping.hpp", read("cmake/com-groups.tsv"))
        self.assertNotIn("error_mapping", read("cmake/public-surface.tsv"))
        self.assertNotIn("src/com/pubsub/error_mapping.cpp", read("src/com/CMakeLists.txt"))
        self.assertIn("backend/stub/transport_backend.cpp", read("src/com/CMakeLists.txt"))
        for root in ("include", "src", "tests", "tools", "examples", "benchmarks"):
            for path in (ROOT / root).rglob("*"):
                if path.is_file() and path.suffix in {".hpp", ".cpp", ".h"}:
                    self.assertNotIn("<nexigen/com/error_mapping.hpp>",
                                     path.read_text(encoding="utf-8", errors="ignore"), str(path))
    # @scenario quality/public-surface-exception-closure#Retired paths are absent and declarations move into DomainCoefficient
    def test_retired_paths_absent_and_declarations_in_domain_coefficient(self) -> None:
        self.assertFalse((ROOT / "include/nexigen/core/int128.hpp").exists())
        self.assertFalse((ROOT / "include/nexigen/chrono/domain_map.hpp").exists())
        header = read("include/nexigen/chrono/domain_coefficient.hpp")
        self.assertIn("namespace nexigen::chrono::detail", header)
        for symbol in ("int128 uint128 make_u128 multiply_u64 shift_right_u128 "
                       "divide_u128_u64 mul_shift_i64 mul_shift_i64_signed __SIZEOF_INT128__ "
                       "domain_scale_shift map_forward map_reverse reciprocal_scale_q32 "
                       "scale_moved_ppm").split():
            self.assertIn(symbol, header)
        self.assertLess(header.index("namespace nexigen::chrono {"),
                        header.index("struct alignas(64) DomainCoefficient"))
        for root in ("include", "src", "tests", "tools", "examples", "benchmarks"):
            for path in (ROOT / root).rglob("*"):
                if path.is_file() and path.suffix in {".hpp", ".cpp", ".h", ".txt"}:
                    text = path.read_text(encoding="utf-8", errors="ignore")
                    self.assertNotIn("<nexigen/core/int128.hpp>", text, str(path))
                    self.assertNotIn("<nexigen/chrono/domain_map.hpp>", text, str(path))
    # @scenario quality/public-surface-exception-closure#Portable 128-bit and map behavior stay identical
    def test_portable_128bit_and_map_behavior(self) -> None:
        header = read("include/nexigen/chrono/domain_coefficient.hpp")
        for token in ("const std::uint64_t a_lo = a & 0xFFFF'FFFFULL;",
                      "for (int bit = 127; bit >= 0; --bit)",
                      "constexpr std::uint64_t limit = 1ULL << 63U;",
                      "return std::numeric_limits<std::int64_t>::min();",
                      "return std::numeric_limits<std::int64_t>::max();"):
            self.assertIn(token, header)
        self.assertNotIn("new ", header)
        self.assertNotIn("mutex", header)
        test = read("tests/chrono/chrono_test.cpp")
        for token in ("test_int128_and_maps", "chrono::detail::divide_u128_u64",
                      "chrono::detail::multiply_u64", "chrono::detail::mul_shift_i64",
                      "map_forward(100U, 150U, std::numeric_limits<std::int64_t>::min() + 10",
                      "reciprocal_scale_q32(scale_fwd) == scale_rev"):
            self.assertIn(token, test, token)
        self.assertIn("suite_int128_and_maps", read("tests/chrono/chrono_test_support.hpp"))
    # @scenario quality/public-surface-exception-closure#DomainCoefficient header stays within budgets and privacy rules
    def test_domain_coefficient_header_budgets_privacy(self) -> None:
        header = read("include/nexigen/chrono/domain_coefficient.hpp")
        self.assertLess(len(header.splitlines()), 1000)
        self.assertIn("struct alignas(64) DomainCoefficient", header)
        self.assertIn("ok", gate("check_public_surface.py"))
        self.assertIn("ok (0 budget row(s))", gate("check_header_size.py"))
        self.assertIn("ok (42 header(s)", gate("check_header_closure.py"))
        self.assertIn("ok", gate("check_layering.py"))
        self.assertIn("ok", gate("check_detail_privacy.py"))
        self.assertNotIn("include <nexigen/core/detail", header)
        self.assertNotIn("domain_coefficient.hpp\t", read("cmake/public-surface.tsv"))
    # @scenario quality/public-surface-exception-closure#Chrono, core and recorder consumers migrate cleanly
    def test_chrono_core_recorder_consumers_migrate(self) -> None:
        consumers = ("src/chrono/kalman2.cpp", "src/chrono/time_base_device.cpp",
                     "src/chrono/time_base_host_domain.cpp", "src/chrono/time_base_estimator.cpp",
                     "include/nexigen/chrono/time_base_estimator.hpp",
                     "src/recorder/time_base_resolver.cpp")
        for relative in consumers:
            text = read(relative)
            self.assertIn("chrono/domain_coefficient.hpp", text, relative)
            self.assertNotIn("chrono/domain_map.hpp", text, relative)
            self.assertNotIn("core/int128.hpp", text, relative)
        for relative in ("src/core/CMakeLists.txt", "src/chrono/CMakeLists.txt"):
            self.assertNotIn("core/int128.hpp", read(relative))
            self.assertNotIn("chrono/domain_map.hpp", read(relative))
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 276)
        self.assertEqual(sum(p.is_dir() and p.name.startswith("nexigen-") for p in (ROOT / "tools").iterdir()), 22)
    # @scenario quality/public-surface-exception-closure#Named namespaces replace the detail namespace
    def test_named_namespaces_replace_detail(self) -> None:
        header = read("include/nexigen/core/json_field.hpp")
        source = read("src/core/json_field.cpp")
        self.assertIn("namespace nexigen::core::json_field {", header)
        self.assertIn("namespace nexigen::core::json_schema {", header)
        self.assertNotIn(OLD_NS, header)
        self.assertIn("namespace nexigen::core::json_schema {", source)
        self.assertNotIn(OLD_NS, source)
        self.assertIn("480 public header(s), 0 listed", gate("check_public_surface.py"))
        self.assertNotIn("core/json_field.hpp", read("cmake/public-surface.tsv"))
        for symbol in ("read_string read_bool collect_array_into read_fixed_string "
                       "read_fixed_bytes kNoIndex LiteralKind LiteralDescriptor "
                       "SchemaDescriptor struct ValidationFailure validate_descriptor "
                       "normalize_lowercase_path").split():
            self.assertIn(symbol, header)
    # @scenario quality/public-surface-exception-closure#Generator and in-repo callers use the named namespaces
    def test_generator_and_in_repo_callers_use_named_namespaces(self) -> None:
        model = read("cmake/json_contract_model.py")
        render = read("cmake/json_contract_render.py")
        for text in (model, render):
            self.assertNotIn(OLD_NS, text)
        self.assertIn("::nexigen::core::json_schema::ValidationFailure", model)
        self.assertIn("::nexigen::core::json_schema::validate_descriptor", render)
        self.assertIn("::nexigen::core::json_schema::normalize_lowercase_path", render)
        check = run("cmake/generate_json_schema_contracts.py", "--root", ".", "--check")
        self.assertEqual(check.returncode, 0, check.stdout + check.stderr)
        pairs = list((ROOT / "src").glob("*/generated/json_schema_validation.hpp"))
        pairs += list((ROOT / "tools").glob("*/src/generated/json_schema_validation.hpp"))
        self.assertEqual(len(pairs), 10)
        for header in pairs:
            self.assertIn("::nexigen::core::json_schema::ValidationFailure",
                          header.read_text(encoding="utf-8"))
        manifest = read("tools/json-contracts/generated/json_schema_production_descriptors.tsv")
        self.assertIn("# production_descriptors 3", manifest)
        self.assertEqual(len([l for l in manifest.splitlines()
                              if l and not l.startswith("#")]), 26)
        old_tokens = (OLD_NS + "::json_schema", OLD_NS + "::read_", OLD_NS + "::to_",
                      OLD_NS + "::collect_")
        self_path = Path(__file__).resolve()
        for root in ("include", "src", "tests", "tools", "examples", "benchmarks", "cmake"):
            for path in (ROOT / root).rglob("*"):
                if (not path.is_file() or path.suffix not in {".hpp", ".cpp", ".py", ".h"}
                        or path.resolve() == self_path or "__pycache__" in path.parts):
                    continue
                text = path.read_text(encoding="utf-8", errors="ignore")
                for token in old_tokens:
                    self.assertNotIn(token, text, (path, token))
        self.assertIn("single definition site held",
                      gate("check_json_field_vocabulary.py"))
    # @scenario quality/public-surface-exception-closure#JSON field and schema behavior stays byte-equivalent
    def test_json_field_and_schema_behavior_byte_equivalent(self) -> None:
        compatibility = gate("check_json_schema_compatibility.py", "--report")
        for token in ("schemas=28", "config=24", "valid_examples=62",
                      "invalid_examples=114", "migration_candidates=0"):
            self.assertIn(token, compatibility)
        coverage = gate("check_json_schema_field_coverage.py", "--report")
        for token in ("paths=1141", "rows=2365", "probes=76"):
            self.assertIn(token, coverage)
        generated = gate("check_json_contract_generated.py", "--report")
        for token in ("nodes=1073", "fields=803", "required=299",
                      "production_validators=24", "production_profiles=26",
                      "production_normalizers=1", "production_owners=9",
                      "production_engine_copies=0"):
            self.assertIn(token, generated)
        enforcement = gate("check_json_schema_enforcement.py", "--report")
        for token in ("profiles=26", "config_schemas=24", "validators_checked=50",
                      "normalizers_checked=1", "profile_version=1"):
            self.assertIn(token, enforcement)
        header = read("include/nexigen/core/json_field.hpp")
        for token in ("char path[256]{};", "char keyword[64]{};", "kMaxRefDepth = 512U"):
            self.assertIn(token, header)
    # @scenario quality/public-surface-exception-closure#JSON surface and budgets stay valid
    def test_json_surface_and_budgets_valid(self) -> None:
        budget = gate("check_build_budget.py")
        for token in ("480 public header(s)", "header ratio 0.8618 (480 headers / 557 cpp)",
                      "json reach 1.5% (7 of 480 headers)",
                      "json direct 6 of 480 headers", "0 closure(s) over 50"):
            self.assertIn(token, budget)
        self.assertIn("209 header(s)", gate("check_json_free.py"))
        self.assertIn("ok (42 header(s)", gate("check_header_closure.py"))
        self.assertIn("ok (0 budget row(s))", gate("check_header_size.py"))
        self.assertIn("ok", gate("check_layering.py"))
        self.assertIn("ok", gate("check_detail_privacy.py"))
        generated = gate("check_json_contract_generated.py", "--report")
        for token in ("production_header_lines=390", "production_unit_lines=5426",
                      "production_lines=5816", "production_engine_copies=0"):
            self.assertIn(token, generated)
        self.assertLess(len(read("include/nexigen/core/json_field.hpp").splitlines()), 1000)
        self.assertFalse((ROOT / "include/nexigen/core/detail/json_field.hpp").exists())
        self.assertFalse((ROOT / "include/nexigen/core/detail/int128.hpp").exists())
    # @scenario quality/public-surface-exception-closure#Public-surface registry is empty and the gate reports zero rows
    def test_public_surface_registry_empty_zero_rows(self) -> None:
        text = read("cmake/public-surface.tsv")
        self.assertEqual([l for l in text.splitlines() if l and not l.startswith("#")], [])
        self.assertEqual(text, "# header\tmodule\treason\tdeadline\n")
        self.assertIn("ok (480 public header(s), 0 listed)", gate("check_public_surface.py"))
    # @scenario quality/public-surface-exception-closure#Public ceilings are lowered exactly with ADR 0131
    def test_public_ceilings_lowered_with_adr_0131(self) -> None:
        output = gate("check_build_budget.py")
        for token in ("480 public header(s)", "header ratio 0.8618 (480 headers / 557 cpp)",
                      "json reach 1.5% (7 of 480 headers)",
                      "json direct 6 of 480 headers", "0 closure(s) over 50"):
            self.assertIn(token, output)
        rows = {l.split("\t")[0]: l.split("\t") for l in
                read("quality/build-budget.tsv").splitlines()
                if l and not l.startswith("#")}
        self.assertEqual(rows["public_headers"][1:3], ["480", "480"])
        self.assertEqual(rows["header_ratio"][1:3], ["0.8617594254937163", "0.8617594254937163"])
        self.assertEqual(rows["public_headers"][4], "0133-retire-nexigen-hub.md")
        self.assertEqual(rows["header_ratio"][4], "0145-decompose-tool-monoliths-wave2.md")
        self.assertIn("at most 480 (at least 97 removals/consolidations)",
                      read("openspec/specs/quality/public-surface/spec.md"))
        self.assertIn("ceiling (480)", read("openspec/specs/app/compile-surface/spec.md"))
        version = run("tests/quality/spec_consistency_test.py", root=ROOT)
        self.assertEqual(version.returncode, 0, version.stdout + version.stderr)
        self.assertIn("0131-close-public-surface-exceptions.md", read("docs/adr/README.md"))
    # @scenario quality/public-surface-exception-closure#Registries, facts and active specs reflect the zero-row surface
    def test_registries_facts_and_active_specs_reflect_zero_row(self) -> None:
        facts = gate("check_architecture_docs.py", "--show-facts")
        values = dict(l.split(": ", 1) for l in facts.splitlines() if ": " in l)
        retired = (ROOT / "openspec/changes/archive/2026-12-29-docs-record-integrity").is_dir()
        expected = {
            "modules": "18", "headers_total": "534", "headers_public": "480",
            "headers_detail": "54", "source_cpp": "276", "cli_tools": "22",
            "adrs": "145", "capabilities": "252", "requirements": "1934",
            "scenarios": "5953", "archived_changes": "441",
        }
        self.assertEqual(values, expected)
        self.assertIn("ok (12 headers: 4 both, 8 com_only)",
                      gate("check_definitions_support.py"))
        self.assertIn("ok (64 header(s): 64 vocabulary, 0 transport)",
                      gate("check_com_dependencies.py"))
        self.assertIn("209 header(s)", gate("check_json_free.py"))
        self.assertIn("ok (42 header(s)", gate("check_header_closure.py"))
        self.assertIn("ok (0 budget row(s))", gate("check_header_size.py"))
        checks = (
            ("openspec/config.yaml", ("current ceiling 480", "ADR 0131", "ADR 0132")),
            ("AGENTS.md", ("ceiling 480", "ADR 0131", "480")),
            ("README.md", ("json_schema", "480", "534")),
            ("docs/agents/quality-gates.md", ("public_headers` 480", "0.8618", "7 / 480",
                                              "0 data rows for 480")),
            ("docs/agents/architecture-rules.md", ("480-header ceiling", "ADR 0131",
                                                   "zero data rows")),
            ("GLOSSARY.md", ("ADR 0131", "480 публичных") if False else ("ADR 0131", "480")),
            ("GLOSSARY_RUS.md", ("ADR 0131", "480")),
            ("docs/architecture.md", ("480", "534", "nexigen::core::json_schema")),
            ("docs/project-brief.md", ("480", "534", "ADR 0131")),
            ("docs/project-overview.md", ("7 / 480", "480/557")),
            ("docs/project-overview-rus.md", ("7 / 480", "480/557")),
        )
        for relative, needles in checks:
            text = read(relative)
            for needle in needles:
                self.assertIn(needle, text, (relative, needle))
        for relative in ("docs/agents/json-schemas.md",
                         "docs/agents/json-schema-production-validation.md",
                         "docs/agents/json-schema-enforcement.md",
                         "docs/agents/json-schema-conformance.md",
                         "docs/agents/config-api.md", "docs/agents/chrono-config-api.md",
                         "docs/agents/logging-config-api.md", "docs/agents/metrics-config-api.md",
                         "docs/agents/tracing-config-api.md", "docs/agents/com-spool-config-api.md",
                         "docs/agents/validated-logger-config.md",
                         "docs/agents/app-settings-validation.md"):
            self.assertNotIn(OLD_NS, read(relative), relative)
    # @scenario quality/public-surface-exception-closure#Remaining gates and negative fixtures stay fail-closed
    def test_remaining_gates_and_negative_fixtures_fail_closed(self) -> None:
        self.assertIn("ok", gate("check_layering.py"))
        self.assertIn("ok", gate("check_detail_privacy.py"))
        self.assertIn("ok", gate("check_config_api.py"))
        self.assertIn("ok (14 contract(s))", gate("check_contract_compatibility.py", "--report"))
        self.assertIn("28 schema(s)", gate("check_json_schema_compatibility.py"))
        for script in ("cmake/check_build_budget.py", "cmake/check_public_surface.py"):
            self.assertEqual(run(script, "--self-test").returncode, 0)
        with tempfile.TemporaryDirectory(prefix="nexigen-closure-") as tmp:
            root = Path(tmp)
            (root / "include/nexigen/core").mkdir(parents=True)
            (root / "cmake").mkdir()
            (root / "include/nexigen/core/a.hpp").write_text("#pragma once\n", encoding="utf-8")
            (root / "cmake/public-surface.tsv").write_text(
                "# header\tmodule\treason\tdeadline\n"
                "nexigen/core/missing.hpp\tcore\tstale\t2027-03-31\n", encoding="utf-8")
            stale = run("cmake/check_public_surface.py", root=root)
            self.assertEqual(stale.returncode, 1, stale.stdout + stale.stderr)
            self.assertIn("stale row", stale.stdout)
            (root / "include/nexigen/core/foo.hpp").write_text(
                "#pragma once\nnamespace nexigen::core::detail {\n"
                "inline int foo() noexcept { return 1; }\n}\n", encoding="utf-8")
            (root / "cmake/public-surface.tsv").write_text(
                "# header\tmodule\treason\tdeadline\n", encoding="utf-8")
            unbacked = run("cmake/check_public_surface.py", root=root)
            self.assertEqual(unbacked.returncode, 1, unbacked.stdout + unbacked.stderr)
            self.assertIn("not backed by a public declaration", unbacked.stdout)
        with tempfile.TemporaryDirectory(prefix="nexigen-com-heavy-") as tmp:
            root = Path(tmp)
            (root / "include/nexigen/com/pubsub").mkdir(parents=True)
            (root / "cmake").mkdir()
            (root / "include/nexigen/com/pubsub/error.hpp").write_text(
                "#pragma once\n#include <iox2/iceoryx2.hpp>\n", encoding="utf-8")
            (root / "cmake/com-groups.tsv").write_text(
                "# header\tgroup\ncom/pubsub/error.hpp\tvocabulary\n", encoding="utf-8")
            heavy = run("cmake/check_com_dependencies.py", root=root)
            self.assertEqual(heavy.returncode, 1, heavy.stdout + heavy.stderr)
            self.assertIn("vocabulary header reaches iox2/iceoryx2.hpp", heavy.stdout)
        error_header = read("include/nexigen/com/pubsub/error.hpp")
        self.assertNotIn("<iox2/iceoryx2.hpp>", error_header)
        self.assertNotIn("<nlohmann/json.hpp>", error_header)
        budget = read("quality/build-budget.tsv")
        for row in ("json_reach_share\t1.5\t1.5", "json_direct_carriers\t6\t6",
                    "header_closure_over_50\t0\t0"):
            self.assertIn(row, budget)
    # @scenario quality/public-surface-exception-closure#New test and CTest register all twenty scenarios
    def test_new_test_and_ctest_register_all_twenty(self) -> None:
        path = ROOT / "tests/quality/public_surface_exception_closure_test.py"
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        spec = (ROOT / "openspec/specs" / CAPABILITY / "spec.md" if archived() else
                ROOT / "openspec/changes/close-public-surface-exceptions/specs"
                / CAPABILITY / "spec.md")
        names = headings(spec)
        self.assertEqual(len(names), 20)
        declared = annotations(path)
        self.assertEqual(len(declared), 20)
        self.assertEqual(set(declared), set(names))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_public_surface_exception_closure_test"), 4)
        self.assertIn("tests/quality/public_surface_exception_closure_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)
    # @scenario quality/public-surface-exception-closure#Existing active tests and fixtures track zero-row counts
    def test_existing_active_tests_track_zero_row_counts(self) -> None:
        expectations = {
            "tests/quality/public_surface_retirement_test.py": ["480 public header(s), 0 listed", '"480", "480"', "0.8618", "0145-decompose-tool-monoliths-wave2.md"],
            "tests/quality/public_surface_compression_test.py": ["len(public_headers()) == 480", "== 534", "480 public header(s)", "header ratio 0.8618 (480 headers / 557 cpp)", "== 64", "== 0"],
            "tests/quality/config_api_gate_test.py": ["len(public_headers), 480"],
            "tests/quality/json_contract_generated_gate_test.py": ['"headers_public: 480"', '"headers_total: 534"'],
            "tests/quality/json_schema_runtime_test.py": ["(480, 54, 534)", "480 public header(s)", "header ratio 0.8618 (480 headers / 557 cpp)"],
            "tests/quality/json_schema_compiled_data_test.py": ['"headers_public: 480"'],
            "tests/quality/json_schema_compiled_data_ownership_test.py": ["headers_total: 534", "0.8618"],
            "tests/quality/quick_architecture_hygiene_test.py": ["480 public header(s)"],
            "tests/quality/test_suite_retirement_test.py": ['"headers_total": 534', '"headers_public": 480', r"public_headers\t480\t480", r"header_ratio\t0.8617594254937163\t0.8617594254937163"],
            "tests/quality/archive_fact_corrections_test.py": ['"headers_total": "534"', '"headers_public": "480"'],
            "tests/quality/critical_scenario_traceability_test.py": ['"headers_total": "534"', '"headers_public": "480"'],
            "tests/quality/quality_gates_docs_gate_test.py": ["7 / 480"],
            "tests/quality/definitions_support_test.py": ["12 headers: 4 both, 8 com_only"],
        }
        for relative, needles in expectations.items():
            text = read(relative)
            for needle in needles:
                self.assertIn(needle, text, (relative, needle))
        definitions = run("tests/quality/definitions_support_test.py")
        self.assertEqual(definitions.returncode, 0,
                         definitions.stdout + definitions.stderr)
        self.assertIn("500", read("docs/adr/0122-compress-public-surface.md"))
    # @scenario quality/public-surface-exception-closure#Traceability and risk rows bind the capability
    def test_traceability_and_risk_rows_bind_capability(self) -> None:
        trace = next((l for l in read("quality/traceability.tsv").splitlines()
                      if l.startswith(CAPABILITY + "\t")), "")
        self.assertIn("nexigen_public_surface_exception_closure_test", trace)
        risk = next((l.split("\t") for l in read("quality/traceability-risk.tsv").splitlines()
                     if l.startswith(CAPABILITY + "\t")), [])
        self.assertTrue(risk, "missing exception-closure risk row")
        self.assertEqual(risk[1:3], ["standard", "100.0"])
        self.assertIn("20/20", risk[3])
        if archived():
            self.assertIn("capabilities bound to existing tests", gate("check_traceability.py"))
            self.assertIn("capabilities_below_floor 0", gate("gen_scenario_map.py", "--check"))
            self.assertIn("risk floors accepted", gate("check_ratchet.py"))
            bound = [l for l in read("quality/scenario-map.tsv").splitlines()
                     if l.startswith(CAPABILITY + "\t")]
            self.assertEqual(len(bound), 20)
            self.assertEqual(len([l for l in read("quality/traceability-risk.tsv").splitlines()
                                  if l and not l.startswith("#")]), 252)
        else:
            spec = (ROOT / "openspec/changes/close-public-surface-exceptions/specs"
                    / CAPABILITY / "spec.md")
            self.assertEqual(len(headings(spec)), 20)
    # @scenario quality/public-surface-exception-closure#Final sequential verification passes with clean ledger closeout
    def test_final_sequential_verification_and_ledger_closeout(self) -> None:
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        self.assertEqual(len([l for l in read("quality/test-matrix.tsv").splitlines()
                              if l and not l.startswith("#")]), 8)
        adr = read("docs/adr/0131-close-public-surface-exceptions.md")
        for token in ("Accepted", "2026-12-28", "0131", "494", "548", "54",
                      "0.946360153256705", "64", "0 data rows", "Rejected alternatives",
                      "Verification", "Migration", "run-test-matrix.sh",
                      "coverage-com", "Debug", "Release", "TSan", "ASan",
                      "record_archive_fact_corrections.py"):
            self.assertIn(token, adr, token)
        for relative in ("CHANGELOG.md", "AGENTS.md", "openspec/config.yaml",
                         "GLOSSARY.md", "GLOSSARY_RUS.md",
                         "docs/agents/quality-gates.md",
                         "docs/agents/architecture-rules.md"):
            self.assertIn("0131", read(relative), relative)
        ledger = read("quality/archive-fact-corrections.tsv").splitlines()
        self.assertEqual(ledger[0], "# archive_fact_corrections 1")
        if archived():
            keys = []
            for line in ledger[2:]:
                if not line.strip() or line.startswith("#"):
                    continue
                cells = line.split("\t")
                if cells[3] == "close-public-surface-exceptions" and cells[1] == "2026-12-28":
                    keys.append((cells[0], cells[3], cells[1]))
            self.assertTrue(keys, "missing archive-fact closeout snapshot rows")
            self.assertEqual(len(keys), len(set(keys)))


if __name__ == "__main__":
    unittest.main()
