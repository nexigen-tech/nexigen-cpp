#!/usr/bin/env python3
"""Scenario tests for cmake/check_link_graph.py (spec quality/link-graph)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
FIXTURES = Path(__file__).resolve().parent / "fixtures" / "cmake"
SPEC = importlib.util.spec_from_file_location(
    "check_link_graph", REPO_ROOT / "cmake" / "check_link_graph.py")
link_graph = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(link_graph)

MODULES = ("core", "low", "mid", "high", "metrics")
TABLE = ("# module\trank\tnote\n"
         "core\t0\tvocabulary\n"
         "low\t1\tlower\n"
         "mid\t1\tsibling\n"
         "high\t2\tupper\n"
         "metrics\t2\ttelemetry\n")
TODAY = "2026-12-10"
BASELINE_HEADER = link_graph.BASELINE_HEADER + "\n"


class ParserTest(unittest.TestCase):
    def parse(self, name: str) -> dict[str, dict[str, set[str]]]:
        text = (FIXTURES / name).read_text(encoding="utf-8")
        return link_graph.parse_links(text)

    def test_multiline_call(self) -> None:
        self.assertEqual(self.parse("multiline.cmake"), {
            "nexigen_high": {
                "nexigen_core": {"PUBLIC"},
                "nexigen_low": {"PUBLIC"},
            }})

    def test_mixed_visibility(self) -> None:
        self.assertEqual(self.parse("mixed_visibility.cmake"), {
            "nexigen_high": {
                "nexigen_core": {"PUBLIC"},
                "nexigen_low": {"PRIVATE"},
                "nexigen_mid": {"INTERFACE"},
            }})

    def test_comments_are_ignored(self) -> None:
        self.assertEqual(self.parse("comments.cmake"), {
            "nexigen_high": {
                "nexigen_core": {"PUBLIC"},
                "nexigen_low": {"PRIVATE"},
            }})

    def test_if_branches_are_unioned(self) -> None:
        self.assertEqual(self.parse("if_branches.cmake"), {
            "nexigen_high": {
                "nexigen_com": {"PUBLIC"},
                "nexigen_core": {"PUBLIC"},
            }})

    def test_ignored_infrastructure_expression(self) -> None:
        self.assertEqual(self.parse("generator_expression.cmake"), {})

    def test_unreadable_nexigen_expression_fails(self) -> None:
        text = (FIXTURES / "unreadable_expression.cmake").read_text(encoding="utf-8")
        with self.assertRaises(link_graph.ParseError):
            link_graph.parse_links(text)

    def test_add_library_targets_are_collected(self) -> None:
        text = "add_library(nexigen_one INTERFACE)\nadd_library(nexigen_two STATIC a.cpp)\n"
        self.assertEqual(link_graph.declared_targets(text),
                         ["nexigen_one", "nexigen_two"])


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        for module in MODULES:
            (self.root / "include" / "nexigen" / module).mkdir(parents=True)
            (self.root / "src" / module).mkdir(parents=True)
        (self.root / "cmake").mkdir()
        (self.root / "cmake" / "layering.tsv").write_text(TABLE, encoding="utf-8")
        self.targets = [(f"nexigen_{module}", module, "primary")
                        for module in MODULES]
        self.link_calls: list[str] = []
        self.extra_cmake = ""
        self.baseline: list[str] = []
        self.skip_declaration: set[str] = set()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def add_target(self, target: str, module: str, role: str) -> None:
        self.targets.append((target, module, role))

    def add_link(self, call: str) -> None:
        self.link_calls.append(call)

    def run_gate(self) -> tuple[int, str]:
        header = link_graph.TARGETS_HEADER + "\n"
        rows = "".join(f"{target}\t{module}\t{role}\n"
                       for target, module, role in self.targets)
        (self.root / "cmake" / "link-targets.tsv").write_text(
            header + rows, encoding="utf-8")
        declarations = "".join(f"add_library({target} INTERFACE)\n"
                               for target, _module, role in self.targets
                               if role != "ignore" and target not in self.skip_declaration)
        (self.root / "CMakeLists.txt").write_text(
            declarations + self.extra_cmake + "\n".join(self.link_calls) + "\n",
            encoding="utf-8")
        baseline_path = self.root / "cmake" / "link-graph-baseline.tsv"
        baseline_path.write_text(BASELINE_HEADER + "".join(self.baseline),
                                 encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = link_graph.run(
                self.root, self.root / "CMakeLists.txt",
                self.root / "cmake" / "link-targets.tsv",
                self.root / "cmake" / "layering.tsv", baseline_path,
                link_graph._dt.date.fromisoformat(TODAY))
        return code, output.getvalue()

    def assert_fails(self, needle: str) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(needle, output)

    def assert_passes(self) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    # -- target table -------------------------------------------------------

    def test_unmapped_target_fails(self) -> None:
        self.extra_cmake = "add_library(nexigen_mystery INTERFACE)\n"
        self.assert_fails("'nexigen_mystery' has no row")

    def test_stale_row_fails(self) -> None:
        self.targets.append(("nexigen_gone", "low", "secondary"))
        self.skip_declaration.add("nexigen_gone")
        self.assert_fails("stale row 'nexigen_gone'")

    def test_unknown_module_in_row_fails(self) -> None:
        self.targets.append(("nexigen_extra", "mystery", "secondary"))
        self.extra_cmake = "add_library(nexigen_extra INTERFACE)\n"
        self.assert_fails("names unknown module 'mystery'")

    def test_secondary_targets_belong_to_their_module(self) -> None:
        self.add_target("nexigen_low_com", "low", "secondary")
        self.add_link("target_link_libraries(nexigen_low_com PUBLIC nexigen_core)")
        self.write("include/nexigen/low/a.hpp", "#pragma once\n#include <nexigen/core/b.hpp>\n")
        self.assert_passes()

    # -- include versus link ------------------------------------------------

    def test_header_include_without_link_fails(self) -> None:
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/low/b.hpp>\n")
        self.assert_fails("high -> low: include without link (hdr, 1 line(s))")

    def test_private_link_is_enough_for_a_source_include(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PRIVATE nexigen_low)")
        self.write("src/high/a.cpp", "#include <nexigen/low/b.hpp>\n")
        self.assert_passes()

    def test_private_link_is_not_enough_for_a_header_include(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PRIVATE nexigen_low)")
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/low/b.hpp>\n")
        self.assert_fails("high -> low: include without link (hdr, 1 line(s))")

    def test_link_through_another_module_adapter_does_not_count(self) -> None:
        self.add_target("nexigen_low_com", "low", "secondary")
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_low)")
        self.add_link("target_link_libraries(nexigen_low_com PUBLIC nexigen_mid)")
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/mid/b.hpp>\n")
        self.write("src/low/use.cpp", "#include <nexigen/mid/b.hpp>\n")
        self.assert_fails("high -> mid: include without link (hdr, 1 line(s))")

    def test_a_modules_own_adapter_counts_for_that_module(self) -> None:
        self.add_target("nexigen_high_com", "high", "secondary")
        self.add_link("target_link_libraries(nexigen_high_com PUBLIC nexigen_mid)")
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/mid/b.hpp>\n")
        self.assert_passes()

    def test_primary_to_primary_chain_counts(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_low)")
        self.add_link("target_link_libraries(nexigen_low PUBLIC nexigen_core)")
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/b.hpp>\n"
                   "#include <nexigen/core/c.hpp>\n")
        self.write("src/low/use.cpp", "#include <nexigen/core/c.hpp>\n")
        self.assert_passes()

    def test_source_include_uses_private_chain(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PRIVATE nexigen_low)")
        self.add_link("target_link_libraries(nexigen_low PRIVATE nexigen_core)")
        self.write("src/high/a.cpp",
                   "#include <nexigen/low/b.hpp>\n#include <nexigen/core/c.hpp>\n")
        self.write("src/low/use.cpp", "#include <nexigen/core/c.hpp>\n")
        self.assert_passes()

    # -- rank ---------------------------------------------------------------

    def test_upward_link_fails(self) -> None:
        self.add_link("target_link_libraries(nexigen_low PUBLIC nexigen_high)")
        self.assert_fails("nexigen_low -> nexigen_high: link against rank")

    def test_same_rank_link_fails(self) -> None:
        self.add_link("target_link_libraries(nexigen_low PUBLIC nexigen_mid)")
        self.assert_fails("nexigen_low -> nexigen_mid: link against rank")

    def test_third_party_links_are_ignored(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PUBLIC Threads::Threads "
                      "iceoryx2-cxx::static-lib-cxx)")
        self.assert_passes()

    # -- unused links -------------------------------------------------------

    def test_unused_link_is_reported(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_low)")
        self.assert_fails("high -> low: link without include")

    def test_used_link_is_not_reported(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_low)")
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/low/b.hpp>\n")
        self.assert_passes()

    # -- baseline -----------------------------------------------------------

    def _header_violation(self) -> None:
        self.write("include/nexigen/high/a.hpp", "#pragma once\n#include <nexigen/low/b.hpp>\n")

    def test_new_mismatch_is_not_covered(self) -> None:
        self._header_violation()
        self.assert_fails("not in the baseline")

    def test_baselined_mismatch_passes(self) -> None:
        self._header_violation()
        self.baseline = ["high\tlow\tinclude-without-link\thdr\t1\t2027-03-31"
                         "\taccepted at the gate introduction\n"]
        self.assert_passes()

    def test_grown_count_fails(self) -> None:
        self.write("include/nexigen/high/a.hpp",
                   "#pragma once\n#include <nexigen/low/b.hpp>\n#include <nexigen/low/c.hpp>\n")
        self.baseline = ["high\tlow\tinclude-without-link\thdr\t1\t2027-03-31"
                         "\taccepted at the gate introduction\n"]
        self.assert_fails("grew from 1 to 2")

    def test_dropped_count_fails(self) -> None:
        self._header_violation()
        self.baseline = ["high\tlow\tinclude-without-link\thdr\t2\t2027-03-31"
                         "\taccepted at the gate introduction\n"]
        self.assert_fails("dropped from 2 to 1")

    def test_fixed_mismatch_leaves_a_stale_row(self) -> None:
        self.baseline = ["high\tlow\tinclude-without-link\thdr\t1\t2027-03-31"
                         "\taccepted at the gate introduction\n"]
        self.assert_fails("stale row")

    def test_expired_row_fails(self) -> None:
        self._header_violation()
        self.baseline = ["high\tlow\tinclude-without-link\thdr\t1\t2020-01-01"
                         "\texpired\n"]
        self.assert_fails("row expired on 2020-01-01")

    def test_baselined_unused_link_passes(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_low)")
        self.baseline = ["high\tlow\tlink-without-include\t-\t1\t2027-03-31"
                         "\taccepted at the gate introduction\n"]
        self.assert_passes()


class OwnershipTest(GateTest):
    """Header ownership (spec quality/target-ownership)."""

    def own(self, target: str, rel: str, scope: str = "PUBLIC") -> None:
        self.extra_cmake += (
            f"target_sources({target} {scope} FILE_SET HEADERS "
            f"BASE_DIRS include FILES {rel})\n")

    def write_owned(self, rel: str, text: str,
                    target: str = "nexigen_high", scope: str = "PUBLIC") -> None:
        self.write(rel, text)
        self.own(target, rel, scope)

    def test_unowned_header_fails(self) -> None:
        self.write_owned("include/nexigen/high/ok.hpp", "#pragma once\n")
        self.write("include/nexigen/high/lost.hpp", "#pragma once\n")
        self.assert_fails("ownership: include/nexigen/high/lost.hpp: "
                          "not owned by any target")

    def test_doubly_owned_header_fails(self) -> None:
        self.add_target("nexigen_high_com", "high", "secondary")
        self.write_owned("include/nexigen/high/a.hpp", "#pragma once\n")
        self.own("nexigen_high_com", "include/nexigen/high/a.hpp")
        self.assert_fails("ownership: include/nexigen/high/a.hpp: owned twice "
                          "by nexigen_high and nexigen_high_com")

    def test_wrong_module_fails(self) -> None:
        self.write_owned("include/nexigen/high/a.hpp", "#pragma once\n",
                         target="nexigen_metrics")
        self.assert_fails("ownership: include/nexigen/high/a.hpp: header "
                          "module 'high' is owned by target 'nexigen_metrics'")

    def test_expression_in_files_fails_loudly(self) -> None:
        self.extra_cmake += (
            'target_sources(nexigen_high PUBLIC FILE_SET HEADERS '
            'BASE_DIRS include FILES "${NEXIGEN_HEADERS}/a.hpp")\n')
        self.assert_fails("is inside a variable or generator expression")

    def test_public_header_uses_propagating_links(self) -> None:
        self.add_link("target_link_libraries(nexigen_high PRIVATE nexigen_low)")
        self.write_owned("include/nexigen/high/a.hpp",
                         "#pragma once\n#include <nexigen/low/b.hpp>\n")
        self.assert_fails("include without link (hdr, 1 line(s); "
                          "owner nexigen_high)")

    def test_sibling_adapter_does_not_satisfy_a_primary_header(self) -> None:
        self.add_target("nexigen_high_com", "high", "secondary")
        self.add_link("target_link_libraries(nexigen_high_com PUBLIC nexigen_mid)")
        self.write_owned("include/nexigen/high/a.hpp",
                         "#pragma once\n#include <nexigen/mid/b.hpp>\n")
        self.assert_fails("include without link (hdr, 1 line(s); "
                          "owner nexigen_high)")

    def test_adapter_header_is_satisfied_by_its_own_links(self) -> None:
        self.add_target("nexigen_high_com", "high", "secondary")
        self.add_link("target_link_libraries(nexigen_high_com PUBLIC nexigen_mid)")
        self.write_owned("include/nexigen/high/a.hpp",
                         "#pragma once\n#include <nexigen/mid/b.hpp>\n",
                         target="nexigen_high_com")
        self.assert_passes()

    def test_adapter_headers_are_owned_by_their_adapter_target(self) -> None:
        """The adapter headers belong to their `*_com` target, not the
        primary one (spec: Adapter headers are owned by their adapter target).
        """
        targets, errors = link_graph.parse_targets(
            (REPO_ROOT / "cmake" / "link-targets.tsv").read_text(encoding="utf-8"))
        self.assertEqual(errors, [])
        cmake_files = [REPO_ROOT / "CMakeLists.txt"]
        cmake_files.extend(sorted((REPO_ROOT / "src").rglob("CMakeLists.txt")))
        ownership_file = REPO_ROOT / "header-ownership.cmake"
        if ownership_file.is_file():
            cmake_files.append(ownership_file)
        owner, errors = link_graph.collect_ownership(
            REPO_ROOT, cmake_files, targets)
        self.assertEqual(errors, [])
        expected = {
            "include/nexigen/logging/iceoryx2_logger.hpp": "nexigen_logging_com",
            "include/nexigen/metrics/iceoryx2_metric_sink.hpp": "nexigen_metrics_com",
            "include/nexigen/tracing/iceoryx2_trace_sink.hpp": "nexigen_tracing_com",
            "include/nexigen/hw/can/com/can_publisher.hpp": "nexigen_hw_can_com",
        }
        for header, target in expected.items():
            self.assertEqual(owner[header][0], target, header)

    # -- same-module sub-area targets (change decompose-exec) ---------------

    def _high_subareas(self) -> None:
        self.add_target("nexigen_high_manifest", "high", "secondary")
        self.add_target("nexigen_high_supervision", "high", "secondary")

    def test_same_module_downward_include_passes(self) -> None:
        self._high_subareas()
        self.add_link("target_link_libraries(nexigen_high_supervision PUBLIC "
                      "nexigen_high_manifest)")
        self.write_owned("include/nexigen/high/manifest.hpp", "#pragma once\n",
                         target="nexigen_high_manifest")
        self.write_owned("include/nexigen/high/supervision.hpp",
                         "#pragma once\n#include <nexigen/high/manifest.hpp>\n",
                         target="nexigen_high_supervision")
        self.assert_passes()

    def test_same_module_upward_include_fails(self) -> None:
        self._high_subareas()
        self.add_link("target_link_libraries(nexigen_high_supervision PUBLIC "
                      "nexigen_high_manifest)")
        self.write_owned("include/nexigen/high/supervision.hpp", "#pragma once\n",
                         target="nexigen_high_supervision")
        self.write_owned("include/nexigen/high/manifest.hpp",
                         "#pragma once\n#include <nexigen/high/supervision.hpp>\n",
                         target="nexigen_high_manifest")
        self.assert_fails("include without link (hdr, 1 line(s); "
                          "owner nexigen_high_manifest)")

    def test_umbrella_reaches_subarea_dependencies(self) -> None:
        self._high_subareas()
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_high_manifest)")
        self.add_link("target_link_libraries(nexigen_high PUBLIC nexigen_high_supervision)")
        self.add_link("target_link_libraries(nexigen_high_manifest PUBLIC nexigen_low)")
        self.write_owned("include/nexigen/low/value.hpp", "#pragma once\n",
                         target="nexigen_low")
        self.write_owned("include/nexigen/high/umbrella.hpp",
                         "#pragma once\n#include <nexigen/low/value.hpp>\n",
                         target="nexigen_high")
        self.assert_passes()

    def test_same_module_target_cycle_fails(self) -> None:
        self._high_subareas()
        self.add_link("target_link_libraries(nexigen_high_manifest PUBLIC "
                      "nexigen_high_supervision)")
        self.add_link("target_link_libraries(nexigen_high_supervision PUBLIC "
                      "nexigen_high_manifest)")
        self.assert_fails("same-module target cycle")

    def test_source_include_still_uses_the_modules_links(self) -> None:
        self.add_target("nexigen_high_com", "high", "secondary")
        self.add_link("target_link_libraries(nexigen_high_com PUBLIC nexigen_mid)")
        self.write_owned("include/nexigen/high/a.hpp", "#pragma once\n")
        self.write("src/high/a.cpp", "#include <nexigen/mid/b.hpp>\n")
        self.assert_passes()


class RepositoryGateTest(unittest.TestCase):
    # @scenario wire/can-vocabulary#Link graph agrees with includes
    # @scenario wire/schema-layout#Link graph agrees with the new includes
    def test_link_graph_matches_wire_consumers(self) -> None:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = link_graph.run(
                REPO_ROOT,
                REPO_ROOT / "CMakeLists.txt",
                REPO_ROOT / "cmake" / "link-targets.tsv",
                REPO_ROOT / "cmake" / "layering.tsv",
                REPO_ROOT / "cmake" / "link-graph-baseline.tsv",
                link_graph._dt.date(2026, 12, 28),
            )
        self.assertEqual(code, 0, output.getvalue())
        baseline = (REPO_ROOT / "cmake" / "link-graph-baseline.tsv").read_text(
            encoding="utf-8")
        self.assertEqual(
            [line for line in baseline.splitlines()
             if line.strip() and not line.startswith("#")], [])
        cmake_files = [REPO_ROOT / "CMakeLists.txt"]
        cmake_files.extend(sorted((REPO_ROOT / "src").rglob("CMakeLists.txt")))
        ownership_file = REPO_ROOT / "header-ownership.cmake"
        if ownership_file.is_file():
            cmake_files.append(ownership_file)
        links: dict[str, dict[str, set[str]]] = {}
        for path in cmake_files:
            for target, dependencies in link_graph.parse_links(
                    path.read_text(encoding="utf-8")).items():
                merged = links.setdefault(target, {})
                for dependency, visibilities in dependencies.items():
                    merged.setdefault(dependency, set()).update(visibilities)
        self.assertIn("nexigen_wire", links.get("nexigen_recorder", {}))
        self.assertIn("nexigen_wire", links.get("nexigen_synchro", {}))
        self.assertNotIn("nexigen_recorder", links.get("nexigen_hw_can_com", {}))

    # @scenario wire/can-vocabulary#Every consumer ranks above wire
    # @scenario wire/schema-layout#Wire remains core-only
    def test_wire_and_schema_contracts_are_core_only(self) -> None:
        import subprocess
        import sys

        for script in ("cmake/check_layering.py", "cmake/check_link_graph.py"):
            result = subprocess.run(
                [sys.executable, str(REPO_ROOT / script), "--root", str(REPO_ROOT)],
                capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        wire_headers = sorted((REPO_ROOT / "include" / "nexigen" / "wire").rglob("*.hpp"))
        self.assertTrue(wire_headers)
        for header in wire_headers:
            for line in header.read_text(encoding="utf-8").splitlines():
                stripped = line.strip()
                if not stripped.startswith("#include <nexigen/"):
                    continue
                self.assertTrue(
                    stripped.startswith("#include <nexigen/core/") or
                    stripped.startswith("#include <nexigen/wire/"),
                    f"{header}: {stripped}")
        ranks = {}
        for line in (REPO_ROOT / "cmake" / "layering.tsv").read_text(
                encoding="utf-8").splitlines():
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            ranks[cells[0]] = int(cells[1])
        self.assertEqual(ranks["wire"], 1)
        self.assertEqual(ranks["canopen"], 4)
        for consumer in ("canopen", "hw", "synchro"):
            self.assertGreater(ranks[consumer], ranks["wire"])


if __name__ == "__main__":
    unittest.main()
