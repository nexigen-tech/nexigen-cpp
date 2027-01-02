#!/usr/bin/env python3
"""Scenario tests for cmake/check_tidy.py (spec quality/tidy-baseline).

No compiler, build tree or real analyzer is needed: a stub `clang-tidy` reports
the pinned (or a deliberately wrong) version and emits diagnostics from a
control file, so the version gate, the counted rows, the shrink-only matching,
the write mode and the PCH substitution are exercised end to end through
`check_tidy.run()`.
"""

from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import os
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location(
    "check_tidy", REPO_ROOT / "cmake" / "check_tidy.py")
tidy = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tidy)

PINNED = "LLVM version 19.1.0"
WRONG = "Ubuntu LLVM version 21.1.8"
STUB = '''#!/usr/bin/env python3
import os
import sys

log = os.environ.get("TIDY_STUB_LOG")
if log:
    with open(log, "a", encoding="utf-8") as stream:
        stream.write(" ".join(sys.argv[1:]) + "\\n")
if sys.argv[1:2] == ["--version"]:
    print(os.environ.get("TIDY_STUB_VERSION", "LLVM version 19.1.0"))
    raise SystemExit(0)
emit = os.environ.get("TIDY_STUB_EMIT")
if emit and os.path.exists(emit):
    source = sys.argv[-1]
    with open(emit, encoding="utf-8") as stream:
        for row in stream:
            if not row.strip():
                continue
            line, check = row.rstrip("\\n").split("\\t")
            print(f"{source}:{line}:1: error: stub finding [{check},-warnings-as-errors]")
raise SystemExit(0)
'''

CHECK = "bugprone-use-after-move"
TABLE_HEADER = "# path\tcheck\tcount\tdeadline\treason\n"


class TidyGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name).resolve()
        self.build = self.root / "build"
        self.build.mkdir()
        self.source = self.root / "src" / "a.cpp"
        self.source.parent.mkdir(parents=True)
        self.source.write_text("int main() { return 0; }\n", encoding="utf-8")
        self.stub = self.root / "stub-clang-tidy"
        self.stub.write_text(STUB, encoding="utf-8")
        self.stub.chmod(0o755)
        self.toolchain = self.root / "tidy-toolchain.txt"
        self.toolchain.write_text(
            "# package\tversion\texpected_version_string\n"
            "clang-tidy\t19.1.0.1\tLLVM version 19.1.0\n", encoding="utf-8")
        self.baseline = self.root / "tidy-baseline.tsv"
        self.log = self.root / "stub.log"
        self.emit = self.root / "emit.tsv"
        self.emit.write_text("", encoding="utf-8")
        os.environ["TIDY_STUB_LOG"] = str(self.log)
        os.environ["TIDY_STUB_EMIT"] = str(self.emit)
        os.environ["TIDY_STUB_VERSION"] = PINNED
        self.write_database()

    def tearDown(self) -> None:
        for key in ("TIDY_STUB_LOG", "TIDY_STUB_EMIT", "TIDY_STUB_VERSION"):
            os.environ.pop(key, None)
        self._tmp.cleanup()

    def write_database(self, pch: bool = False) -> None:
        command = f"clang++ -std=c++23 -c {self.source}"
        if pch:
            command = (f"clang++ -std=c++23 -Xclang -include-pch -Xclang "
                       f"{self.root}/p.pch -Xclang -include -Xclang "
                       f"{self.root}/cmake_pch.hxx -c {self.source}")
        (self.build / "compile_commands.json").write_text(json.dumps([
            {"directory": str(self.root), "file": str(self.source),
             "command": command}]), encoding="utf-8")

    def write_baseline(self, rows: list[tuple[str, str, int, str]]) -> None:
        lines = [TABLE_HEADER.rstrip("\n")]
        for path, check, count, deadline in rows:
            lines.append("\t".join((path, check, str(count), deadline,
                                    tidy.family_reason(check))))
        self.baseline.write_text("\n".join(lines) + "\n", encoding="utf-8")

    def run_gate(self, write: bool = False) -> tuple[int, str]:
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = tidy.run(self.root, self.build, self.baseline, self.toolchain,
                            "all", 1, str(self.stub), write)
        return code, output.getvalue()

    def analysis_calls(self) -> list[str]:
        if not self.log.exists():
            return []
        return [line for line in self.log.read_text(encoding="utf-8").splitlines()
                if "--version" not in line]

    # --- Requirement: the analyzer version is pinned and enforced ----------

    # @scenario quality/tidy-baseline#A different analyzer fails before analysis
    def test_wrong_analyzer_fails_before_analysis(self) -> None:
        os.environ["TIDY_STUB_VERSION"] = WRONG
        self.write_baseline([("src/a.cpp", CHECK, 1, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("21.1.8", output)
        self.assertIn("19.1.0", output)
        self.assertIn("pip install clang-tidy==19.1.0.1", output)
        self.assertEqual(self.analysis_calls(), [],
                         "the gate must not analyze under a wrong analyzer")

    # @scenario quality/tidy-baseline#The pinned analyzer runs
    def test_pinned_analyzer_runs_and_reports_totals(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 1, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("1 translation unit(s), 1 finding(s), 1 accepted row(s), "
                      "1 accepted finding(s)", output)
        calls = self.analysis_calls()
        self.assertEqual(len(calls), 1, "the configured binary must run once")
        self.assertIn("-p", calls[0])
        self.assertIn("src/a.cpp", calls[0])

    # --- Requirement: accepted findings are counted per path and check ------

    # @scenario quality/tidy-baseline#A line shift does not change acceptance
    def test_line_shift_does_not_change_acceptance(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 2, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n9\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.emit.write_text(f"300\t{CHECK}\n900\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)

    # @scenario quality/tidy-baseline#Duplicate rows are rejected
    def test_duplicate_rows_are_rejected(self) -> None:
        row = ("src/a.cpp\tbugprone-use-after-move\t1\t2027-03-31\t"
               "bugprone-review; ADR 0041\n")
        self.baseline.write_text(TABLE_HEADER + row + row, encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("duplicate row src/a.cpp bugprone-use-after-move", output)
        self.assertEqual(self.analysis_calls(), [])

    # --- Requirements: growth fails, the baseline is shrink-only -----------

    # @scenario quality/tidy-baseline#One new finding fails
    def test_one_new_finding_fails_with_both_counts(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 1, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n4\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("new finding src/a.cpp bugprone-use-after-move "
                      "(2 observed, 1 accepted)", output)
        self.assertIn("largest growth rows:", output)

    # @scenario quality/tidy-baseline#A fixed finding leaves a stale row
    def test_shortfall_fails_as_a_stale_row(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 2, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("stale row src/a.cpp bugprone-use-after-move "
                      "(1 observed, 2 accepted); shrink or delete the row", output)
        self.assertIn("largest stale rows:", output)

    # @scenario quality/tidy-baseline#A disappeared file leaves a stale row
    def test_absent_finding_fails_as_a_row_to_delete(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 1, "2027-03-31")])
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("stale row src/a.cpp bugprone-use-after-move "
                      "(0 observed, 1 accepted); delete the row", output)

    # @scenario quality/tidy-baseline#An expired row fails
    def test_expired_row_fails(self) -> None:
        self.write_baseline([("src/a.cpp", CHECK, 1, "2000-01-01")])
        self.emit.write_text(f"3\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 1)
        self.assertIn("expired row src/a.cpp bugprone-use-after-move "
                      "(deadline 2000-01-01)", output)

    # --- Requirement: regeneration is explicit and reproducible -------------

    # @scenario quality/tidy-baseline#Write mode reports what it wrote
    def test_write_mode_reports_and_writes_counted_rows(self) -> None:
        self.emit.write_text(f"3\t{CHECK}\n33\t{CHECK}\n", encoding="utf-8")
        self.baseline.write_text("", encoding="utf-8")
        code, output = self.run_gate(write=True)
        self.assertEqual(code, 0, output)
        self.assertIn("wrote 1 row(s) / 2 finding(s)", output)
        self.assertEqual(
            self.baseline.read_text(encoding="utf-8"),
            TABLE_HEADER + "src/a.cpp\tbugprone-use-after-move\t2\t2027-03-31\t"
            "bugprone-review; ADR 0041\n")

    # @scenario quality/tidy-baseline#Write mode still enforces the pin
    def test_write_mode_refuses_a_mismatch_and_keeps_the_baseline(self) -> None:
        os.environ["TIDY_STUB_VERSION"] = WRONG
        original = TABLE_HEADER
        self.baseline.write_text(original, encoding="utf-8")
        code, _output = self.run_gate(write=True)
        self.assertEqual(code, 1)
        self.assertEqual(self.baseline.read_text(encoding="utf-8"), original)
        self.assertEqual(self.analysis_calls(), [])

    # --- Toolchain: the pinned analyzer parses the PCH from source ----------

    def test_pch_reference_is_replaced_by_the_cmake_source(self) -> None:
        self.write_database(pch=True)
        scratch = self.root / "normalized"
        database_dir, changed = tidy.prepare_database(self.build, scratch)
        self.assertEqual(changed, 1)
        self.assertNotEqual(database_dir, self.build)
        entry = json.loads(
            (database_dir / "compile_commands.json").read_text(encoding="utf-8"))[0]
        self.assertNotIn("-include-pch", entry["command"])
        self.assertIn("cmake_pch.hxx", entry["command"])

    def test_run_reports_the_pch_substitution(self) -> None:
        self.write_database(pch=True)
        self.write_baseline([("src/a.cpp", CHECK, 1, "2027-03-31")])
        self.emit.write_text(f"3\t{CHECK}\n", encoding="utf-8")
        code, output = self.run_gate()
        self.assertEqual(code, 0, output)
        self.assertIn("parsed 1 precompiled header(s) from source", output)


    # @scenario quality/tidy-baseline#An unknown reason family is rejected
    def test_unknown_reason_family_is_rejected(self) -> None:
        text = (TABLE_HEADER +
                "src/a.cpp\tbugprone-use-after-move\t1\t2027-03-31\t"
                "accepted at the release-bar introduction\n")
        _entries, errors = tidy.load_entries(text)
        self.assertTrue(any("unknown reason family" in error for error in errors), errors)
        self.assertTrue(any("analyzer-review; ADR 0041" in error for error in errors),
                        errors)
        self.assertTrue(any("bugprone-review; ADR 0041" in error for error in errors),
                        errors)

    # @scenario quality/tidy-baseline#CI and the documented command agree
    def test_ci_and_documented_command_agree_on_pin(self) -> None:
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        docs = (REPO_ROOT / "docs" / "agents" / "quality-gates.md").read_text(
            encoding="utf-8")
        toolchain = (REPO_ROOT / "cmake" / "tidy-toolchain.txt").read_text(
            encoding="utf-8")
        self.assertIn("pip", ci)
        self.assertIn("clang-tidy==19.1.0.1", ci)
        self.assertIn("pip install clang-tidy==19.1.0.1", docs)
        self.assertIn("clang-tidy\t19.1.0.1\tLLVM version 19.1.0", toolchain)
        packages, errors = tidy.load_toolchain(toolchain)
        self.assertEqual(errors, [])
        self.assertEqual(packages["clang-tidy"], ("19.1.0.1", "LLVM version 19.1.0"))
        self.assertIn("check_tidy.py --self-test", ci)
        self.assertIn("scripts/validate.sh --tier tidy", docs)


if __name__ == "__main__":
    unittest.main(verbosity=2)
