#!/usr/bin/env python3
"""Scenario tests for cmake/check_rtti_policy.py (ADR 0048, quality/definition-of-done)."""

from __future__ import annotations

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT = REPO_ROOT / "cmake" / "check_rtti_policy.py"
SPEC = importlib.util.spec_from_file_location("check_rtti_policy", SCRIPT)
rtti = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(rtti)


class SourceScanTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        for directory in ("include", "src", "tools", "examples", "benchmarks",
                          "tests", "build", "build-x"):
            (self.root / directory).mkdir(parents=True, exist_ok=True)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write(self, relative: str, text: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path

    def run_cli(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPT), *args],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_each_forbidden_token_is_reported_with_path_and_line(self) -> None:
        # @scenario quality/definition-of-done#Production code cannot use RTTI constructs
        samples = {
            "typeid": "void f() { (void)typeid(int); }\n",
            "dynamic_cast": "void f(void* p) { (void)dynamic_cast<int*>(p); }\n",
            "type_info": "std::type_info* p = nullptr;\n",
            "bad_cast": "void f() { std::bad_cast* p = nullptr; }\n",
            "bad_typeid": "void f() { std::bad_typeid* p = nullptr; }\n",
        }
        for index, (token, source) in enumerate(samples.items()):
            path = self.write(f"src/sample_{index}.cpp", f"// header\n{source}")
            violations = rtti.scan_sources(self.root)
            self.assertEqual(len(violations), 1, token)
            relative, line, detail = violations[0]
            self.assertEqual(relative, path.relative_to(self.root).as_posix())
            self.assertEqual(line, 2)
            self.assertEqual(detail, token)
            path.unlink()

    def test_include_forms_are_reported(self) -> None:
        self.write("include/angle.hpp", "#include <typeinfo>\n")
        self.write("include/quote.hpp", '#include "typeinfo"\n')
        violations = rtti.scan_sources(self.root)
        details = sorted(detail for _, _, detail in violations)
        self.assertEqual(details, ['#include "typeinfo"', "#include <typeinfo>"])
        self.assertEqual({path for path, _, _ in violations},
                         {"include/angle.hpp", "include/quote.hpp"})

    def test_comments_and_literals_are_ignored(self) -> None:
        self.write("src/ok.cpp", "\n".join([
            "// typeid dynamic_cast type_info bad_cast bad_typeid",
            '/* #include <typeinfo> */',
            'const char* a = "typeid dynamic_cast";',
            'const char* b = "#include <typeinfo>";',
            'const char* c = "#include \\"typeinfo\\"";',
            'auto raw = R"(typeid #include <typeinfo> #include "typeinfo")";',
            "constexpr int sep = 1'000;",
            "struct S { int value; };",
            "",
        ]))
        self.assertEqual(rtti.scan_sources(self.root), [])

    def test_raw_string_multiline_include_is_hidden(self) -> None:
        self.write("src/raw.cpp", 'auto s = R"(\n#include "typeinfo"\ntypeid\n)";\n')
        self.assertEqual(rtti.scan_sources(self.root), [])

    def test_allow_marker_requires_non_empty_reason(self) -> None:
        self.write("src/allowed.cpp",
                   "void f() { (void)typeid(int); } // NX_ALLOW_RTTI reviewed ABI pin\n")
        self.assertEqual(rtti.scan_sources(self.root), [])
        no_reason = self.write(
            "src/no_reason.cpp",
            "void f() { (void)typeid(int); } // NX_ALLOW_RTTI   \n")
        violations = rtti.scan_sources(self.root)
        self.assertEqual(len(violations), 1)
        self.assertEqual(violations[0][0], no_reason.relative_to(self.root).as_posix())

    def test_only_production_roots_are_scanned(self) -> None:
        self.write("include/good.hpp", "void f() { (void)typeid(int); }\n")
        self.write("src/good.cpp", "void f() { (void)typeid(int); }\n")
        self.write("tools/tool/main.cpp", "void f() { (void)typeid(int); }\n")
        self.write("examples/mod/main.cpp", "void f() { (void)typeid(int); }\n")
        self.write("benchmarks/bench/main.cpp", "void f() { (void)typeid(int); }\n")
        self.write("tests/test.cpp", "void f() { (void)typeid(int); }\n")
        self.write("build/gen.cpp", "void f() { (void)typeid(int); }\n")
        self.write("build-x/gen.cpp", "void f() { (void)typeid(int); }\n")
        self.write("tools/tool/tests/tool_test.cpp",
                   "void f() { (void)typeid(int); }\n")
        self.write("other/ignored.cpp", "void f() { (void)typeid(int); }\n")
        paths = sorted(path for path, _, _ in rtti.scan_sources(self.root))
        # @scenario quality/definition-of-done#Tests may opt in only for ABI pins
        self.assertNotIn("tests/test.cpp", paths)
        self.assertEqual(paths, [
            "benchmarks/bench/main.cpp",
            "examples/mod/main.cpp",
            "include/good.hpp",
            "src/good.cpp",
            "tools/tool/main.cpp",
        ])

    def test_cli_clean_output_and_violation_exit_codes(self) -> None:
        self.write("src/ok.cpp", "int main() { return 0; }\n")
        clean = self.run_cli("--root", str(self.root))
        self.assertEqual(clean.returncode, 0, clean.stderr)
        self.assertIn("production sources are RTTI-free", clean.stdout)
        self.assertIn("1 file(s)", clean.stdout)

        self.write("src/bad.cpp", "void f() { (void)typeid(int); }\n")
        bad = self.run_cli("--root", str(self.root))
        self.assertEqual(bad.returncode, 1)
        self.assertIn("src/bad.cpp:1: forbidden RTTI construct: typeid", bad.stdout)

    def test_cli_reports_include_line(self) -> None:
        self.write("include/bad.hpp", "\n\n#include <typeinfo>\n")
        result = self.run_cli("--root", str(self.root))
        self.assertEqual(result.returncode, 1)
        self.assertIn("include/bad.hpp:3: forbidden RTTI construct: #include <typeinfo>",
                      result.stdout)


class CompileCommandModeTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.workspace = Path(self._tmp.name)
        self.root = self.workspace / "project"
        for directory in ("include", "src", "tests", "tools", "examples",
                          "benchmarks"):
            (self.root / directory).mkdir(parents=True, exist_ok=True)
        self.db = self.workspace / "compile_commands.json"

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def write_entries(self, entries: list[dict]) -> None:
        self.db.write_text(json.dumps(entries), encoding="utf-8")

    def entry(self, relative: str, flags: list[str], *, relative_file: bool = False,
              command: bool = False) -> dict:
        path = self.root / relative
        file_value = relative if relative_file else str(path)
        if command:
            return {
                "directory": str(self.root),
                "file": file_value,
                "command": "c++ " + " ".join([*flags, "-c", relative]),
            }
        return {
            "directory": str(self.root),
            "file": file_value,
            "arguments": ["c++", *flags, "-c", relative],
        }

    def run_script(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPT), *args],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_on_and_off_success_with_counts_and_cli_exit_zero(self) -> None:
        self.write_entries([
            self.entry("include/a.hpp", ["-frtti"]),
            self.entry("src/a.cpp", ["-frtti"]),
            self.entry("tests/t.cpp", ["-frtti"]),
            self.entry("tools/t/main.cpp", ["-frtti"]),
            self.entry("examples/e/main.cpp", ["-frtti"]),
            self.entry("benchmarks/b/main.cpp", ["-frtti"]),
        ])
        checked, violations = rtti.check_compile_commands(self.db, self.root, "ON")
        self.assertEqual(checked, 6)
        self.assertEqual(violations, [])
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(self.db),
                                 "--expect-rtti", "ON")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("checked 6 project translation unit(s)", result.stdout)
        # @scenario quality/definition-of-done#COM build uses one RTTI mode
        self.assertIn("expected mode ON (-frtti)", result.stdout)
        optimizations = (REPO_ROOT / "cmake" / "Optimizations.cmake").read_text(
            encoding="utf-8")
        self.assertIn("if(NEXIGEN_ENABLE_COM)", optimizations)
        self.assertIn("target_compile_options(${target_name} INTERFACE -frtti)",
                      optimizations)
        self.assertIn("target_compile_options(${target_name} INTERFACE -fno-rtti)",
                      optimizations)

        self.write_entries([self.entry("src/a.cpp", ["-fno-rtti"])])
        checked, violations = rtti.check_compile_commands(self.db, self.root, "OFF")
        self.assertEqual(checked, 1)
        self.assertEqual(violations, [])
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(self.db),
                                 "--expect-rtti", "OFF")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("checked 1 project translation unit(s)", result.stdout)
        # @scenario quality/definition-of-done#COM-free build enforces no RTTI
        self.assertIn("expected mode OFF (-fno-rtti)", result.stdout)

    def test_command_form_and_relative_file_paths_work(self) -> None:
        self.write_entries([
            self.entry("src/a.cpp", ["-frtti"], relative_file=True, command=True),
        ])
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(self.db),
                                 "--expect-rtti", "ON")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_wrong_opposite_both_and_missing_flags_fail(self) -> None:
        cases = [
            ("ON", ["-Wall"], "missing -frtti"),
            ("ON", ["-fno-rtti"], "opposite -fno-rtti"),
            ("ON", ["-frtti", "-fno-rtti"], "both -frtti and -fno-rtti present"),
            ("OFF", ["-frtti"], "missing -fno-rtti"),
            ("OFF", ["-fno-rtti", "-frtti"], "both -frtti and -fno-rtti present"),
        ]
        for mode, flags, expected_text in cases:
            with self.subTest(mode=mode, flags=flags):
                self.write_entries([self.entry("src/a.cpp", flags)])
                result = self.run_script(
                    "--root", str(self.root), "--compile-commands", str(self.db),
                    "--expect-rtti", mode)
                self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                self.assertIn("src/a.cpp: expected -f", result.stdout)
                self.assertIn(expected_text, result.stdout)
                if "both" in expected_text:
                    self.assertIn("-frtti", result.stdout)
                    self.assertIn("-fno-rtti", result.stdout)

    def test_missing_flag_wording_when_no_rtti_flag(self) -> None:
        self.write_entries([self.entry("src/a.cpp", ["-O2"])])
        _, violations = rtti.check_compile_commands(self.db, self.root, "ON")
        self.assertEqual(len(violations), 1)
        self.assertIn("expected -frtti, got no RTTI flag", violations[0])

    def test_project_path_filtering_ignores_build_deps_and_outside(self) -> None:
        entries = [
            self.entry("build/_deps/third.cpp", ["-fno-rtti"]),
            self.entry("build-matrix/gen.cpp", ["-fno-rtti"]),
            self.entry("src/../build/gen.cpp", ["-fno-rtti"]),
            {
                "directory": str(self.workspace),
                "file": str(self.workspace / "outside.cpp"),
                "arguments": ["c++", "-c", "outside.cpp"],
            },
            self.entry("src/good.cpp", ["-frtti"]),
        ]
        self.write_entries(entries)
        checked, violations = rtti.check_compile_commands(self.db, self.root, "ON")
        self.assertEqual(checked, 1)
        self.assertEqual(violations, [])

    def test_empty_project_set_fails(self) -> None:
        self.write_entries([])
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(self.db),
                                 "--expect-rtti", "ON")
        self.assertEqual(result.returncode, 1)
        self.assertIn("no project translation units found", result.stdout)

    def test_source_and_mode_checks_run_together(self) -> None:
        (self.root / "src" / "bad.cpp").write_text(
            "void f() { (void)typeid(int); }\n", encoding="utf-8")
        self.write_entries([self.entry("src/bad.cpp", ["-frtti"])])
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(self.db),
                                 "--expect-rtti", "ON")
        self.assertEqual(result.returncode, 1)
        self.assertIn("src/bad.cpp:1: forbidden RTTI construct: typeid", result.stdout)

    def test_missing_file_and_invalid_json_are_usage_errors(self) -> None:
        missing = self.run_script("--root", str(self.root),
                                  "--compile-commands", str(self.workspace / "missing.json"),
                                  "--expect-rtti", "ON")
        self.assertEqual(missing.returncode, 2)
        self.assertIn("rtti-policy: error:", missing.stderr)

        self.db.write_text("{not json", encoding="utf-8")
        invalid = self.run_script("--root", str(self.root),
                                  "--compile-commands", str(self.db),
                                  "--expect-rtti", "ON")
        self.assertEqual(invalid.returncode, 2)
        self.assertIn("invalid JSON", invalid.stderr)

        non_array = self.workspace / "object.json"
        non_array.write_text("{}", encoding="utf-8")
        result = self.run_script("--root", str(self.root),
                                 "--compile-commands", str(non_array),
                                 "--expect-rtti", "ON")
        self.assertEqual(result.returncode, 2)
        self.assertIn("JSON array", result.stderr)

    def test_expect_rtti_requires_compile_commands_and_valid_value(self) -> None:
        missing_db = self.run_script("--root", str(self.root), "--expect-rtti", "ON")
        self.assertEqual(missing_db.returncode, 2)
        self.assertIn("--expect-rtti requires --compile-commands", missing_db.stderr)

        self.write_entries([self.entry("src/a.cpp", ["-frtti"])])
        bad_value = self.run_script("--root", str(self.root),
                                    "--compile-commands", str(self.db),
                                    "--expect-rtti", "MAYBE")
        self.assertEqual(bad_value.returncode, 2)
        self.assertIn("invalid --expect-rtti value", bad_value.stderr)

        missing_mode = self.run_script("--root", str(self.root),
                                       "--compile-commands", str(self.db))
        self.assertEqual(missing_mode.returncode, 2)
        self.assertIn("--compile-commands requires --expect-rtti", missing_mode.stderr)


class RttiDocumentationTest(unittest.TestCase):
    # @scenario quality/definition-of-done#Documentation and OpenSpec agree with the build
    def test_docs_and_openspec_state_the_build_mode_rtti_policy(self) -> None:
        documents = (
            "docs/architecture.md",
            "docs/project-brief.md",
            "docs/project-overview.md",
            "docs/project-overview-rus.md",
            "docs/agents/architecture-rules.md",
            "README.md",
            "docs/agents/quality-gates.md",
            "docs/adr/0048-com-rtti-mode.md",
            "openspec/config.yaml",
        )
        for relative in documents:
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            lowered = text.lower()
            self.assertIn("-fno-rtti", text, relative)
            self.assertIn("-frtti", text, relative)
            self.assertIn("iceoryx2", lowered, relative)
            self.assertIn("production", lowered, relative)
            self.assertIn("rtti", lowered, relative)


class SelfTestEntryTest(unittest.TestCase):
    def test_script_self_test_exits_zero(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--self-test"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("rtti-policy self-test: ok", result.stdout)


if __name__ == "__main__":
    unittest.main()
