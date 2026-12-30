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

    def set_baseline(self, rows: list[tuple[str, str, str, str]],
                     ceiling: int | None = 0) -> None:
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
        self.assertIn("[com/service_naming.hpp:2]", output)

    # @scenario com/compiled-units#A transport header is not reported
    def test_transport_header_is_now_vocabulary_and_not_reported(self) -> None:
        self.write("include/nexigen/com/subscriber.hpp",
                   "#pragma once\n#include <nexigen/com/service_name.hpp>\n")
        self.write("include/nexigen/com/service_name.hpp", "#pragma once\n")
        self.set_groups([("com/subscriber.hpp", "vocabulary"),
                         ("com/service_name.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("com-dependencies: ok (2 header(s): 2 vocabulary, 0 transport)", output)
        self.assertIn("installed headers check ok (2 header(s))", output)

    def test_transport_group_row_fails_closed(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n")
        self.set_groups([("com/a.hpp", "transport")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("group 'transport' is retired", output)

    def test_vocabulary_through_project_header_fails_with_chain(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("nexigen/com/a.hpp -> nexigen/com/b.hpp -> nlohmann/json.hpp", output)
        self.assertIn("[com/b.hpp:2]", output)

    def test_baselined_json_origin_allows_derived_header(self) -> None:
        self.write("include/nexigen/com/a.hpp", "#pragma once\n#include <nexigen/com/b.hpp>\n")
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/a.hpp", "vocabulary"), ("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")],
                          ceiling=1)
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("ceiling must be 0", output)

    def test_zero_ceiling_blocks_baseline_rows(self) -> None:
        self.write("include/nexigen/com/b.hpp", "#pragma once\n#include <nlohmann/json.hpp>\n")
        self.set_groups([("com/b.hpp", "vocabulary")])
        self.set_baseline([("com/b.hpp", "nlohmann/json.hpp", "2027-03-31", "migration")])
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("1 row(s) exceed the ceiling of 0", output)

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

    def test_non_comment_token_and_namespace_report_file_and_line(self) -> None:
        self.set_groups([])
        self.write("include/nexigen/logging/bad.hpp",
                   "#pragma once\nnamespace iox2 {\nstruct X {};\n}\n"
                   "inline void f() { iox2::X x; (void)x; }\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("logging/bad.hpp:2: forbidden namespace iox2 block", output)
        self.assertIn("logging/bad.hpp:5: forbidden iox2 token", output)

    def test_comments_mentioning_iox2_do_not_fail(self) -> None:
        self.write("include/nexigen/com/a.hpp",
                   "#pragma once\n// never names iox2::CallbackProgression\n"
                   "/* iox2_block */\ninline int value() { return 1; }\n")
        self.set_groups([("com/a.hpp", "vocabulary")])
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    def test_any_installed_header_transitively_reaching_iox2_fails(self) -> None:
        self.set_groups([])
        self.write("include/nexigen/core/a.hpp", "#pragma once\n#include <nexigen/core/b.hpp>\n")
        self.write("include/nexigen/core/b.hpp",
                   "#pragma once\n#include <iox2/other.hpp>\n")
        code, output = self.run_gate()
        self.assertEqual(code, 1, output)
        self.assertIn("core/b.hpp:2: installed header reaches iox2/other.hpp via "
                      "nexigen/core/a.hpp -> nexigen/core/b.hpp -> iox2/other.hpp "
                      "(from core/a.hpp)", output)


if __name__ == "__main__":
    unittest.main()
