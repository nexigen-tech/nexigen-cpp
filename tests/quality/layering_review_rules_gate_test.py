#!/usr/bin/env python3
"""Scenario tests for cmake/check_layering_review_rules.py (spec quality/module-layering)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_layering_review_rules",
    REPO_ROOT / "cmake" / "check_layering_review_rules.py")
review = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(review)

TABLE = (
    "# module\trank\tnote\n"
    "core\t0\tvocabulary\n"
    "demo\t1\tfixture module\n"
    "exec\t2\texecution\n"
)
CLEAN_HEADER = (
    "#pragma once\n"
    "namespace nexigen::demo {\n"
    "namespace detail {\n"
    "struct Impl {};\n"
    "}\n"
    "}\n"
)


class GateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.layering = self.root / "cmake" / "layering.tsv"
        self.write("cmake/layering.tsv", TABLE)
        for daemon in review.DAEMON_MODULES:
            (self.root / "tools" / daemon).mkdir(parents=True)
        for module in ("demo", "exec"):
            (self.root / "include" / "nexigen" / module).mkdir(parents=True)
            (self.root / "src" / module).mkdir(parents=True)
        self.write("include/nexigen/demo/thing.hpp", CLEAN_HEADER)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, rel: str, text: str) -> Path:
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path

    def remove(self, rel: str) -> None:
        (self.root / rel).unlink()

    def run_gate(self, layering: Path | None = None) -> tuple[int, str, str]:
        out = io.StringIO()
        err = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = review.run(self.root, layering or self.layering)
        return code, out.getvalue(), err.getvalue()

    def test_clean_tree_passes(self) -> None:
        code, out, err = self.run_gate()
        # @scenario quality/module-layering#Clean tree passes the reviewed-rules gate
        self.assertEqual(code, 0, out + err)
        self.assertEqual(out.strip(),
                         "layering-review-rules: ok (1 file(s), 3 rule(s) checked)")

    def test_library_entry_point_fails(self) -> None:
        self.write("include/nexigen/demo/thing.hpp",
                   "#pragma once\nint main() { return 0; }\n")
        code, out, _ = self.run_gate()
        # @scenario quality/module-layering#Library entry point fails
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/thing.hpp:2: rule 2.5: library code defines an entry point",
            out)

        self.write("include/nexigen/demo/thing.hpp", CLEAN_HEADER)
        self.write("src/demo/thing.cpp", "int main(int argc, char**) { return argc; }\n")
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "src/demo/thing.cpp:1: rule 2.5: library code defines an entry point", out)

        self.remove("src/demo/thing.cpp")
        self.write("src/demo/main.cpp", "int helper() { return 0; }\n")
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "src/demo/main.cpp:1: rule 2.5: library code defines an entry point", out)

        self.remove("src/demo/main.cpp")
        self.write("include/nexigen/demo/main.cc", "int helper() { return 0; }\n")
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/main.cc:1: rule 2.5: library code defines an entry point",
            out)

    def test_sibling_daemon_name_fails(self) -> None:
        self.write("include/nexigen/demo/thing.hpp",
                   '#pragma once\nconstexpr const char* k = "nexigen-chronod";\n')
        code, out, _ = self.run_gate()
        # @scenario quality/module-layering#Sibling daemon name fails
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/thing.hpp:2: rule 2.8: module demo names sibling "
            "daemon nexigen-chronod", out)

        self.write("include/nexigen/demo/thing.hpp", CLEAN_HEADER)
        self.write("src/demo/thing.cpp", 'const char* k = "nexigen-exec";\n')
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "src/demo/thing.cpp:1: rule 2.8: module demo names sibling daemon nexigen-exec",
            out)

    def test_bare_top_level_detail_namespace_fails(self) -> None:
        self.write("include/nexigen/demo/thing.hpp", "namespace detail {\n}\n")
        code, out, _ = self.run_gate()
        # @scenario quality/module-layering#Bare top-level detail namespace fails
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/thing.hpp:1: rule 3.4: bare top-level namespace detail",
            out)

        self.write("include/nexigen/demo/thing.hpp", "namespace nexigen::detail {\n}\n")
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/thing.hpp:1: rule 3.4: bare top-level namespace detail",
            out)

        self.write("include/nexigen/demo/thing.hpp",
                   "namespace other::namespace_detail {\nnamespace detail {\n}\n}\n")
        code, out, _ = self.run_gate()
        self.assertEqual(code, 1, out)
        self.assertIn(
            "include/nexigen/demo/thing.hpp:2: rule 3.4: bare top-level namespace detail",
            out)

    def test_own_daemon_and_masking_pass(self) -> None:
        self.write("include/nexigen/exec/thing.hpp",
                   '#pragma once\nconstexpr const char* k = "nexigen-exec";\n')
        self.write("include/nexigen/demo/thing.hpp",
                   "#pragma once\n"
                   "// int main( namespace detail nexigen-chronod\n"
                   'constexpr const char* k = "int main( namespace detail";\n')
        code, out, err = self.run_gate()
        self.assertEqual(code, 0, out + err)
        self.assertIn("layering-review-rules: ok", out)

    def test_module_nested_detail_passes(self) -> None:
        self.write("include/nexigen/demo/thing.hpp",
                   "namespace nexigen::demo {\nnamespace detail {\n}\n}\n")
        code, out, err = self.run_gate()
        self.assertEqual(code, 0, out + err)
        self.write("include/nexigen/demo/thing.hpp",
                   "namespace nexigen::demo::detail {\n}\n")
        code, out, err = self.run_gate()
        self.assertEqual(code, 0, out + err)
        self.write("include/nexigen/demo/thing.hpp",
                   "namespace nexigen::demo::nested {\nnamespace detail {\n}\n}\n")
        code, out, err = self.run_gate()
        self.assertEqual(code, 0, out + err)

    def test_aliases_and_forward_declarations_are_ignored(self) -> None:
        self.write("include/nexigen/demo/thing.hpp",
                   "namespace detail = nexigen::demo::detail;\n"
                   "namespace detail;\n")
        code, out, err = self.run_gate()
        self.assertEqual(code, 0, out + err)

    def test_unknown_daemon_directory_fails_closed(self) -> None:
        (self.root / "tools" / "nexigen-unknown").mkdir()
        code, _, err = self.run_gate()
        self.assertEqual(code, 2, err)
        self.assertIn("unknown daemon directory tools/nexigen-unknown", err)

    def test_stale_daemon_map_entry_fails_closed(self) -> None:
        (self.root / "tools" / "nexigen-sm").rmdir()
        code, _, err = self.run_gate()
        self.assertEqual(code, 2, err)
        self.assertIn("stale DAEMON_MODULES entry nexigen-sm", err)

    def test_missing_layering_file_exits_2(self) -> None:
        code, _, err = self.run_gate(self.root / "cmake" / "missing.tsv")
        self.assertEqual(code, 2, err)
        self.assertIn("layering table not found", err)

    def test_malformed_layering_table_exits_2(self) -> None:
        self.write("cmake/layering.tsv", "# module\trank\tnote\nbroken\n")
        code, _, err = self.run_gate()
        self.assertEqual(code, 2, err)
        self.assertIn("expected 3 tab-separated fields", err)


if __name__ == "__main__":
    unittest.main()
