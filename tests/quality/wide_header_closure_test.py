#!/usr/bin/env python3
"""Scenario tests for capability quality/wide-header-closure (ADR 0132)."""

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
CAPABILITY = "quality/wide-header-closure"
MARKER = "@" + "scenario"
sys.path.insert(0, str(ROOT / "cmake"))
import header_graph  # noqa: E402


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def run(relative: str, *args: str, root: Path | None = None) -> subprocess.CompletedProcess[str]:
    cmd = [sys.executable, str(ROOT / relative)]
    if root is not None:
        cmd += ["--root", str(root)]
    cmd += list(args)
    return subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=180)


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


def closures() -> dict[str, int]:
    graph = header_graph.load_graph(ROOT / "include")
    return {
        header: len(header_graph.closure(graph, f"nexigen/{header}"))
        for header in ("app/application.hpp", "app/application_events.hpp",
                       "logging/iceoryx2_logger.hpp")
    }


class WideHeaderClosureTest(unittest.TestCase):
    # @scenario quality/wide-header-closure#Include graph measures event and facade closures within budget
    def test_include_graph_closures_within_budget(self) -> None:
        measured = closures()
        self.assertEqual(measured, {"app/application.hpp": 24,
                                    "app/application_events.hpp": 49,
                                    "logging/iceoryx2_logger.hpp": 49})
        base = ROOT / "include" / "nexigen"
        public = [p for p in base.rglob("*.hpp")
                  if "detail" not in p.relative_to(base).parts]
        detail = [p for p in base.rglob("*.hpp")
                  if "detail" in p.relative_to(base).parts]
        self.assertEqual((len(public), len(detail), len(public) + len(detail)),
                         (494, 54, 548))
        graph = header_graph.load_graph(ROOT / "include")
        for path in public:
            rel = path.relative_to(base).as_posix()
            self.assertLessEqual(len(header_graph.closure(graph, f"nexigen/{rel}")),
                                 50, rel)

    # @scenario quality/wide-header-closure#Facade uses existing forward declarations and trims heavy includes
    def test_facade_forward_declarations_and_trimmed_includes(self) -> None:
        identity = read("include/nexigen/app/telemetry_identity.hpp")
        for token in ("template <std::size_t ShardCapacity, std::size_t MaxThreads> "
                      "class Tracer;",
                      "class Counter;", "class Gauge;",
                      "class ExplicitBucketHistogram;",
                      "enum class AccessPolicy : std::uint8_t;",
                      "enum class ResetPolicy : std::uint8_t;",
                      "using core::ConcurrencyPolicy;"):
            self.assertIn(token, identity, token)
        self.assertNotIn("metrics/access_policy.hpp", identity)
        self.assertNotIn("metrics/policy_enums.hpp", identity)
        application = read("include/nexigen/app/application.hpp")
        for include in ("<nexigen/app/telemetry_identity.hpp>",
                        "<nexigen/core/settings_source.hpp>"):
            self.assertIn(include, application)
        for bad in ("<nexigen/tracing/tracer.hpp>", "<nexigen/metrics/meter.hpp>",
                    "<nexigen/core/settings_diagnostic.hpp>"):
            self.assertNotIn(bad, application)
        self.assertIn("struct SettingsDiagnostic;",
                      read("include/nexigen/core/settings_source.hpp"))
        self.assertIn("enum class ConcurrencyPolicy : std::uint8_t;",
                      read("include/nexigen/core/enum_engine.hpp"))
        exceptions = [line for line in read("cmake/module-namespace-exceptions.tsv").splitlines()
                      if line and not line.startswith("#")]
        self.assertEqual(len(exceptions), 12)
        self.assertEqual(sum("app/telemetry_identity.hpp\t" in line for line in exceptions), 3)
        self.assertNotIn("app/telemetry_identity.hpp\tnexigen::core",
                         read("cmake/module-namespace-exceptions.tsv"))

    # @scenario quality/wide-header-closure#Consumers include owning definitions explicitly
    def test_consumers_include_owning_definitions_explicitly(self) -> None:
        events = read("include/nexigen/app/application_events.hpp")
        self.assertFalse(any("#include <nexigen/app/application_templates.hpp>" in line
                             for line in events.splitlines()))
        for relative in ("include/nexigen/app/detail/application_impl_state.hpp",
                         "include/nexigen/app/detail/application_impl_definitions.hpp",
                         "tools/nexigen-canrx/main.cpp",
                         "tools/can-support/include/nexigen/tools/can/can_client.hpp"):
            self.assertIn("#include <nexigen/core/settings_diagnostic.hpp>",
                          read(relative), relative)
        support = read("tests/app/app_runtime_test_support.hpp")
        self.assertIn("application_impl_definitions.hpp", support)
        self.assertIn("application_templates.hpp",
                      read("include/nexigen/app/detail/application_impl_definitions.hpp"))
        quick = read("examples/app/ex_app_quickstart.cpp")
        self.assertIn("application_impl_definitions.hpp", quick)
        for path in ("tests/app/compile_surface/custom_policy_with_events.cpp",
                     "tests/packaging/consumer/builtin_policy.cpp"):
            self.assertTrue((ROOT / path).is_file(), path)

    # @scenario quality/wide-header-closure#Event API and behavior stay identical
    def test_event_api_and_behavior_stay_identical(self) -> None:
        application = read("include/nexigen/app/application.hpp")
        events = read("include/nexigen/app/application_events.hpp")
        self.assertEqual(application.count("bool subscribe("), 2)
        self.assertEqual(application.count("bool subscribe_with_config("), 2)
        self.assertEqual(application.count("publish(std::string_view service"), 2)
        for symbol in ("InputSubscription", "OutputPort", "add_input",
                       "store_input", "store_output"):
            self.assertIn(symbol, events)
        self.assertNotIn("std::mutex", events)
        self.assertNotIn("#include <atomic>", events)
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        self.assertIn("nexigen_app_runtime", read("tests/CMakeLists.txt"))

    # @scenario quality/wide-header-closure#Logger closure drops to 49 and config stays COM-free
    def test_logger_closure_and_com_free_config(self) -> None:
        self.assertEqual(closures()["logging/iceoryx2_logger.hpp"], 49)
        header = read("include/nexigen/logging/iceoryx2_logger.hpp")
        includes = [line for line in header.splitlines() if line.strip().startswith("#include")]
        for bad in ("logging/settings.hpp", "logging/logger_options.hpp",
                    "logging/logger_cold_path.hpp", "concepts/logger_concept.hpp",
                    "com/pubsub/run_scope.hpp", "com/pubsub/service_naming.hpp"):
            self.assertFalse(any(bad in line for line in includes), bad)
        self.assertNotIn("class LoggerPolicyConfig {", header)
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        self.assertEqual(len(list((ROOT / "src" / "logging").glob("*.cpp"))), 14)
        compiler = shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
        json_inc = next((p for p in sorted(ROOT.glob("build*/_deps/nlohmann_json-src/include"))
                         if p.is_dir()), None)
        if compiler and json_inc is not None:
            probe = ("#include <string>\n"
                     "#include <type_traits>\n"
                     "#include <nexigen/logging/iceoryx2_logger.hpp>\n"
                     "void probe() {\n"
                     "  using C = nexigen::logging::ValidatedIceoryx2LoggerConfig;\n"
                     "  static_assert(!std::is_default_constructible_v<C>);\n"
                     "  static_assert(!std::is_aggregate_v<C>);\n"
                     "  static_assert(std::is_copy_constructible_v<C>);\n"
                     "  static_assert(std::is_move_constructible_v<C>);\n"
                     "  C::Builder b;\n"
                     "  b.set_service_name(std::string{\"Nexigen/Test/Probe\"});\n"
                     "  auto built = b.build();\n"
                     "  (void)built;\n"
                     "  (void)&C::from_json;\n"
                     "}\n")
            result = subprocess.run(
                [compiler, "-std=c++23", "-fsyntax-only", "-fno-exceptions", "-fno-rtti",
                 "-x", "c++", "-", f"-I{ROOT / 'include'}", f"-I{json_inc}"],
                input=probe, cwd=ROOT, capture_output=True, text=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    # @scenario quality/wide-header-closure#Validated config and Builder public contract is preserved
    def test_validated_config_and_builder_contract_preserved(self) -> None:
        report = gate("check_config_api.py", "--report")
        self.assertIn("types=72, members=258", report)
        self.assertIn("headers=23", report)
        header = read("include/nexigen/logging/iceoryx2_logger.hpp")
        for token in ("struct Impl;", "std::unique_ptr<Impl> impl_",
                      "struct State;", "std::unique_ptr<State> state_",
                      "set_service_name", "set_app_id", "set_max_subscribers",
                      "set_history_size", "set_policy", "set_throttle",
                      "set_worker_thread", "build(std::string_view* failure_field = nullptr)",
                      "from_json(const nlohmann::json& j",
                      "void to_json(nlohmann::json& j, const ValidatedIceoryx2LoggerConfig& cfg)"):
            self.assertIn(token, header, token)
        cpp = read("src/logging/iceoryx2_logger_config.cpp")
        for token in ("ValidatedIceoryx2LoggerConfig::Impl",
                      "ValidatedIceoryx2LoggerConfig::Builder::State",
                      "check_iceoryx2_capacity", "iceoryx2_initial_level"):
            self.assertIn(token, cpp, token)

    # @scenario quality/wide-header-closure#Cold-start defaults, capacity and diagnostics stay identical
    def test_cold_start_defaults_capacity_and_diagnostics(self) -> None:
        cpp = read("src/logging/iceoryx2_logger_config.cpp")
        self.assertIn('com::run_scoped_service("Log", "Nexigen/Log/nexigen")', cpp)
        self.assertIn('core::AppId::from_literal("NEXG")', cpp)
        self.assertIn("kLogServiceHistoryDepth", cpp)
        settings_cpp = read("src/logging/settings.cpp")
        for token in ("check_capacity_runtime", "spsc_ring_buffer_capacity",
                      "max_producer_threads", "message_capacity",
                      "exceeds logger shard capacity", "exceeds logger producer slots",
                      "exceeds logger message capacity"):
            self.assertIn(token, settings_cpp, token)
        self.assertEqual(settings_cpp.count("exceeds logger shard capacity"), 1)
        header = read("include/nexigen/logging/iceoryx2_logger.hpp")
        self.assertIn("detail::check_iceoryx2_capacity(", header)
        self.assertIn("ShardCapacity, MaxThreads, MessageCapacity", header)
        self.assertIn("make_validated_iceoryx2_logger_config(settings, &reason)", header)

    # @scenario quality/wide-header-closure#Logger hot path and concept guarantee remain intact
    def test_logger_hot_path_and_concept_guarantee(self) -> None:
        header = read("include/nexigen/logging/iceoryx2_logger.hpp")
        self.assertIn("class Iceoryx2Logger", header)
        self.assertIn("nexigen/logging/logger_core.hpp", header)
        self.assertIn("nexigen/logging/iceoryx2_sink.hpp", header)
        self.assertNotIn("static_assert(concepts::Logger", header)
        test = read("tests/logging/iceoryx2_logger_test.cpp")
        self.assertIn("static_assert(logging::concepts::Logger<logging::Iceoryx2Logger<>>",
                      test)
        self.assertIn("static_assert(logging::concepts::QuiescableLogger<"
                      "logging::Iceoryx2Logger<>>", test)
        for relative in ("include/nexigen/logging/logger_core.hpp",
                         "include/nexigen/logging/iceoryx2_sink.hpp",
                         "include/nexigen/logging/producer.hpp"):
            self.assertNotIn("std::mutex", read(relative))
        for relative in ("include/nexigen/logging/logger_core.hpp",
                         "include/nexigen/logging/producer.hpp"):
            self.assertIn("wait-free", read(relative).lower())

    # @scenario quality/wide-header-closure#Header closure ceiling reaches zero
    def test_header_closure_ceiling_reaches_zero(self) -> None:
        output = gate("check_build_budget.py")
        for token in ("494 public header(s)", "header ratio 0.946 (494 headers / 522 cpp)",
                      "json reach 1.4% (7 of 494 headers)", "json direct 6 of 494 headers",
                      "0 closure(s) over 50"):
            self.assertIn(token, output)
        rows = {line.split("\t")[0]: line.split("\t") for line in
                read("quality/build-budget.tsv").splitlines()
                if line and not line.startswith("#")}
        self.assertEqual(rows["header_closure_over_50"][1:3], ["0", "0"])
        self.assertEqual(rows["header_closure_over_50"][4],
                         "0132-close-wide-header-closures.md")
        self.assertEqual(rows["public_headers"][1:3], ["494", "494"])
        self.assertEqual(rows["header_ratio"][1:3],
                         ["0.946360153256705", "0.946360153256705"])
        self.assertEqual(rows["json_direct_carriers"][1:3], ["6", "6"])

    # @scenario quality/wide-header-closure#Both former wide facades are registered at 49
    def test_former_wide_facades_registered_at_49(self) -> None:
        self.assertIn("ok (42 header(s)", gate("check_header_closure.py"))
        rows = {}
        for line in read("cmake/header-closure-budget.tsv").splitlines():
            if line and not line.startswith("#"):
                cells = line.split("\t")
                rows[cells[0]] = (int(cells[1]), cells[2])
        self.assertEqual(len(rows), 42)
        self.assertEqual(rows["app/application_events.hpp"][0], 49)
        self.assertEqual(rows["logging/iceoryx2_logger.hpp"][0], 49)
        self.assertIn("ADR 0132", rows["app/application_events.hpp"][1])
        self.assertIn("ADR 0132", rows["logging/iceoryx2_logger.hpp"][1])
        self.assertEqual(rows["app/application.hpp"][0], 50)
        self.assertEqual(rows["hw/can/com/can_receiver.hpp"][0], 43)
        self.assertEqual(rows["synchro/detail/sync_generator_impl.hpp"][0], 89)

    # @scenario quality/wide-header-closure#Active specs, docs and facts track zero closure
    def test_active_specs_docs_and_facts_track_zero_closure(self) -> None:
        spec = read("openspec/specs/app/compile-surface/spec.md")
        self.assertIn("`header_closure_over_50` is at most 0", spec)
        self.assertIn("(measured 24)", spec)
        self.assertIn("`tracing::Tracer`", spec)
        docs = read("docs/agents/quality-gates.md")
        self.assertIn("Today 0 (ceiling 0, target 0", docs)
        self.assertIn("**42** budgeted headers", docs)
        self.assertIn("ADR 0132", read("docs/agents/architecture-rules.md"))
        self.assertIn("ADR 0132", read("docs/architecture.md"))
        facts = gate("check_architecture_docs.py", "--show-facts")
        expected = {
            "modules": 19, "headers_total": 548, "headers_public": 494,
            "headers_detail": 54, "source_cpp": 283, "cli_tools": 23,
            "capabilities": 250 if archived() else 249,
            "requirements": 1942 if archived() else 1937,
            "scenarios": 5956 if archived() else 5938,
            "adrs": 131, "archived_changes": 423 if archived() else 422,
        }
        for key, value in expected.items():
            self.assertIn(f"{key}: {value}", facts, (key, facts))
        self.assertEqual(run("tests/quality/spec_consistency_test.py").returncode, 0)
        if archived():
            self.assertIn("ok", gate("check_quality_gates_docs.py"))
        self.assertIn("ok", gate("check_docs_links.py"))

    # @scenario quality/wide-header-closure#Closure regression fixtures fail closed
    def test_closure_regression_fixtures_fail_closed(self) -> None:
        self.assertEqual(run("cmake/check_build_budget.py", "--self-test").returncode, 0)
        with tempfile.TemporaryDirectory(prefix="nexigen-wide-") as tmp:
            root = Path(tmp)
            inc = root / "include" / "nexigen"
            inc.mkdir(parents=True)
            (root / "cmake").mkdir()
            (inc / "wide.hpp").write_text(
                "#pragma once\n" + "".join(
                    f"#include <nexigen/h{i}.hpp>\n" for i in range(51)), encoding="utf-8")
            for i in range(51):
                (inc / f"h{i}.hpp").write_text("#pragma once\n", encoding="utf-8")
            (root / "cmake" / "header-closure-budget.tsv").write_text(
                "# header\tbudget\tnote\nwide.hpp\t50\tfixture\n", encoding="utf-8")
            over = run("cmake/check_header_closure.py", root=root)
            self.assertEqual(over.returncode, 1, over.stdout + over.stderr)
            self.assertIn("wide.hpp", over.stdout)
            (root / "cmake" / "header-closure-budget.tsv").write_text(
                "# header\tbudget\tnote\nmissing.hpp\t10\tfixture\n", encoding="utf-8")
            stale = run("cmake/check_header_closure.py", root=root)
            self.assertEqual(stale.returncode, 1, stale.stdout + stale.stderr)
            self.assertIn("stale", stale.stdout)

    # @scenario quality/wide-header-closure#Public, schema and config contracts stay unchanged
    def test_public_schema_and_config_contracts_unchanged(self) -> None:
        self.assertIn("ok (494 public header(s), 0 listed)",
                      gate("check_public_surface.py"))
        self.assertIn("types=72, members=258", gate("check_config_api.py", "--report"))
        self.assertIn("ok (14 contract(s))",
                      gate("check_contract_compatibility.py", "--report"))
        self.assertIn("28 schema(s)", gate("check_json_schema_compatibility.py"))
        self.assertIn("ok (12 headers: 4 both, 8 com_only)",
                      gate("check_definitions_support.py"))
        self.assertIn("219 header(s)", gate("check_json_free.py"))
        self.assertIn("ok", gate("check_layering.py"))
        self.assertIn("ok", gate("check_detail_privacy.py"))

    # @scenario quality/wide-header-closure#Hot paths, allocation and sanitizer behavior stay unchanged
    def test_hot_paths_allocation_and_sanitizer_behavior_unchanged(self) -> None:
        events = read("include/nexigen/app/application_events.hpp")
        config_cpp = read("src/logging/iceoryx2_logger_config.cpp")
        for text in (events, config_cpp):
            self.assertNotIn("new std::atomic", text)
            self.assertNotIn("alignas(", text)
            self.assertNotIn("memory_order_", text)
        header = read("include/nexigen/logging/iceoryx2_logger.hpp")
        self.assertNotIn("alignas(", header)
        matrix = [line for line in read("quality/test-matrix.tsv").splitlines()
                  if line and not line.startswith("#")]
        self.assertEqual(len(matrix), 8)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        self.assertIn("nexigen_logging_com_tests", read("tests/CMakeLists.txt"))

    # @scenario quality/wide-header-closure#Header-cost sample is refreshed within unchanged bounds
    def test_header_cost_sample_refreshed_within_bounds(self) -> None:
        lines = [line for line in read("quality/header-cost.tsv").splitlines() if line]
        self.assertTrue(lines[0].startswith(
            "# protocol\tmeasure-header-cost-v1\twarmup=1\trounds=5"))
        rows = [line.split("\t") for line in lines[2:]]
        self.assertEqual(len(rows), 49)
        self.assertTrue(all(len(row) == 9 for row in rows))
        for row in rows:
            self.assertLess(float(row[1]), 5000.0, row[0])
            self.assertLess(float(row[2]), 5000.0, row[0])
            self.assertLess(float(row[3]), 5000.0, row[0])
            self.assertEqual(row[6], "2026-12-29", row[0])
            self.assertEqual(row[7], "5", row[0])
        self.assertEqual(run("cmake/measure_header_cost.py", "--self-test").returncode, 0)
        self.assertEqual(len([l for l in read("cmake/header-cost-sample.txt").splitlines()
                              if l and not l.startswith("#")]), 49)

    # @scenario quality/wide-header-closure#COM and COM-free configurations and packaging stay valid
    def test_com_and_com_free_configurations_and_packaging(self) -> None:
        self.assertEqual(len(list((ROOT / "src").rglob("*.cpp"))), 283)
        self.assertEqual(len([line for line in read("cmake/definitions-support.tsv").splitlines()
                              if line and not line.startswith("#")]), 12)
        modules = [p for p in (ROOT / "include" / "nexigen").iterdir() if p.is_dir()]
        self.assertEqual(len(modules), 19)
        tools = [p for p in (ROOT / "tools").iterdir()
                 if p.is_dir() and p.name.startswith("nexigen-")]
        self.assertEqual(len(tools), 23)
        self.assertTrue((ROOT / "tests/packaging/smoke_test.sh").is_file())
        cmake = read("tests/CMakeLists.txt")
        self.assertIn("nexigen_packaging_tests", cmake)
        self.assertIn("ok (494 public header(s), 0 listed)",
                      gate("check_public_surface.py"))

    # @scenario quality/wide-header-closure#New capability test and CTest register all twenty scenarios
    def test_new_capability_test_and_ctest_register_twenty(self) -> None:
        path = Path(__file__)
        self.assertLessEqual(len(path.read_text(encoding="utf-8").splitlines()), 500)
        spec = (ROOT / "openspec/specs" / CAPABILITY / "spec.md" if archived() else
                ROOT / "openspec/changes/close-wide-header-closures/specs"
                / CAPABILITY / "spec.md")
        names = headings(spec)
        self.assertEqual(len(names), 20)
        declared = annotations(path)
        self.assertEqual(len(declared), 20)
        self.assertEqual(set(declared), set(names))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_wide_header_closure_test"), 4)
        self.assertIn("tests/quality/wide_header_closure_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    # @scenario quality/wide-header-closure#Existing active tests and fixtures match zero-closure counts
    def test_existing_active_tests_match_zero_closure_counts(self) -> None:
        files = (
            "tests/quality/public_surface_compression_test.py",
            "tests/quality/public_surface_retirement_test.py",
            "tests/quality/public_surface_exception_closure_test.py",
            "tests/quality/json_schema_compiled_data_ownership_test.py",
            "tests/quality/test_suite_retirement_test.py",
        )
        for relative in files:
            text = read(relative)
            self.assertNotIn("2 closure(s) over 50", text, relative)
            self.assertNotIn("header_closure_over_50\\t2\\t2", text, relative)
            self.assertNotIn("ok (40 header(s)", text, relative)
        combined = "\n".join(read(relative) for relative in files)
        self.assertIn("0 closure(s) over 50", combined)
        self.assertIn("header_closure_over_50\\t0\\t0", combined)
        self.assertIn("ok (42 header(s)", combined)
        self.assertIn("== 42", combined)
        docs_gate = read("tests/quality/quality_gates_docs_gate_test.py")
        self.assertIn('self.assertEqual(fields["header_closure_rows"], "42")', docs_gate)
        self.assertIn('("header_closure_rows", "42", "2")', docs_gate)
        self.assertIn('("header_closure_rows", "40")', docs_gate)

    # @scenario quality/wide-header-closure#Traceability and risk rows bind the capability
    def test_traceability_and_risk_rows_bind_capability(self) -> None:
        trace = next((l for l in read("quality/traceability.tsv").splitlines()
                      if l.startswith(CAPABILITY + "\t")), "")
        self.assertIn("nexigen_wide_header_closure_test", trace)
        risk = next((l.split("\t") for l in read("quality/traceability-risk.tsv").splitlines()
                     if l.startswith(CAPABILITY + "\t")), [])
        self.assertTrue(risk, "missing wide-header-closure risk row")
        self.assertEqual(risk[1:3], ["standard", "100.0"])
        self.assertIn("20/20", risk[3])
        if archived():
            self.assertIn("capabilities bound to existing tests",
                          gate("check_traceability.py"))
            self.assertIn("capabilities_below_floor 0",
                          gate("gen_scenario_map.py", "--check"))
            self.assertIn("risk floors accepted", gate("check_ratchet.py"))
            bound = [l for l in read("quality/scenario-map.tsv").splitlines()
                     if l.startswith(CAPABILITY + "\t")]
            self.assertEqual(len(bound), 20)
            self.assertEqual(len([l for l in read("quality/traceability-risk.tsv").splitlines()
                                  if l and not l.startswith("#")]), 250)
        else:
            spec = (ROOT / "openspec/changes/close-wide-header-closures/specs"
                    / CAPABILITY / "spec.md")
            self.assertEqual(len(headings(spec)), 20)

    # @scenario quality/wide-header-closure#Final sequential verification passes with clean ledger closeout
    def test_final_verification_and_clean_ledger_closeout(self) -> None:
        validate = read("scripts/validate.sh")
        for token in ("--tier", "ci", "coverage", "coverage-com", "-j"):
            self.assertIn(token, validate)
        self.assertTrue((ROOT / "scripts/run-test-matrix.sh").is_file())
        adr = read("docs/adr/0132-close-wide-header-closures.md")
        for token in ("Accepted", "2026-12-29", "0132", "49", "24", "42",
                      "Rejected alternatives", "Verification", "Migration",
                      "run-test-matrix.sh", "record_archive_fact_corrections.py"):
            self.assertIn(token, adr, token)
        for relative in ("CHANGELOG.md", "AGENTS.md", "openspec/config.yaml",
                         "GLOSSARY.md", "GLOSSARY_RUS.md",
                         "docs/agents/quality-gates.md",
                         "docs/agents/architecture-rules.md"):
            self.assertIn("0132", read(relative), relative)
        ledger = read("quality/archive-fact-corrections.tsv").splitlines()
        self.assertEqual(ledger[0], "# archive_fact_corrections 1")
        if archived():
            keys = []
            for line in ledger[2:]:
                if not line.strip() or line.startswith("#"):
                    continue
                cells = line.split("\t")
                if (cells[3] == "close-wide-header-closures"
                        and cells[1] == "2026-12-29"):
                    keys.append((cells[0], cells[3], cells[1]))
            self.assertTrue(keys, "missing archive-fact closeout snapshot rows")
            self.assertEqual(len(keys), len(set(keys)))


if __name__ == "__main__":
    unittest.main()
