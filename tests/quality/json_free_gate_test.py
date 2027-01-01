#!/usr/bin/env python3
"""Scenario tests for cmake/check_json_free.py (spec core/json-free-vocabulary)."""

from __future__ import annotations

import contextlib
import datetime
import importlib.util
import io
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


if __name__ == "__main__":
    unittest.main()
