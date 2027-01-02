#!/usr/bin/env python3
"""Scenario tests for cmake/check_json_free.py (spec core/json-free-vocabulary)."""

from __future__ import annotations

import contextlib
import datetime
import hashlib
import importlib.util
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_json_free", REPO_ROOT / "cmake" / "check_json_free.py")
json_free = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(json_free)

BUDGET_SPEC = importlib.util.spec_from_file_location(
    "check_build_budget", REPO_ROOT / "cmake" / "check_build_budget.py")
build_budget = importlib.util.module_from_spec(BUDGET_SPEC)
BUDGET_SPEC.loader.exec_module(build_budget)

COVERAGE_SPEC = importlib.util.spec_from_file_location(
    "coverage_report", REPO_ROOT / "cmake" / "coverage_report.py")
coverage_report = importlib.util.module_from_spec(COVERAGE_SPEC)
COVERAGE_SPEC.loader.exec_module(coverage_report)

LIST_HEADER = "# header (relative to include/nexigen/)\n"
ROOT = REPO_ROOT


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")



def read_repo(relative: str) -> str:
    return (REPO_ROOT / relative).read_text(encoding="utf-8")


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "include" / "nexigen" / "core").mkdir(parents=True)
        (self.root / "cmake").mkdir()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_gate(self, entries: list[str]) -> tuple[int, str]:
        list_path = self.root / "cmake" / "json-free-headers.txt"
        list_path.write_text(LIST_HEADER + "".join(f"{entry}\n" for entry in entries),
                             encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(self.root, list_path)
        return code, output.getvalue()

    def test_listed_header_reaching_json_fails_with_chain(self) -> None:
        self.write("include/nexigen/core/a.hpp", "#pragma once\n#include <nexigen/core/b.hpp>\n")
        self.write("include/nexigen/core/b.hpp",
                   "#pragma once\n#include <nlohmann/json.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("core/a.hpp: reaches nlohmann via "
                      "nexigen/core/a.hpp -> nexigen/core/b.hpp (nlohmann/json.hpp)", output)

    def test_direct_parser_include_fails(self) -> None:
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nlohmann/json.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("nlohmann/json.hpp", output)

    def test_forward_declaration_is_allowed(self) -> None:
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nlohmann/json_fwd.hpp>\n")
        code, output = self.run_gate(["core/a.hpp"])
        self.assertEqual(code, 0, output)
        self.assertIn("json-free: ok (1 header(s)", output)

    def test_clean_header_passes(self) -> None:
        self.write("include/nexigen/core/error_code.hpp",
                   "#pragma once\n#include <string_view>\n")
        self.write("include/nexigen/core/a.hpp",
                   "#pragma once\n#include <nexigen/core/error_code.hpp>\n")
        code, output = self.run_gate(["core/a.hpp", "core/error_code.hpp"])
        self.assertEqual(code, 0, output)
        self.assertIn("json-free: ok (2 header(s)", output)

    def test_stale_entry_fails(self) -> None:
        code, output = self.run_gate(["core/missing.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("stale entry, header not found: core/missing.hpp", output)

    def test_duplicate_entry_fails(self) -> None:
        self.write("include/nexigen/core/a.hpp", "#pragma once\n")
        code, output = self.run_gate(["core/a.hpp", "core/a.hpp"])
        self.assertEqual(code, 1, output)
        self.assertIn("listed twice", output)

    def test_repository_gate_is_green_and_wired(self) -> None:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(REPO_ROOT, REPO_ROOT / "cmake" / "json-free-headers.txt")
        self.assertEqual(code, 0, output.getvalue())
        runner = (REPO_ROOT / "cmake" / "quality_gate_runner.py").read_text(encoding="utf-8")
        self.assertIn("check_json_free", runner)

    # @scenario wire/can-vocabulary#Wire headers stay JSON-free
    # @scenario wire/schema-layout#JSON-free gate covers the moved header
    def test_wire_headers_are_listed_and_json_free(self) -> None:
        entries = {
            line.strip()
            for line in (REPO_ROOT / "cmake" / "json-free-headers.txt")
            .read_text(encoding="utf-8")
            .splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        }
        for header in (
            "wire/can/can_channel_state.hpp",
            "wire/can/can_channel_status.hpp",
            "wire/can/can_error_flags.hpp",
            "wire/can/can_frame_flags.hpp",
            "wire/can/can_message.hpp",
            "wire/can/can_message_batch.hpp",
            "wire/can/can_message_kind.hpp",
            "wire/can/can_message_origin.hpp",
            "wire/can/can_timestamp_source.hpp",
            "wire/schema/schema_layout.hpp",
        ):
            self.assertIn(header, entries)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(REPO_ROOT, REPO_ROOT / "cmake" / "json-free-headers.txt")
        self.assertEqual(code, 0, output.getvalue())

    def test_core_declaration_headers_are_json_free(self) -> None:
        entries = {
            line.strip()
            for line in (REPO_ROOT / "cmake" / "json-free-headers.txt")
            .read_text(encoding="utf-8")
            .splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        }
        base = REPO_ROOT / "include"
        graph = json_free.header_graph.load_graph(base)
        # @scenario core/json-declarations#The result header is JSON-free
        self.assertIn("core/result.hpp", entries)
        self.assertIsNone(
            json_free.header_graph.chain_to_json(base, graph, "nexigen/core/result.hpp"))
        self.assertNotIn("#include <nlohmann/json.hpp>",
                         read_repo("include/nexigen/core/result.hpp"))
        # @scenario core/json-declarations#The log level header is JSON-free
        self.assertIn("core/log_level.hpp", entries)
        self.assertIsNone(
            json_free.header_graph.chain_to_json(base, graph, "nexigen/core/log_level.hpp"))
        self.assertNotIn("#include <nlohmann/json.hpp>",
                         read_repo("include/nexigen/core/log_level.hpp"))

    def test_remaining_core_carriers_are_deferred(self) -> None:
        todo = read_repo("TODO.md")
        # @scenario core/json-declarations#Remaining core carriers are deferred
        self.assertIn("module-wide out-of-line program", todo)
        for carrier in ("core/enum_traits.hpp", "core/json_field.hpp",
                        "core/settings_io.hpp"):
            self.assertIn(carrier, todo)
            self.assertIn("#include <nlohmann/json.hpp>",
                          read_repo("include/nexigen/" + carrier))

    def test_core_is_a_compiled_target(self) -> None:
        core_cmake = read_repo("src/core/CMakeLists.txt")
        # @scenario core/json-declarations#Core is a compiled target
        # @scenario quality/json-out-of-line#A header-only module becomes compiled
        self.assertIn("add_library(nexigen_core STATIC", core_cmake)
        self.assertIn("file(GLOB NEXIGEN_CORE_SOURCES CONFIGURE_DEPENDS", core_cmake)
        self.assertIn("${CMAKE_CURRENT_SOURCE_DIR}/*.cpp", core_cmake)
        for unit in ("src/core/error_code_json.cpp", "src/core/log_level_json.cpp"):
            self.assertTrue((REPO_ROOT / unit).is_file(), unit)
        fixture = read_repo("tests/quality/fixtures/configure-baseline-nocom.tsv")
        row = next(
            line for line in fixture.splitlines()
            if line.startswith("nexigen_core\tSTATIC_LIBRARY\tSOURCES\t"))
        self.assertIn("src/core/error_code_json.cpp", row)
        self.assertIn("src/core/log_level_json.cpp", row)

    def test_coverage_sees_the_new_core_units(self) -> None:
        units = ("src/core/error_code_json.cpp", "src/core/log_level_json.cpp")
        counts = {}
        for unit in units:
            path = REPO_ROOT / unit
            self.assertTrue(path.is_file(), unit)
            counts[(str(path.resolve()), 1)] = 1
        _, _, _, _, totals, _ = coverage_report.summarize(counts, {}, str(REPO_ROOT))
        # @scenario core/json-declarations#Coverage sees the new units
        self.assertEqual(totals["core"][0], 2)
        exclusions = read_repo("cmake/coverage-exclusions.tsv")
        for unit in units:
            self.assertNotIn(unit, exclusions)
        self.assertIn("coverage.module\tcore\t", read_repo("quality/ratchet.tsv"))

    def test_json_share_ceiling_matches_measured_and_gate_passes(self) -> None:
        budget_path = REPO_ROOT / "quality" / "build-budget.tsv"
        entries, errors = build_budget.parse_budget(budget_path.read_text(encoding="utf-8"),
                                                    REPO_ROOT)
        self.assertEqual(errors, [])
        share, _, _ = build_budget.json_reach_share(
            REPO_ROOT, json_free.header_graph.load_graph(REPO_ROOT / "include"))
        # @scenario core/json-declarations#The ceiling drops with the change
        self.assertAlmostEqual(entries["json_reach_share"][0], share, places=4)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = build_budget.run(
                REPO_ROOT, REPO_ROOT / "quality" / "foundational-headers.txt",
                budget_path, datetime.date.today(), str(budget_path))
        self.assertEqual(code, 0, output.getvalue())

    def test_json_interim_target_is_reachable(self) -> None:
        budget_path = REPO_ROOT / "quality" / "build-budget.tsv"
        entries, errors = build_budget.parse_budget(budget_path.read_text(encoding="utf-8"),
                                                    REPO_ROOT)
        self.assertEqual(errors, [])
        share, _, _ = build_budget.json_reach_share(
            REPO_ROOT, json_free.header_graph.load_graph(REPO_ROOT / "include"))
        adr = read_repo("docs/adr/0031-json-out-of-line-core.md")
        # @scenario core/json-declarations#The interim target is reachable
        self.assertIn("60 % by 2027-06-30", adr)
        self.assertLessEqual(share, 60.0)
        self.assertLessEqual(entries["json_reach_share"][1], 60.0)

    def test_long_term_direction_is_recorded(self) -> None:
        adr = read_repo("docs/adr/0031-json-out-of-line-core.md")
        todo = read_repo("TODO.md")
        # @scenario core/json-declarations#The long-term direction is recorded
        self.assertIn("40 %", adr)
        self.assertIn("not reachable by `core` alone", " ".join(adr.split()))
        self.assertIn("40 %", todo)
        self.assertIn("module-wide out-of-line program", todo)



class JsonOutOfLineTest(unittest.TestCase):
    def _budget(self) -> dict[str, tuple[float, float, str, str]]:
        entries, errors = build_budget.parse_budget(
            read_repo("quality/build-budget.tsv"), REPO_ROOT)
        self.assertEqual(errors, [])
        return entries

    def test_converted_header_leaves_direct_carrier_set(self) -> None:
        header = "exec/suite/suite_manifest.hpp"
        entries = {
            line.strip()
            for line in read_repo("cmake/json-free-headers.txt").splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        }
        # @scenario quality/json-out-of-line#A converted header leaves the direct carrier set
        self.assertIn(header, entries)
        text = read_repo("include/nexigen/" + header)
        self.assertNotIn("nlohmann/json.hpp", text)
        self.assertIn("nlohmann/json_fwd.hpp", text)
        graph = json_free.header_graph.load_graph(REPO_ROOT / "include")
        self.assertIsNone(json_free.header_graph.chain_to_json(
            REPO_ROOT / "include", graph, "nexigen/" + header))
        budget = self._budget()
        direct, _surface = build_budget.json_direct_carriers(REPO_ROOT, graph)
        self.assertEqual(float(direct), budget["json_direct_carriers"][0])
        self.assertLessEqual(direct, 16)

    def test_consumer_still_links_compiled_json_definition(self) -> None:
        header = read_repo("include/nexigen/core/result.hpp")
        unit = read_repo("src/core/error_code_json.cpp")
        # @scenario quality/json-out-of-line#The consumer still links
        self.assertIn("nlohmann/json_fwd.hpp", header)
        self.assertIn("void to_json(nlohmann::json& j, const ErrorCode", unit)
        self.assertIn("void from_json(const nlohmann::json& j, ErrorCode& out) noexcept", unit)
        core_cmake = read_repo("src/core/CMakeLists.txt")
        self.assertIn("add_library(nexigen_core STATIC", core_cmake)
        self.assertIn("file(GLOB NEXIGEN_CORE_SOURCES CONFIGURE_DEPENDS", core_cmake)
        self.assertIn("${CMAKE_CURRENT_SOURCE_DIR}/*.cpp", core_cmake)
        tests_cmake = read_repo("tests/CMakeLists.txt")
        self.assertIn("target_link_libraries(nexigen_core_tests PRIVATE nexigen_core", tests_cmake)

    def test_no_companion_header_appears(self) -> None:
        # @scenario quality/json-out-of-line#No companion header appears
        companion = []
        for path in sorted((REPO_ROOT / "include/nexigen").rglob("*.hpp")):
            if "/detail/" in path.as_posix():
                continue
            if path.name.endswith("_json.hpp"):
                companion.append(path.relative_to(REPO_ROOT / "include/nexigen").as_posix())
        self.assertEqual(companion, ["runtime/thread_management_json.hpp"])
        for absent in ("core/error_code_json.hpp", "core/log_level_json.hpp",
                       "exec/suite/suite_manifest_json.hpp"):
            self.assertFalse((REPO_ROOT / "include/nexigen" / absent).exists(), absent)
        for unit in ("src/core/error_code_json.cpp", "src/core/log_level_json.cpp"):
            self.assertTrue((REPO_ROOT / unit).is_file(), unit)

    def test_share_cannot_be_lowered_without_helping_consumer(self) -> None:
        adr = read_repo("docs/adr/0032-json-out-of-line-modules.md")
        # @scenario quality/json-out-of-line#The share cannot be lowered without helping a consumer
        self.assertIn("No companion `*_json.hpp`", adr)
        self.assertIn("companion", adr.lower())
        self.assertIn("metric", adr.lower())
        for path in sorted((REPO_ROOT / "include/nexigen").rglob("*.hpp")):
            if "/detail/" in path.as_posix():
                continue
            if path.name.endswith("_json.hpp") and path.name != "thread_management_json.hpp":
                self.fail(f"companion header present: {path}")

    def test_wave_lowers_direct_carrier_count(self) -> None:
        budget = self._budget()
        graph = json_free.header_graph.load_graph(REPO_ROOT / "include")
        direct, _surface = build_budget.json_direct_carriers(REPO_ROOT, graph)
        # @scenario quality/json-out-of-line#A wave lowers the count
        self.assertEqual(float(direct), budget["json_direct_carriers"][0])
        self.assertEqual(float(direct), budget["json_direct_carriers"][1])
        self.assertLessEqual(direct, 6)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = build_budget.run(
                REPO_ROOT, REPO_ROOT / "quality" / "foundational-headers.txt",
                REPO_ROOT / "quality" / "build-budget.tsv", datetime.date.today(),
                str(REPO_ROOT / "quality" / "build-budget.tsv"))
        self.assertEqual(code, 0, output.getvalue())

    def test_new_direct_carrier_fails_with_count_and_ceiling(self) -> None:
        errors: list[str] = []
        build_budget.enforce_shrink_only(
            "json_direct_carriers", 7.0, (6.0, 6.0, "-", "-"),
            datetime.date(2027, 1, 2), "json direct carriers",
            "7 of 480 public headers", errors, 1e-9)
        # @scenario quality/json-out-of-line#A new direct carrier fails
        self.assertTrue(any("7 of 480" in error and "ceiling 6" in error
                            for error in errors), errors)

    def test_target_matches_recorded_floor(self) -> None:
        budget = self._budget()
        adr = read_repo("docs/adr/0035-json-out-of-line-wave-4.md")
        # @scenario quality/json-out-of-line#The target matches the floor
        ceiling, target, date, cited = budget["json_reach_share"]
        self.assertEqual(ceiling, target)
        self.assertEqual(date, "-")
        self.assertTrue((REPO_ROOT / "docs" / "adr" / cited).is_file(), cited)
        self.assertIn("pair programme", adr)
        self.assertIn("parser", adr)
        current_adr = read_repo("docs/adr/" + cited)
        self.assertIn("1.5", current_adr)
        self.assertIn("json_reach_share", current_adr)

    def test_follow_up_waves_are_named(self) -> None:
        todo = read_repo("TODO.md")
        # @scenario quality/json-out-of-line#Waves are named
        for token in ("json-out-of-line-core", "json-out-of-line-modules",
                      "json-out-of-line-wave-2", "json-out-of-line-wave-3",
                      "json-out-of-line-wave-4", "68", "65", "59", "14",
                      "50.9", "41.8", "20.9", "10.9"):
            self.assertIn(token, todo, token)

    def test_template_json_stays_parser_free(self) -> None:
        headers = (
            "tracing/tracer.hpp",
            "tracing/scoped_span.hpp",
            "tracing/composite_trace_sink.hpp",
            "tracing/span_record.hpp",
            "metrics/metric_record.hpp",
            "metrics/instrument_helpers.hpp",
        )
        # @scenario quality/json-out-of-line#Template JSON stays parser-free
        entries = {
            line.strip()
            for line in read_repo("cmake/json-free-headers.txt").splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        }
        for header in headers:
            self.assertIn(header, entries)
            text = read_repo("include/nexigen/" + header)
            self.assertIn("nlohmann/json_fwd.hpp", text, header)
            self.assertNotIn("nlohmann/json.hpp", text, header)
        record_format = read_repo("src/tracing/record_format.cpp")
        for helper in ("write_tracer_json", "write_scoped_span_json",
                       "write_composite_trace_sink_json"):
            self.assertIn(helper, record_format)
        snapshot_format = read_repo("src/metrics/snapshot_format.cpp")
        self.assertIn("write_classification_json", snapshot_format)
        self.assertIn("write_counter_value_json", snapshot_format)
        tracer_tests = read_repo("tests/tracing/tracer_provider_test.cpp")
        self.assertIn("scoped_span.hpp", tracer_tests)
        self.assertIn("byte", tracer_tests.lower())

    def test_newly_parser_free_headers_are_enforced(self) -> None:
        entries = [
            line.strip()
            for line in read_repo("cmake/json-free-headers.txt").splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        ]
        # @scenario quality/json-out-of-line#Newly parser-free headers are enforced
        for header in ("tracing/tracer.hpp", "tracing/scoped_span.hpp",
                       "tracing/composite_trace_sink.hpp", "tracing/span_record.hpp",
                       "metrics/metric_record.hpp", "metrics/instrument_helpers.hpp"):
            self.assertIn(header, entries)
        self.assertEqual(len(entries), len(set(entries)))
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = json_free.run(REPO_ROOT, REPO_ROOT / "cmake" / "json-free-headers.txt")
        self.assertEqual(code, 0, output.getvalue())

    def test_non_convertible_floor_is_recorded(self) -> None:
        budget = self._budget()
        # @scenario quality/json-out-of-line#The non-convertible floor is recorded
        self.assertEqual(budget["json_direct_carriers"][0], 6.0)
        self.assertEqual(budget["json_reach_share"][0], 1.5)
        self.assertEqual(budget["json_direct_carriers"][2], "-")
        self.assertEqual(budget["json_reach_share"][2], "-")
        cited = budget["json_reach_share"][3]
        self.assertTrue((REPO_ROOT / "docs/adr" / cited).is_file())
        adr = read_repo("docs/adr/" + cited)
        self.assertIn("1.5", adr)
        self.assertIn("json_direct_carriers", adr)
        todo = read_repo("TODO.md")
        self.assertIn("remaining **6** direct carriers", todo)
        self.assertIn("1.5 %", todo)


class DocsExportGateTest(unittest.TestCase):
    def test_self_test_runs_without_libreoffice(self) -> None:
        docs = ROOT / "docs"
        before = {path.name: path.read_bytes() for path in docs.glob("*-rus.doc")}
        env = os.environ.copy()
        env["PATH"] = "/nonexistent-python-free-path"
        result = subprocess.run(
            [sys.executable, str(ROOT / "scripts" / "regenerate-rus-docs.py"),
             "--self-test"],
            capture_output=True, text=True, timeout=60, env=env)
        # @scenario quality/docs-export#Self-test runs without LibreOffice
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("self-test passed", result.stdout)
        after = {path.name: path.read_bytes() for path in docs.glob("*-rus.doc")}
        self.assertEqual(before, after)

    def test_self_test_is_a_registered_quality_test(self) -> None:
        cmake = read("tests/CMakeLists.txt")
        # @scenario quality/docs-export#Self-test is a registered quality test
        self.assertGreaterEqual(cmake.count("nexigen_regenerate_rus_docs_selftest"), 2)
        main = cmake.split("add_test(NAME nexigen_regenerate_rus_docs_selftest", 1)[1]
        main_block = main.split("set_tests_properties(", 1)[1].split(")", 1)[0]
        self.assertIn('LABELS "quality"', main_block)
        self.assertIn("scripts/regenerate-rus-docs.py", main)
        self.assertIn("--self-test", main)
        self.assertIn("regenerate-rus-docs selftest: skipped (python3 not found)",
                      cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)

    def test_missing_libreoffice_modifies_no_target(self) -> None:
        docs = ROOT / "docs"
        before = {path.name: path.read_bytes() for path in docs.glob("*-rus.doc")}
        env = os.environ.copy()
        env["PATH"] = "/nonexistent-python-free-path"
        result = subprocess.run(
            [sys.executable, str(ROOT / "scripts" / "regenerate-rus-docs.py"),
             "time-base-rus"],
            capture_output=True, text=True, timeout=60, env=env)
        # @scenario quality/docs-export#Missing LibreOffice modifies no target
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("LibreOffice", result.stderr)
        self.assertIn("no targets were modified", result.stderr)
        after = {path.name: path.read_bytes() for path in docs.glob("*-rus.doc")}
        self.assertEqual(before, after)

    def test_release_documentation_identifies_the_manual_step(self) -> None:
        quality_gates = read("docs/agents/quality-gates.md")
        skill = read(".opencode/skills/component-docs/SKILL.md")
        # @scenario quality/docs-export#Release documentation identifies the manual step
        for text, name in ((quality_gates, "quality-gates"),
                           (skill, "component-docs")):
            self.assertIn("scripts/regenerate-rus-docs.py", text, name)
            self.assertIn("release-checklist", text.lower(), name)
            self.assertIn(".doc", text, name)
            self.assertIn("CI", text, name)


class ReproducibleBuildsGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _fetch(self, archive: Path, digest: str) -> subprocess.CompletedProcess[str]:
        project = self.root / f"proj-{digest[:6]}"
        project.mkdir()
        (project / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.28)\n"
            "project(hash_probe NONE)\n"
            "include(FetchContent)\n"
            f"FetchContent_Declare(dep URL file://{archive} "
            f"URL_HASH SHA256={digest})\n"
            "FetchContent_Populate(dep)\n",
            encoding="utf-8")
        return subprocess.run(
            ["cmake", "-S", str(project), "-B", str(project / "build")],
            capture_output=True, text=True, timeout=120)

    def test_correct_archive_is_accepted(self) -> None:
        cmake = read("CMakeLists.txt")
        # @scenario quality/reproducible-builds#Correct archive is accepted
        self.assertIn("find_package(nlohmann_json 3.12.0 EXACT QUIET)", cmake)
        self.assertIn("nlohmann/json/archive/refs/tags/v3.12.0.tar.gz", cmake)
        self.assertRegex(cmake, r"URL_HASH SHA256=[0-9a-f]{64}")
        source = self.root / "payload"
        source.mkdir()
        (source / "a.txt").write_text("hello\n", encoding="utf-8")
        archive = self.root / "payload.tar.gz"
        with tarfile.open(archive, "w:gz") as handle:
            handle.add(source / "a.txt", arcname="a.txt")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        result = self._fetch(archive, digest)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_tampered_archive_is_rejected(self) -> None:
        source = self.root / "payload"
        source.mkdir()
        (source / "a.txt").write_text("hello\n", encoding="utf-8")
        archive = self.root / "payload.tar.gz"
        with tarfile.open(archive, "w:gz") as handle:
            handle.add(source / "a.txt", arcname="a.txt")
        digest = "0" * 64
        # @scenario quality/reproducible-builds#Tampered archive is rejected
        result = self._fetch(archive, digest)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("hash", (result.stdout + result.stderr).lower())
        self.assertFalse((self.root / f"proj-{digest[:6]}" / "build" / "_deps" /
                          "dep-subbuild" / "dep-populate-prefix" / "src" /
                          "dep" / "a.txt").exists())

    def _probe_options(self, native: str) -> list[str]:
        project = self.root / f"opt-{native}"
        project.mkdir()
        (project / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.28)\n"
            "project(opt_probe CXX)\n"
            f"option(NEXIGEN_NATIVE_ARCH \"native\" {native})\n"
            f"include(\"{ROOT / 'cmake' / 'Optimizations.cmake'}\")\n"
            "add_library(fake INTERFACE)\n"
            "nexigen_set_optimizations(fake)\n"
            "get_target_property(opts fake INTERFACE_COMPILE_OPTIONS)\n"
            "file(WRITE \"${CMAKE_BINARY_DIR}/opts.txt\" \"${opts}\")\n",
            encoding="utf-8")
        result = subprocess.run(
            ["cmake", "-S", str(project), "-B", str(project / "build"),
             "-DCMAKE_BUILD_TYPE=Release"],
            capture_output=True, text=True, timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        text = (project / "build" / "opts.txt").read_text(encoding="utf-8")
        return text.replace(";", " ").split()

    def test_native_mode_remains_the_default(self) -> None:
        cmake = read("CMakeLists.txt")
        # @scenario quality/reproducible-builds#Native mode remains the default
        self.assertRegex(
            cmake,
            r"option\(NEXIGEN_NATIVE_ARCH\s+\"[^\"]*\"\s+ON\)")
        options = self._probe_options("ON")
        self.assertIn("-march=native", options)
        self.assertIn("-mtune=native", options)
        self.assertIn("-O3", options)

    def test_portable_mode_removes_host_specific_flags(self) -> None:
        options = self._probe_options("OFF")
        # @scenario quality/reproducible-builds#Portable mode removes host-specific flags
        self.assertNotIn("-march=native", options)
        self.assertNotIn("-mtune=native", options)
        self.assertIn("-O3", options)

    def test_portable_binaries_run_on_another_cpu(self) -> None:
        ci = read(".github/workflows/ci.yml")
        # @scenario quality/reproducible-builds#Portable binaries run on another CPU
        self.assertIn("PortableRelease", ci)
        self.assertIn("portable", ci.lower())
        portable = ci.split("PortableRelease", 1)[1].split("- name:", 1)[0]
        self.assertIn("-DNEXIGEN_NATIVE_ARCH=OFF", portable)
        self.assertIn("ctest --test-dir", ci)


class StorageBenchmarkGateTest(unittest.TestCase):
    def test_default_build_excludes_the_benchmark(self) -> None:
        cmake = read("CMakeLists.txt")
        # @scenario quality/storage-format-benchmark#Default build excludes the benchmark
        self.assertRegex(
            cmake,
            r"option\(NEXIGEN_BUILD_STORAGE_BENCHMARKS\s+\"[^\"]*\"\s+OFF\)")
        self.assertIn("if(NEXIGEN_BUILD_STORAGE_BENCHMARKS)\n"
                      "    add_subdirectory(benchmarks/recorder)", cmake)
        self.assertEqual(cmake.count("add_subdirectory(benchmarks/recorder)"), 1)

    def test_opt_in_build_produces_only_benchmark_targets(self) -> None:
        cmake = read("benchmarks/recorder/CMakeLists.txt")
        root = read("CMakeLists.txt")
        # @scenario quality/storage-format-benchmark#Opt-in build produces only benchmark targets
        self.assertIn("Deliberately no install()/export() rule", cmake)
        self.assertNotRegex(cmake, r"(?m)^\s*install\(")
        self.assertNotRegex(cmake, r"(?m)^\s*export\(")
        for target in ("nexigen_storage_bench", "nexigen_storage_bench_tests",
                       "nexigen_production_bench", "nexigen_mcap_bench"):
            self.assertIn(target, cmake)
            self.assertNotIn(target, root.split("set(NEXIGEN_EXPORT_TARGETS", 1)[1]
                             .split(")", 1)[0])

    def test_identical_payload_checksum(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        tests = read("benchmarks/recorder/tests/bench_tests.cpp")
        blob_header = read("benchmarks/recorder/payload_blob.hpp")
        # @scenario quality/storage-format-benchmark#Identical payload checksum
        self.assertIn("const PayloadBlob blob = PayloadBlob::create();", main)
        self.assertIn("RunOutput run_one(const Options& options, const WorkloadSpec& spec",
                      main)
        self.assertIn("blob.window(i, static_cast<std::size_t>(spec.payload_bytes))", main)
        self.assertIn("PayloadBlob::create()", tests)
        self.assertIn("0x635CFAB3U", tests)
        self.assertIn("checksum()", blob_header)

    def test_telemetry_and_video_workloads_cover_envelope(self) -> None:
        types = read("benchmarks/recorder/bench_types.cpp")
        main = read("benchmarks/recorder/main.cpp")
        # @scenario quality/storage-format-benchmark#Telemetry and video workloads cover the operating envelope
        for rate in ("10'000", "100'000", "1'000'000"):
            self.assertIn(rate, types, rate)
        for payload in ("256,", "384,", "4'464,"):
            self.assertIn(payload, types, payload)
        for rate in ("video-50", "video-100", "video-200",
                     "video-fullhd16-50"):
            self.assertIn(rate, types, rate)
        for mb in ("return 50;", "return 100;", "return 200;"):
            self.assertIn(mb, main, mb)

    def test_mcap_modes_are_measured(self) -> None:
        types = read("benchmarks/recorder/bench_types.cpp")
        main = read("benchmarks/recorder/main.cpp")
        # @scenario quality/storage-format-benchmark#MCAP modes are measured
        for mode in ("mcap-chunked-256k", "mcap-chunked-1m", "mcap-unchunked",
                     "mcap-no-message-index", "nxrec-batched-64k",
                     "nxrec-batched-1m"):
            self.assertIn(mode, types, mode)
        self.assertIn("256U * 1024U", main)
        self.assertIn("1024U * 1024U", main)
        self.assertIn(".no_message_index = true", main)
        self.assertIn("Mode::McapUnchunked", main)

    def test_video_candidates_are_measured(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        video = read("benchmarks/recorder/video_writer.hpp")
        # @scenario quality/storage-format-benchmark#Video candidates are measured
        self.assertIn("Mode::McapVideo", main)
        self.assertIn("Mode::NxvidVideo", main)
        self.assertIn("return run_nxvid(", main)
        self.assertIn("return run_mcap(", main)
        self.assertIn("kAlignment = 4096", video)

    def test_header_publication_cost_is_reported(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        bench = read("benchmarks/recorder/publish_bench.cpp")
        results = read("benchmarks/recorder/RESULTS.md")
        # @scenario quality/storage-format-benchmark#Header publication cost is reported
        self.assertIn("publish copy:", main)
        self.assertIn("publish header:", main)
        self.assertIn("heap delta:", main)
        self.assertIn("loan_with_header", bench)
        self.assertIn("sample.user_header_mut() = header;", bench)
        self.assertIn("send_copy", bench)
        self.assertIn("## Publish path", results)

    def test_producer_hot_path_is_reported_separately(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        bench = read("benchmarks/recorder/publish_bench.cpp")
        header = read("benchmarks/recorder/publish_bench.hpp")
        # @scenario quality/storage-format-benchmark#Producer hot path is reported separately
        self.assertIn("producer push:", main)
        self.assertIn("ring.try_push(frame)", bench)
        self.assertIn("producer_try_push", bench)
        self.assertIn("producer_try_push", header)
        results = " ".join(read("benchmarks/recorder/RESULTS.md").split())
        self.assertIn("producer path does not change", results)

    def test_every_metric_is_present(self) -> None:
        metrics = read("benchmarks/recorder/metrics.cpp")
        header = metrics.split("std::string tsv_header()", 1)[1].split("}", 1)[0]
        # @scenario quality/storage-format-benchmark#Every metric is present
        for field in ("throughput_mb_s", "cpu_thread_ms", "cpu_process_ms",
                      "p99_ns", "peak_rss_kb", "file_size", "index_size",
                      "recovery_ns", "crc_mode"):
            self.assertIn(field, header, field)

    def test_video_does_not_require_per_record_crc(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        types = read("benchmarks/recorder/bench_types.hpp")
        # @scenario quality/storage-format-benchmark#Video does not require per-record CRC-32C
        self.assertIn("return !options.video_crc || writer.crcs().size() == count;", main)
        self.assertIn("bool video_crc{false};", types)
        self.assertIn("video does not require per-record CRC-32C",
                      read("benchmarks/recorder/RESULTS.md"))

    def test_silent_loss_is_a_failure(self) -> None:
        main = read("benchmarks/recorder/main.cpp")
        # @scenario quality/storage-format-benchmark#Silent loss is a failure
        self.assertIn("verify->messages == output.result.messages", main)
        self.assertIn("verify->header_crc_ok && verify->payload_crc_ok", main)
        self.assertIn("verify->index_ok", main)
        self.assertIn("if (!result.verified) {", main)
        self.assertIn("return failed ? 1 : 0;", main)
        self.assertIn("return run_iterations(options, spec, blob, clock, overhead_ns, tsv);",
                      main)

    def test_reproducible_run_metadata_is_recorded(self) -> None:
        metrics = read("benchmarks/recorder/metrics.cpp")
        header = read("benchmarks/recorder/metrics.hpp")
        results = read("benchmarks/recorder/RESULTS.md")
        # @scenario quality/storage-format-benchmark#Reproducible run metadata is recorded
        for field in ("cpu_model", "governor", "kernel", "filesystem",
                      "compiler", "build_type", "mcap_commit", "ram_kb"):
            self.assertIn(field, header, field)
        for marker in ("# cpu=", "# kernel=", "# filesystem=", "# compiler=",
                       "# mcap_commit=", "# command="):
            self.assertIn(marker, metrics, marker)
        for token in ("CPU", "Kernel", "Filesystem", "Compiler", "MCAP",
                      "Iterations"):
            self.assertIn(token, results, token)
        self.assertIn("--workload logs-high", read("benchmarks/recorder/README.md"))

    def test_report_ends_in_a_recommendation(self) -> None:
        results = read("benchmarks/recorder/RESULTS.md")
        # @scenario quality/storage-format-benchmark#Report ends in a recommendation
        self.assertIn("## Recommendation", results)
        self.assertIn("**Telemetry storage:**", results)
        self.assertIn("**Video:**", results)
        self.assertIn("**Publish header:**", results)
        self.assertIn("## Findings", results)

    def test_no_production_format_changes(self) -> None:
        for directory in ("include", "src"):
            for path in (ROOT / directory).rglob("*"):
                if not path.is_file():
                    continue
                text = path.read_text(encoding="utf-8", errors="ignore")
                for token in ("nexigen::bench", "benchmarks/recorder",
                              "storage_bench"):
                    # @scenario quality/storage-format-benchmark#No production format changes
                    self.assertNotIn(token, text, f"{path}: {token}")
        self.assertIn("never installed or exported", read("benchmarks/recorder/README.md"))

if __name__ == "__main__":
    unittest.main()
