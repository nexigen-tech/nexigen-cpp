#!/usr/bin/env python3
"""Scenario tests for cmake/check_detail_privacy.py (spec quality/detail-privacy)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_detail_privacy", REPO_ROOT / "cmake" / "check_detail_privacy.py")
detail_privacy = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(detail_privacy)

BASELINE_HEADER = detail_privacy.BASELINE_HEADER + "\n"
TODAY = "2026-12-11"


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        for module in ("metrics", "hw", "other"):
            (self.root / "include" / "nexigen" / module).mkdir(parents=True)
        (self.root / "cmake").mkdir()
        self.baseline: list[str] = []

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def run_gate(self, report: bool = False, ceiling: int | None = None,
                 public_headers: set[str] | None = None) -> tuple[int, str]:
        baseline_path = self.root / "cmake" / "detail-api-baseline.tsv"
        if ceiling is None:
            ceiling = len(self.baseline)
        baseline_path.write_text(
            BASELINE_HEADER + f"# ceiling\t{ceiling}\n" + "".join(self.baseline),
            encoding="utf-8")
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = detail_privacy.run(self.root, baseline_path,
                                      detail_privacy._dt.date.fromisoformat(TODAY),
                                      report, public_headers)
        return code, output.getvalue()

    def assert_fails(self, needle: str) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn(needle, output)

    def assert_passes(self) -> None:
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def write_baseline_text(self, text: str) -> Path:
        baseline_path = self.root / "cmake" / "detail-api-baseline.tsv"
        baseline_path.write_text(text, encoding="utf-8")
        return baseline_path

    # Requirement: a public header does not include its module's detail headers.

    # @scenario quality/detail-privacy#A public header including own detail fails
    def test_public_header_including_own_detail_fails(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.assert_fails("include/nexigen/metrics/meter.hpp:2: "
                          "include/nexigen/metrics/meter.hpp -> "
                          "nexigen/metrics/detail/layout.hpp")

    # @scenario quality/detail-privacy#A detail header may use its module's detail
    def test_detail_header_may_use_its_module_detail(self) -> None:
        self.write("include/nexigen/metrics/detail/layout.hpp", "#pragma once\n")
        self.write("include/nexigen/metrics/detail/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.assert_passes()

    def test_another_module_detail_is_not_this_gate(self) -> None:
        self.write("include/nexigen/other/detail/private.hpp", "#pragma once\n")
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/other/detail/private.hpp>\n")
        self.assert_passes()

    def test_nested_detail_directory_is_private(self) -> None:
        self.write("include/nexigen/hw/can/detail/ring.hpp", "#pragma once\n")
        self.write("include/nexigen/hw/can/publisher.hpp",
                   "#pragma once\n#include <nexigen/hw/can/detail/ring.hpp>\n")
        self.assert_fails("nexigen/hw/can/detail/ring.hpp")

    def test_relative_include_is_resolved(self) -> None:
        self.write("include/nexigen/metrics/detail/layout.hpp", "#pragma once\n")
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include \"detail/layout.hpp\"\n")
        self.assert_fails("include/nexigen/metrics/meter.hpp -> "
                          "nexigen/metrics/detail/layout.hpp")

    def test_public_header_including_public_header_passes(self) -> None:
        self.write("include/nexigen/metrics/layout.hpp", "#pragma once\n")
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/layout.hpp>\n")
        self.assert_passes()

    # Requirement: the baseline is dated and shrink-only.

    # @scenario quality/detail-privacy#A new include fails
    def test_new_include_fails(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.assert_fails("not in the baseline")

    def test_baselined_violation_passes(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        self.assert_passes()

    def test_baseline_does_not_cover_a_second_include(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n"
                   "#include <nexigen/metrics/detail/probes.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        self.assert_fails("nexigen/metrics/detail/probes.hpp (not in the baseline)")

    # @scenario quality/detail-privacy#A fixed include leaves a stale row
    def test_fixed_include_leaves_a_stale_row(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp", "#pragma once\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        self.assert_fails("stale row")

    # @scenario quality/detail-privacy#An expired row fails
    def test_expired_row_fails(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2020-01-01\texpired\n"]
        self.assert_fails("row expired on 2020-01-01")

    def test_duplicate_row_fails(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        row = ("include/nexigen/metrics/meter.hpp\t"
               "nexigen/metrics/detail/layout.hpp\t2027-03-31\tlisted twice\n")
        self.baseline = [row, row]
        self.assert_fails("duplicate row")

    def test_missing_baseline_is_a_read_error(self) -> None:
        baseline_path = self.root / "cmake" / "absent.tsv"
        error = io.StringIO()
        with contextlib.redirect_stderr(error):
            code = detail_privacy.run(self.root, baseline_path,
                                      detail_privacy._dt.date.fromisoformat(TODAY),
                                      False)
        self.assertEqual(code, 2)
        self.assertIn("baseline not found", error.getvalue())

    def test_report_lists_each_pair(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        code, output = self.run_gate(report=True)
        self.assertEqual(code, 0, output)
        self.assertIn("include/nexigen/metrics/meter.hpp -> "
                      "nexigen/metrics/detail/layout.hpp", output)
        self.assertIn("1 of 1 baseline row(s), 1 public header(s)", output)


    def test_ceiling_rejects_an_added_row(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        code, output = self.run_gate(ceiling=0)
        self.assertEqual(code, 1, output)
        self.assertIn("exceed the committed ceiling 0", output)
        self.assertIn("delete rows, do not add them", output)

    def test_ceiling_above_the_rows_passes(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.baseline = ["include/nexigen/metrics/meter.hpp\t"
                         "nexigen/metrics/detail/layout.hpp\t2027-03-31\t"
                         "meter layout member\n"]
        code, output = self.run_gate(ceiling=2)
        self.assertEqual(code, 0, output)

    def test_ceiling_is_required(self) -> None:
        baseline_path = self.write_baseline_text(BASELINE_HEADER)
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = detail_privacy.run(self.root, baseline_path,
                                      detail_privacy._dt.date.fromisoformat(TODAY),
                                      False)
        self.assertEqual(code, 1, output.getvalue())
        self.assertIn("missing the '# ceiling", output.getvalue())

    def test_ownership_map_restricts_scanning(self) -> None:
        self.write("include/nexigen/metrics/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        self.write("include/nexigen/metrics/gauge.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        violations, errors = detail_privacy.scan(
            self.root, {"include/nexigen/metrics/meter.hpp"})
        self.assertEqual(errors, [])
        self.assertEqual([violation.file for violation in violations],
                         ["include/nexigen/metrics/meter.hpp"])
        all_violations, _ = detail_privacy.scan(self.root)
        self.assertEqual(len(all_violations), 2)

    def test_ownership_map_ignores_non_public_headers(self) -> None:
        self.write("include/nexigen/metrics/detail/layout.hpp", "#pragma once\n")
        self.write("include/nexigen/metrics/detail/meter.hpp",
                   "#pragma once\n#include <nexigen/metrics/detail/layout.hpp>\n")
        violations, errors = detail_privacy.scan(
            self.root, {"include/nexigen/metrics/detail/meter.hpp"})
        self.assertEqual(errors, [])
        self.assertEqual(violations, [])


if __name__ == "__main__":
    unittest.main()
