#!/usr/bin/env python3
"""Scenario tests for cmake/check_com_dependencies.py (spec com/compiled-units)."""

from __future__ import annotations

import contextlib
import datetime as _dt
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_com_dependencies", REPO_ROOT / "cmake" / "check_com_dependencies.py")
com_deps = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(com_deps)

GROUPS_HEADER = "# header\tgroup\n"
BASELINE_HEADER = "# header\tinclude\tdeadline\treason\n"
TODAY = _dt.date(2026, 12, 12)


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "include" / "nexigen" / "com").mkdir(parents=True)
        (self.root / "cmake").mkdir()
        self.groups = self.root / "cmake" / "com-groups.tsv"
        self.baseline = self.root / "cmake" / "com-vocabulary-baseline.tsv"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> None:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def set_groups(self, rows: list[tuple[str, str]]) -> None:
        self.write("cmake/com-groups.tsv",
                   GROUPS_HEADER + "".join(f"{header}\t{group}\n" for header, group in rows))

    def set_baseline(self, rows: list[tuple[str, str, str, str]], ceiling: int | None = None) -> None:
        text = BASELINE_HEADER
        if ceiling is not None:
            text += f"# ceiling\t{ceiling}\n"
        text += "".join("\t".join(row) + "\n" for row in rows)
        self.write("cmake/com-vocabulary-baseline.tsv", text)

    def run_gate(self) -> tuple[int, str]:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = com_deps.run(self.root, self.groups, self.baseline, TODAY)
        return code, output.getvalue()

    # @scenario com/compiled-units#An unlisted header fails
    def test_unlisted_header_fails(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/a.hpp: no group row", output)

    # @scenario com/compiled-units#A vocabulary header that includes the transport fails
    def test_vocabulary_header_including_transport_fails_with_chain(self) -> None:
        self.write("include/nexigen/com/service_naming.hpp",
                   "#pragma once\n#include <iox2/iceoryx2.hpp>\n")
        self.set_groups([("com/service_naming.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/service_naming.hpp: vocabulary header reaches iox2/iceoryx2.hpp via "
                      "nexigen/com/service_naming.hpp -> iox2/iceoryx2.hpp", output)

    # @scenario com/compiled-units#A transport header is not reported
    def test_transport_header_including_transport_passes(self) -> None:
        self.write("include/nexigen/com/publisher.hpp",
                   "#pragma once\n#include <iox2/iceoryx2.hpp>\n")
        self.set_groups([("com/publisher.hpp", "transport")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("com-dependencies: ok (1 header(s)", output)

    def test_vocabulary_through_project_header_fails_with_chain(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("nexigen/com/a.hpp -> nexigen/com/b.hpp -> nlohmann/json.hpp", output)

    def test_baselined_origin_allows_derived_header(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_deleted_baseline_row_restores_failure(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        self.set_baseline([])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("(no baseline row for the direct includer)", output)

    def test_new_include_fails_despite_baseline(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp",
                   "#pragma once\n#include <nlohmann/json.hpp>\n#include <iox2/iceoryx2.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("iox2/iceoryx2.hpp", output)

    def test_stale_baseline_fails(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("stale entry, com/b.hpp no longer includes nlohmann/json.hpp", output)

    def test_expired_baseline_fails(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2026-01-01", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("expired on 2026-01-01", output)

    def test_baseline_ceiling_exceeded_fails(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")],
                          ceiling=0)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("1 row(s) exceed the ceiling of 0", output)

    def test_baseline_row_for_transport_header_fails(self) -> None:
        self.write("include/nexigen/com/t.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/t.hpp", "transport")])
        self.set_baseline([("com/t.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com-baseline: com/t.hpp is not a vocabulary header", output)

    def test_chain_through_transport_is_never_allowed(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/t.hpp>\n")
        self.write("include/nexigen/com/t.hpp",
                   "#pragma once\n#include <iox2/iceoryx2.hpp>\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary"),
                         ("com/t.hpp", "transport")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("(the chain ends at a transport or non-com header)", output)

    def test_missing_listed_header_fails(self) -> None:
        self.set_groups([("com/gone.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("com/gone.hpp: listed in com-groups.tsv but not found", output)

    def test_unknown_group_fails(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([("com/a.hpp", "widget")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("unknown group 'widget'", output)


if __name__ == "__main__":
    unittest.main()
