#!/usr/bin/env python3
"""Contract tests for scripts/validate.sh --tier ci.

Uses stub cmake/ctest executables and a tiny temporary repository with empty
static-gate scripts, so no compiler, build tree or heavy build is required.
"""

from __future__ import annotations

import contextlib
import datetime
import importlib.util
import io
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
VALIDATE_SCRIPT = REPO_ROOT / "scripts" / "validate.sh"
COVERAGE_CMAKE = REPO_ROOT / "cmake" / "Coverage.cmake"
SAFETY_GATE = REPO_ROOT / "cmake" / "check_safety_traceability.py"
COVERAGE_REPORT = REPO_ROOT / "cmake" / "coverage_report.py"
CHECK_RATCHET = REPO_ROOT / "cmake" / "check_ratchet.py"
RATCHET_FILE = REPO_ROOT / "quality" / "ratchet.tsv"
REAL_CMAKE = shutil.which("cmake") or "cmake"
GATE_SCRIPTS = (
    "check_naming.py",
    "check_safety_traceability.py",
    "check_complexity.py",
    "check_result_value.py",
    "check_layering.py",
    "check_layering_review_rules.py",
    "check_architecture_docs.py",
    "check_link_graph.py",
)

STUB_TEMPLATE = """#!__PYTHON__
import contextlib
import datetime
import importlib.util
import io
import json
import os
import sys
import time
from pathlib import Path

argv = sys.argv[1:]
tool = Path(sys.argv[0]).name


def arg_after(flag):
    if flag in argv:
        index = argv.index(flag)
        if index + 1 < len(argv):
            return argv[index + 1]
    return ""


if tool == "cmake" and "--build" in argv:
    cell = arg_after("--build")
    step = "build"
elif tool == "ctest":
    cell = arg_after("--test-dir")
    step = "ctest"
elif tool == "cmake":
    cell = ""
    step = "configure"
else:
    sys.stderr.write("unknown stub tool " + tool + "\\n")
    sys.exit(127)

log_path = Path(os.environ["STUB_LOG"])


def emit(record):
    with log_path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record) + "\\n")


emit({
    "event": "start",
    "tool": tool,
    "step": step,
    "cell": cell,
    "args": argv,
})
time.sleep(0.01)
if step == "ctest":
    print("Test project /tmp/stub")
    print("1/3 Test #1: a .............................   Passed    0.01 sec")
    print("2/3 Test #2: b .............................   Passed    0.01 sec")
    print("3/3 Test #3: c .............................   Passed    0.01 sec")
    print("")
    print("100% tests passed, 0 tests failed out of 3")
else:
    print("stub " + step + " ok for " + cell)
emit({"event": "end", "tool": tool, "step": step, "cell": cell})
sys.exit(0)
"""


def write_stubs(bin_dir: Path) -> None:
    bin_dir.mkdir(parents=True, exist_ok=True)
    script = STUB_TEMPLATE.replace("__PYTHON__", sys.executable)
    for name in ("cmake", "ctest"):
        path = bin_dir / name
        path.write_text(script, encoding="utf-8")
        path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


class ValidateFixture:
    def __init__(self, testcase: unittest.TestCase, existing_dirs: tuple[str, ...]) -> None:
        self._temp = tempfile.TemporaryDirectory()
        testcase.addCleanup(self._temp.cleanup)
        base = Path(self._temp.name)
        self.root = base / "repo"
        (self.root / "scripts").mkdir(parents=True)
        (self.root / "cmake").mkdir()
        shutil.copy2(VALIDATE_SCRIPT, self.root / "scripts" / "validate.sh")
        for name in GATE_SCRIPTS:
            (self.root / "cmake" / name).write_text("", encoding="utf-8")
        self._init_git()
        for directory in existing_dirs:
            (self.root / directory).mkdir()

        self.bin_dir = base / "bin"
        write_stubs(self.bin_dir)
        self.log = base / "stub-events.jsonl"
        self.env = os.environ.copy()
        self.env["PATH"] = f"{self.bin_dir}{os.pathsep}{self.env.get('PATH', '')}"
        self.env["STUB_LOG"] = str(self.log)

    def _init_git(self) -> None:
        def git(*args: str) -> None:
            subprocess.run(
                ["git", "-C", str(self.root), *args],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )

        git("init", "-q")
        git("config", "user.email", "validate-test@example.invalid")
        git("config", "user.name", "validate-test")
        git("commit", "--allow-empty", "-qm", "baseline")

    def run(self, *args: str,
            env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
        merged = self.env.copy()
        if env:
            merged.update(env)
        return subprocess.run(
            ["bash", str(self.root / "scripts" / "validate.sh"), *args],
            cwd=self.root,
            capture_output=True,
            text=True,
            env=merged,
            timeout=120,
        )

    def events(self) -> list[dict[str, object]]:
        if not self.log.is_file():
            return []
        return [
            json.loads(line)
            for line in self.log.read_text(encoding="utf-8").splitlines()
            if line.strip()
        ]


class ValidateScriptTest(unittest.TestCase):
    def _assert_sequential(self, events: list[dict[str, object]], expected: list[tuple[str, str]]) -> None:
        starts = [event for event in events if event["event"] == "start"]
        ends = [event for event in events if event["event"] == "end"]
        self.assertEqual(len(starts), len(ends))
        self.assertEqual(
            [(str(event["tool"]), str(event["cell"])) for event in starts],
            expected,
        )
        active: tuple[str, str, str] | None = None
        for event in events:
            key = (str(event["tool"]), str(event["step"]), str(event["cell"]))
            if event["event"] == "start":
                self.assertIsNone(active, f"overlap at {key}")
                active = key
            else:
                self.assertEqual(active, key)
                active = None
        self.assertIsNone(active)

    def test_ci_tier_is_sequential_and_defaults_to_64_jobs(self) -> None:
        fixture = ValidateFixture(
            self, ("build-verify", "build-release", "build-asan", "build-tsan"))
        result = fixture.run("--tier", "ci", "--serial")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("VALIDATION GREEN", result.stdout)
        self.assertNotIn("missing, skipped", result.stdout)

        events = fixture.events()
        expected = [
            ("cmake", "build-verify"),
            ("ctest", "build-verify"),
            ("cmake", "build-release"),
            ("ctest", "build-release"),
            ("cmake", "build-asan"),
            ("ctest", "build-asan"),
            ("cmake", "build-tsan"),
            ("ctest", "build-tsan"),
        ]
        # @scenario quality/definition-of-done#CI tier is sequential
        self._assert_sequential(events, expected)
        for event in events:
            if event["event"] != "start":
                continue
            args = list(event["args"])
            self.assertIn("-j", args)
            # @scenario quality/definition-of-done#Default parallelism is 64
            self.assertEqual(args[args.index("-j") + 1], "64")
            if event["tool"] == "cmake":
                self.assertEqual(args[:2], ["--build", event["cell"]])
            else:
                self.assertEqual(args[:2], ["--test-dir", event["cell"]])
                self.assertIn("--output-on-failure", args)

    def test_coverage_com_tier_configures_viewers_and_runs_coverage(self) -> None:
        fixture = ValidateFixture(self, ("build-verify",))
        result = fixture.run("--tier", "coverage-com", "--j", "64")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("VALIDATION GREEN", result.stdout)

        events = fixture.events()
        self._assert_sequential(
            events,
            [("cmake", ""), ("cmake", "build-coverage-com")],
        )
        starts = [event for event in events if event["event"] == "start"]
        configure = list(starts[0]["args"])
        for expected in (
            "-DNEXIGEN_ENABLE_COVERAGE=ON",
            "-DNEXIGEN_ENABLE_FAULT_INJECTION=ON",
            "-DNEXIGEN_ENABLE_COM=ON",
            "-DNEXIGEN_ENABLE_MCAP=ON",
            "-DNEXIGEN_BUILD_CANVIEW=ON",
            "-DNEXIGEN_BUILD_LOGVIEW=ON",
            "-DNEXIGEN_BUILD_VIDEOVIEW=ON",
            "-DNEXIGEN_CANVIEW_GUI=OFF",
            "-DNEXIGEN_LOGVIEW_GUI=OFF",
            "-DNEXIGEN_VIDEOVIEW_GUI=OFF",
        ):
            self.assertIn(expected, configure)
        ratchet = [
            arg for arg in configure if arg.startswith("-DNEXIGEN_COVERAGE_RATCHET=")
        ]
        self.assertEqual(len(ratchet), 1)
        self.assertTrue(ratchet[0].endswith("/quality/ratchet.tsv"))

        build = list(starts[1]["args"])
        self.assertEqual(build[:3], ["--build", "build-coverage-com", "--target"])
        self.assertEqual(build[3], "coverage")
        self.assertIn("-j", build)
        self.assertEqual(build[build.index("-j") + 1], "64")
        self.assertFalse(any(event["tool"] == "ctest" for event in starts))

    def test_coverage_scope_selection_and_configure_failures(self) -> None:
        def run_probe(
            name: str,
            variables: dict[str, str],
            ratchet_text: str | None = None,
        ) -> tuple[subprocess.CompletedProcess[str], str]:
            temp = tempfile.TemporaryDirectory()
            self.addCleanup(temp.cleanup)
            root = Path(temp.name)
            source = root / "src"
            build = root / "build"
            source.mkdir()
            ratchet = root / "ratchet.tsv"
            if ratchet_text is None:
                shutil.copy2(RATCHET_FILE, ratchet)
            else:
                ratchet.write_text(ratchet_text, encoding="utf-8")
            settings = "\n".join(
                f"set({key} {value})" for key, value in variables.items()
            )
            (source / "CMakeLists.txt").write_text(
                "cmake_minimum_required(VERSION 3.20)\n"
                f"project({name} NONE)\n"
                "set(NEXIGEN_ENABLE_COVERAGE ON)\n"
                "set(NEXIGEN_BUILD_TESTS ON)\n"
                f"set(NEXIGEN_COVERAGE_RATCHET \"{ratchet.as_posix()}\")\n"
                f"{settings}\n"
                f"include(\"{COVERAGE_CMAKE.as_posix()}\")\n"
                "file(WRITE \"${CMAKE_BINARY_DIR}/probe.txt\" "
                "\"scope=${_nexigen_coverage_total_scope}\\n"
                "fail_under=${NEXIGEN_COVERAGE_FAIL_UNDER}\\n"
                "modules=${NEXIGEN_COVERAGE_MODULE_GATES}\\n\")\n",
                encoding="utf-8",
            )
            result = subprocess.run(
                [
                    REAL_CMAKE,
                    "-S",
                    str(source),
                    "-B",
                    str(build),
                    f"-DGCOV_EXECUTABLE={sys.executable}",
                    f"-DPython3_EXECUTABLE={sys.executable}",
                ],
                capture_output=True,
                text=True,
                timeout=120,
            )
            probe = build / "probe.txt"
            contents = probe.read_text(encoding="utf-8") if probe.is_file() else ""
            return result, contents

        all_viewers = {
            "NEXIGEN_BUILD_CANVIEW": "ON",
            "NEXIGEN_BUILD_LOGVIEW": "ON",
            "NEXIGEN_BUILD_VIDEOVIEW": "ON",
        }
        result, probe = run_probe(
            "scope_com_viewers", {"NEXIGEN_ENABLE_COM": "ON", **all_viewers}
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/coverage#Com-viewers aggregate floor is enforced
        self.assertIn("scope=com-viewers", probe)
        self.assertIn("fail_under=95.3", probe)
        # @scenario quality/coverage#Viewers are scored
        for gate in ("canview=91.0", "logview=91.3", "videoview=92.8", "tools=94.0",
                     "tools-hw=100.0", "com=97.4", "hw=96.4", "app=97.5"):
            self.assertIn(f"--module-fail-under;{gate}", probe)

        result, probe = run_probe("scope_com", {"NEXIGEN_ENABLE_COM": "ON"})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/coverage#Stock aggregate scopes are preserved
        self.assertIn("scope=com", probe)
        self.assertIn("fail_under=95.0", probe)
        self.assertNotIn("--module-fail-under;logview=", probe)
        self.assertIn("--module-fail-under;tools=94.0", probe)
        self.assertNotIn("--module-fail-under;tools=97.8", probe)

        result, probe = run_probe("scope_noncom", {"NEXIGEN_ENABLE_COM": "OFF"})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("scope=-", probe)
        self.assertIn("fail_under=96.6", probe)
        self.assertNotIn("--module-fail-under;synchro=", probe)

        result, _ = run_probe(
            "scope_partial",
            {"NEXIGEN_ENABLE_COM": "ON", "NEXIGEN_BUILD_LOGVIEW": "ON"},
        )
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/coverage#Partial viewer coverage configuration fails clearly
        output = result.stdout + result.stderr
        for option in (
            "NEXIGEN_BUILD_CANVIEW",
            "NEXIGEN_BUILD_LOGVIEW",
            "NEXIGEN_BUILD_VIDEOVIEW",
        ):
            self.assertIn(option, output)

        ratchet_without_viewers = "\n".join(
            line
            for line in RATCHET_FILE.read_text(encoding="utf-8").splitlines()
            if not line.startswith("coverage.total\tcom-viewers\t")
        ) + "\n"
        result, _ = run_probe(
            "scope_missing_row",
            {"NEXIGEN_ENABLE_COM": "ON", **all_viewers},
            ratchet_without_viewers,
        )
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(
            "coverage.total row for scope 'com-viewers'",
            result.stdout + result.stderr,
        )

        ratchet_without_tools_hw = "\n".join(
            line
            for line in RATCHET_FILE.read_text(encoding="utf-8").splitlines()
            if not line.startswith("coverage.module\ttools-hw\t")
        ) + "\n"
        result, _ = run_probe(
            "scope_missing_tools_hw",
            {"NEXIGEN_ENABLE_COM": "ON"},
            ratchet_without_tools_hw,
        )
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/coverage#A new bucket requires a ratchet row
        self.assertIn("tools-hw", result.stdout + result.stderr)
        self.assertIn("coverage.module row", result.stdout + result.stderr)

    def test_static_gate_failure_fails_fast_before_builds(self) -> None:
        fixture = ValidateFixture(
            self, ("build-verify", "build-release", "build-asan", "build-tsan"))
        (fixture.root / "cmake" / "check_safety_traceability.py").write_text(
            "import sys\nsys.exit(1)\n", encoding="utf-8")
        result = fixture.run("--tier", "ci", "--j", "64")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("VALIDATION RED:", result.stdout)
        self.assertIn("safety_traceability", result.stdout)
        self.assertIn("fail-fast", result.stdout)
        self.assertEqual(fixture.events(), [])

    def test_format_failure_fails_fast_before_builds(self) -> None:
        fixture = ValidateFixture(
            self, ("build-verify", "build-release", "build-asan", "build-tsan"))
        source = fixture.root / "src" / "core" / "changed.cpp"
        source.parent.mkdir(parents=True)
        source.write_text("int changed() { return 0; }\n", encoding="utf-8")
        subprocess.run(
            ["git", "-C", str(fixture.root), "add", "src/core/changed.cpp"],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(
            ["git", "-C", str(fixture.root), "commit", "-qm", "tracked source"],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        source.write_text("int changed() { return 1; }\n", encoding="utf-8")
        format_stub_dir = Path(fixture._temp.name) / "format-bin"
        format_stub_dir.mkdir()
        format_stub = format_stub_dir / "clang-format"
        format_stub.write_text(
            f"#!{sys.executable}\n"
            "import sys\n"
            "sys.stderr.write('format violation\\n')\n"
            "sys.exit(1)\n", encoding="utf-8")
        format_stub.chmod(format_stub.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        result = fixture.run(
            "--tier", "ci", "--j", "64",
            env={"PATH": str(format_stub_dir) + os.pathsep + fixture.env.get("PATH", "")})
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("VALIDATION RED: format", result.stdout)
        self.assertIn("fail-fast", result.stdout)
        self.assertEqual(fixture.events(), [])

    def test_ci_tier_omits_incompatible_analyzer_pass(self) -> None:
        # @scenario quality/definition-of-done#CI tier omits incompatible analyzer pass
        fixture = ValidateFixture(
            self, ("build-verify", "build-release", "build-asan", "build-tsan"))
        source = fixture.root / "src" / "core" / "changed.cpp"
        source.parent.mkdir(parents=True)
        source.write_text("int changed() { return 0; }\n", encoding="utf-8")
        subprocess.run(
            ["git", "-C", str(fixture.root), "add", "src/core/changed.cpp"],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(
            ["git", "-C", str(fixture.root), "commit", "-qm", "tracked source"],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        source.write_text("int changed() { return 1; }\n", encoding="utf-8")
        self.assertIn("src/core/changed.cpp",
                      subprocess.run(
                          ["git", "-C", str(fixture.root), "diff", "--name-only", "HEAD"],
                          check=True, capture_output=True, text=True).stdout)

        tidy_stub_dir = Path(fixture._temp.name) / "tidy-bin"
        tidy_stub_dir.mkdir()
        tidy_log = Path(fixture._temp.name) / "clang-tidy.log"
        tidy_stub = tidy_stub_dir / "clang-tidy"
        tidy_stub.write_text(
            f"#!{sys.executable}\n"
            "import sys\n"
            f"open({str(tidy_log)!r}, 'a', encoding='utf-8').write(' '.join(sys.argv) + '\\n')\n"
            "sys.exit(42)\n", encoding="utf-8")
        tidy_stub.chmod(tidy_stub.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        result = fixture.run(
            "--tier", "ci", "--j", "64",
            env={"PATH": str(tidy_stub_dir) + os.pathsep + fixture.env.get("PATH", "")})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("clang-tidy: not run in --tier ci; use --tier tidy", result.stdout)
        self.assertFalse(tidy_log.exists(), tidy_log.read_text(encoding="utf-8")
                         if tidy_log.exists() else "")
        self.assertIn("VALIDATION GREEN", result.stdout)

    def test_tidy_tier_remains_pinned_analyzer_entrypoint(self) -> None:
        # @scenario quality/definition-of-done#Tidy tier remains pinned analyzer entrypoint
        # @scenario quality/tidy-baseline#A configured binary is used
        fixture = ValidateFixture(self, ("build-verify",))
        python_log = Path(fixture._temp.name) / "python.log"
        stub_python = fixture.bin_dir / "python3"
        stub_python.write_text(
            f"#!{sys.executable}\n"
            "import sys\n"
            f"open({str(python_log)!r}, 'a', encoding='utf-8').write(' '.join(sys.argv[1:]) + '\\n')\n"
            "sys.exit(0)\n", encoding="utf-8")
        stub_python.chmod(stub_python.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        result = fixture.run(
            "--tier", "tidy", "--j", "64",
            env={"NEXIGEN_CLANG_TIDY": "/opt/pinned/clang-tidy"})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        lines = python_log.read_text(encoding="utf-8").splitlines()
        self.assertTrue(any("cmake/check_tidy.py --self-test" in line for line in lines), lines)
        analysis = [line for line in lines if "cmake/check_tidy.py --root" in line]
        self.assertTrue(analysis, lines)
        self.assertIn("--build-dir build-tidy", analysis[0])
        self.assertIn("--scope all", analysis[0])
        self.assertIn("--jobs 64", analysis[0])
        self.assertIn("--clang-tidy /opt/pinned/clang-tidy", analysis[0])
        self.assertIn("VALIDATION GREEN", result.stdout)

    def test_missing_configured_tree_fails_red_and_names_tree(self) -> None:
        fixture = ValidateFixture(
            self, ("build-verify", "build-asan", "build-tsan"))
        result = fixture.run("--tier", "ci", "--j", "64")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        # @scenario quality/definition-of-done#Missing configured tree fails
        self.assertIn("build-release: missing expected configuration tree (FAIL)",
                      result.stdout)
        self.assertIn("VALIDATION RED:", result.stdout)
        self.assertIn("build-release", result.stdout)
        self.assertNotIn("missing, skipped", result.stdout)

        events = fixture.events()
        expected = [
            ("cmake", "build-verify"),
            ("ctest", "build-verify"),
            ("cmake", "build-asan"),
            ("ctest", "build-asan"),
            ("cmake", "build-tsan"),
            ("ctest", "build-tsan"),
        ]
        self._assert_sequential(events, expected)
        self.assertFalse(
            any(
                event["event"] == "start" and event["cell"] == "build-release"
                for event in events
            )
        )



def _load_safety_gate():
    spec = importlib.util.spec_from_file_location(
        "check_safety_traceability", SAFETY_GATE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class SafetyTraceabilityGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self.gate = _load_safety_gate()
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        (self.root / "openspec/specs/x/cap").mkdir(parents=True)
        (self.root / "openspec/specs/x/cap/spec.md").write_text(
            "# cap\n", encoding="utf-8")
        (self.root / "tests/x").mkdir(parents=True)
        (self.root / "tests/x/cap_test.cpp").write_text(
            "// fixture\n", encoding="utf-8")
        self.today = datetime.date(2026, 12, 8)
        self.catalog = (
            "# fixture | document 986 | release R24-11 | 44 pages | "
            "source sha256 00\n"
            "id\ttitle\tlevel\n"
            "RS_TEST_00001\tSupported row\ttop-level\n"
            "RS_TEST_00002\tPartial row\tfunctional\n"
            "RS_TEST_00003\tGap row\tfunctional\n"
        )
        self.matrix = (
            "| ID | Summary | Status | Capability | Evidence | Note | Owner | Target date |\n"
            "|---|---|---|---|---|---|---|---|\n"
            "| RS_TEST_00001 | Supported | supported | `x/cap` | `tests/x/cap_test.cpp` | - | - | - |\n"
            "| RS_TEST_00002 | Partial | partial | `x/cap` | `tests/x/cap_test.cpp` | gap | platform-team | 2027-03-31 |\n"
            "| RS_TEST_00003 | Gap | not-implemented | - | - | closing: some-change | platform-team | 2027-03-31 |\n"
        )

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def scan(self, catalog: str | None = None, matrix: str | None = None,
             today: datetime.date | None = None):
        return self.gate.scan(
            self.catalog if catalog is None else catalog,
            self.matrix if matrix is None else matrix,
            self.root, today or self.today)

    def test_catalog_covers_source_document(self) -> None:
        catalog = (REPO_ROOT / "docs/safety/rs-safety-r24-11.tsv").read_text(
            encoding="utf-8")
        ids, errors = self.gate.parse_catalog(catalog)
        # @scenario quality/safety-traceability#Catalog covers the source document
        self.assertEqual(errors, [])
        self.assertEqual(len(ids), 62)
        self.assertEqual(len(set(ids)), 62)

    def test_catalog_pins_its_source(self) -> None:
        header = (REPO_ROOT / "docs/safety/rs-safety-r24-11.tsv").read_text(
            encoding="utf-8").splitlines()[0]
        # @scenario quality/safety-traceability#Catalog pins its source
        for marker in ("document 986", "release R24-11", "44 pages",
                       "source sha256"):
            self.assertIn(marker, header)
        self.assertRegex(header, r"source sha256 [0-9a-f]{64}")

    def test_duplicate_identifier_is_rejected(self) -> None:
        errors, _ = self.scan(
            catalog=self.catalog + "RS_TEST_00001\tAgain\ttop-level\n")
        # @scenario quality/safety-traceability#Duplicate identifier is rejected
        self.assertTrue(any("duplicate identifier: RS_TEST_00001" in error
                            for error in errors), errors)

    def test_supported_row_is_evidence_backed(self) -> None:
        errors, counts = self.scan()
        # @scenario quality/safety-traceability#Supported row is evidence-backed
        self.assertEqual(errors, [])
        self.assertEqual(counts["supported"], 1)
        missing_evidence = self.matrix.replace(
            "| supported | `x/cap` | `tests/x/cap_test.cpp` |",
            "| supported | `x/cap` | - |", 1)
        errors, _ = self.scan(matrix=missing_evidence)
        self.assertTrue(any("names no evidence path" in error for error in errors),
                        errors)

    def test_partial_row_states_its_limitation(self) -> None:
        errors, _ = self.scan()
        # @scenario quality/safety-traceability#Partial row states its limitation
        self.assertEqual(errors, [])
        without_note = self.matrix.replace("| gap |", "| - |", 1)
        errors, _ = self.scan(matrix=without_note)
        self.assertTrue(any("partial but states no limitation" in error
                            for error in errors), errors)

    def test_missing_row_fails_the_gate(self) -> None:
        missing = self.matrix.splitlines()[4] + "\n"
        matrix = self.matrix.replace(missing, "", 1)
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Missing row fails the gate
        self.assertTrue(any("missing row for RS_TEST_00003" in error
                            for error in errors), errors)

    def test_unknown_identifier_fails_the_gate(self) -> None:
        matrix = self.matrix + (
            "| RS_TEST_09999 | Extra | out-of-scope | - | - | boundary: none | - | - |\n")
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Unknown identifier fails the gate
        self.assertTrue(any("unknown identifier: RS_TEST_09999" in error
                            for error in errors), errors)

    def test_dangling_paths_fail_the_gate(self) -> None:
        dangling = self.matrix.replace("`x/cap`", "`x/missing`", 1)
        errors, _ = self.scan(matrix=dangling)
        # @scenario quality/safety-traceability#Dangling paths fail the gate
        self.assertTrue(any("capability spec is missing" in error for error in errors),
                        errors)
        dangling = self.matrix.replace(
            "`tests/x/cap_test.cpp`", "`tests/x/missing.cpp`", 1)
        errors, _ = self.scan(matrix=dangling)
        self.assertTrue(any("evidence path is missing" in error for error in errors),
                        errors)

    def test_unexpected_column_set_fails_the_gate(self) -> None:
        bad_header = self.matrix.replace(
            "| ID | Summary | Status | Capability | Evidence | Note | Owner | Target date |",
            "| ID | Status |", 1)
        errors, _ = self.scan(matrix=bad_header)
        # @scenario quality/safety-traceability#Unexpected column set fails the gate
        self.assertTrue(any("missing the | ID |" in error for error in errors), errors)

    def test_unknown_status_is_rejected(self) -> None:
        errors, _ = self.scan(matrix=self.matrix.replace("| supported |", "| done |"))
        # @scenario quality/safety-traceability#Unknown status is rejected
        self.assertTrue(any("invalid status 'done'" in error for error in errors),
                        errors)

    def test_unclaimed_gap_is_rejected(self) -> None:
        matrix = self.matrix.replace("closing: some-change", "-")
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Unclaimed gap is rejected
        self.assertTrue(any("without closing: or deviation:" in error
                            for error in errors), errors)

    def test_out_of_scope_row_carries_a_boundary(self) -> None:
        matrix = (
            "| ID | Summary | Status | Capability | Evidence | Note | Owner | Target date |\n"
            "|---|---|---|---|---|---|---|---|\n"
            "| RS_TEST_00001 | Supported | out-of-scope | - | - | - | - | - |\n"
            "| RS_TEST_00002 | Partial | partial | `x/cap` | `tests/x/cap_test.cpp` | gap | platform-team | 2027-03-31 |\n"
            "| RS_TEST_00003 | Gap | not-implemented | - | - | closing: x | platform-team | 2027-03-31 |\n"
        )
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Out-of-scope row carries a boundary
        self.assertTrue(any("without boundary:" in error for error in errors), errors)

    def _matrix_rows(self) -> list[list[str]]:
        documents = (REPO_ROOT / "docs/safety/traceability.md").read_text(
            encoding="utf-8")
        rows, errors = self.gate.parse_matrix(documents)
        self.assertEqual(errors, [])
        return rows

    def test_classic_platform_cluster_is_declared(self) -> None:
        rows = [row for row in self._matrix_rows()
                if row[0].startswith(("RS_SAF_311", "RS_SAF_312", "RS_SAF_313"))]
        # @scenario quality/safety-traceability#Classic Platform cluster is declared
        self.assertTrue(rows)
        for row in rows:
            self.assertEqual(row[2], "out-of-scope", row[0])
            self.assertIn("boundary:", row[5], row[0])

    def test_ucm_cluster_is_declared(self) -> None:
        rows = [row for row in self._matrix_rows() if row[0].startswith("RS_UCM_")]
        # @scenario quality/safety-traceability#UCM cluster is declared
        self.assertTrue(rows)
        for row in rows:
            self.assertEqual(row[2], "out-of-scope", row[0])
            self.assertIn("boundary:", row[5], row[0])

    def test_persistency_cluster_is_declared(self) -> None:
        rows = [row for row in self._matrix_rows()
                if row[0].startswith("RS_PER_") or row[0] == "RS_SAF_10040"]
        # @scenario quality/safety-traceability#Persistency cluster is declared
        self.assertTrue(rows)
        for row in rows:
            self.assertEqual(row[2], "out-of-scope", row[0])
            self.assertIn("boundary:", row[5], row[0])

    def test_drift_fails_ci(self) -> None:
        drifted = self.matrix.replace("RS_TEST_00001", "RS_TEST_00002", 1)
        errors, _ = self.scan(matrix=drifted)
        # @scenario quality/safety-traceability#Drift fails CI
        self.assertTrue(errors)
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(
            encoding="utf-8")
        self.assertIn("python3 cmake/check_safety_traceability.py", validate)
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        self.assertIn("check_safety_traceability.py", ci)

    def test_clean_tree_passes(self) -> None:
        errors, counts = self.scan()
        # @scenario quality/safety-traceability#Clean tree passes
        self.assertEqual(errors, [])
        self.assertEqual(sum(counts.values()), 3)
        result = subprocess.run(
            [sys.executable, str(SAFETY_GATE), "--root", str(REPO_ROOT)],
            capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("rows (", result.stdout)

    def test_the_gate_needs_no_build(self) -> None:
        safety = self.root / "docs" / "safety"
        safety.mkdir(parents=True)
        (safety / "rs-safety-r24-11.tsv").write_text(
            self.catalog, encoding="utf-8")
        (safety / "traceability.md").write_text(
            self.matrix, encoding="utf-8")
        result = subprocess.run(
            [sys.executable, str(SAFETY_GATE), "--root", str(self.root)],
            capture_output=True, text=True, timeout=60, cwd=self.root)
        # @scenario quality/safety-traceability#The gate needs no build
        self.assertFalse((self.root / "build").exists())
        self.assertFalse((self.root / "CMakeCache.txt").exists())
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("3 rows (supported 1, partial 1, not-implemented 1, out-of-scope 0)",
                      result.stdout)

    def test_partial_row_without_owner_fails(self) -> None:
        matrix = self.matrix.replace("| platform-team | 2027-03-31 |",
                                     "| - | 2027-03-31 |", 1)
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Partial row without an owner fails
        self.assertTrue(any("without an owner" in error for error in errors), errors)

    def test_unclosed_gap_without_owner_fails(self) -> None:
        matrix = self.matrix.replace(
            "closing: some-change | platform-team | 2027-03-31 |",
            "closing: some-change | - | 2027-03-31 |", 1)
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Unclosed gap without an owner fails
        self.assertTrue(any("without an owner" in error for error in errors), errors)

    def test_expired_target_date_fails(self) -> None:
        matrix = self.matrix.replace(
            "| platform-team | 2027-03-31 |", "| platform-team | 2020-01-01 |", 1)
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#An expired target date fails
        self.assertTrue(any("target date 2020-01-01 has passed" in error
                            for error in errors), errors)

    def test_accepted_deviation_replaces_the_row(self) -> None:
        matrix = self.matrix.replace(
            "| RS_TEST_00003 | Gap | not-implemented | - | - | closing: some-change | platform-team | 2027-03-31 |",
            "| RS_TEST_00003 | Gap | not-implemented | - | - | deviation: accepted | - | - |")
        errors, _ = self.scan(matrix=matrix)
        # @scenario quality/safety-traceability#Accepted deviation replaces the row
        self.assertEqual(errors, [])

    def test_dated_open_row_passes(self) -> None:
        errors, counts = self.scan()
        # @scenario quality/safety-traceability#A dated row that is still open passes
        self.assertEqual(errors, [])
        self.assertEqual(counts["partial"], 1)
        self.assertEqual(counts["not-implemented"], 1)
        self.assertGreaterEqual(sum(counts.values()), 3)




def _load_coverage_report():
    spec = importlib.util.spec_from_file_location(
        "coverage_report_under_test", COVERAGE_REPORT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def _load_check_ratchet():
    spec = importlib.util.spec_from_file_location(
        "check_ratchet_under_test", CHECK_RATCHET)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class CoverageGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self.coverage = _load_coverage_report()
        self.ratchet = _load_check_ratchet()
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def duplicated_coverage_floors(self, root: Path) -> list[str]:
        floors = []
        for line in (root / "quality" / "ratchet.tsv").read_text(
                encoding="utf-8").splitlines():
            if not line.startswith("coverage."):
                continue
            cells = line.split("\t")
            floors.append((cells[0], cells[1], cells[2]))
        duplicates = []
        for relative in ("scripts/validate.sh", "cmake/Coverage.cmake",
                         "CMakeLists.txt", ".github/workflows/ci.yml"):
            path = root / relative
            if not path.is_file():
                continue
            text = path.read_text(encoding="utf-8")
            for gate, scope, floor in floors:
                if floor in text:
                    duplicates.append(
                        f"{relative}: {gate} {scope} duplicated value {floor}")
        return duplicates

    def test_suite_supervisor_contributes_coverage(self) -> None:
        helper = (REPO_ROOT / "src" / "exec" / "coverage_flush.hpp").read_text(
            encoding="utf-8")
        supervisor = (REPO_ROOT / "src" / "exec" / "suite" /
                      "suite_supervisor.cpp").read_text(encoding="utf-8")
        # @scenario quality/coverage#Suite supervisor contributes coverage
        self.assertIn('extern "C" void __gcov_dump(void);', helper)
        self.assertIn("coverage_flush();", helper)
        self.assertIn("_exit(code);", helper)
        self.assertIn('#include "../coverage_flush.hpp"', supervisor)
        self.assertIn("child_exit(", supervisor)

    def test_application_setup_contributes_coverage(self) -> None:
        launch = (REPO_ROOT / "src" / "exec" / "control" /
                  "execution_manager_launch.cpp").read_text(encoding="utf-8")
        # @scenario quality/coverage#Application setup contributes coverage
        self.assertIn('#include "../coverage_flush.hpp"', launch)
        self.assertGreaterEqual(launch.count("detail::coverage_flush();"), 2)
        setup = launch.split("void apply_child_setup(", 1)[1].split(
            "/// @brief Replace the child image", 1)[0]
        self.assertIn("detail::coverage_flush();", setup)
        self.assertIn("detail::coverage_flush();",
                      setup.split("apply_child_privileged_setup", 1)[1])
        launch_body = launch.split("void launch_application_child(", 1)[1].split(
            "struct HandshakeResult", 1)[0]
        self.assertLess(launch_body.index("apply_child_setup("),
                        launch_body.index("exec_child("))
        self.assertIn("::execvp", launch)

    def test_non_coverage_builds_are_unaffected(self) -> None:
        helper = (REPO_ROOT / "src" / "exec" / "coverage_flush.hpp").read_text(
            encoding="utf-8")
        # @scenario quality/coverage#Non-coverage builds are unaffected
        declaration = helper.split('extern "C"', 1)[1].split("#endif", 1)[0]
        self.assertIn('#if defined(NEXIGEN_ENABLE_COVERAGE)', helper)
        self.assertIn("__gcov_dump(void);", declaration)
        function = helper.split("inline void coverage_flush() noexcept {", 1)[1]
        body = function.split("}", 1)[0]
        self.assertIn("#if defined(NEXIGEN_ENABLE_COVERAGE)", body)
        self.assertIn("__gcov_dump();", body)
        self.assertLess(body.index("__gcov_dump();"), body.index("#endif"))
        self.assertNotIn("else", body)

    def test_hardware_glue_is_isolated(self) -> None:
        hw = str(REPO_ROOT / "tools" / "nexigen-canrx-hw" / "main.cpp")
        sw = str(REPO_ROOT / "tools" / "nexigen-metricsd" / "main.cpp")
        counts = {(hw, 1): 1, (hw, 2): 0, (sw, 1): 1}
        with contextlib.redirect_stdout(io.StringIO()):
            _hit, _total, _bh, _bt, totals, _branches = self.coverage.summarize(
                counts, {}, str(REPO_ROOT))
        # @scenario quality/coverage#Hardware glue is isolated
        self.assertIn("tools-hw", totals)
        self.assertIn("tools", totals)
        self.assertEqual(totals["tools-hw"][0], 2)
        self.assertEqual(totals["tools"][0], 1)

    def test_coverable_tools_keep_their_own_floor(self) -> None:
        rows = {}
        for line in (REPO_ROOT / "quality" / "ratchet.tsv").read_text(
                encoding="utf-8").splitlines():
            if not line or line.startswith("#"):
                continue
            cells = line.split("\t")
            rows[(cells[0], cells[1])] = float(cells[2])
        # @scenario quality/coverage#Coverable tools keep their own floor
        self.assertIn(("coverage.module", "tools"), rows)
        self.assertIn(("coverage.module", "tools-hw"), rows)
        self.assertIn(("coverage.module.com", "tools"), rows)
        coverage_cmake = (REPO_ROOT / "cmake" / "Coverage.cmake").read_text(
            encoding="utf-8")
        self.assertIn("tools tools-hw", coverage_cmake)
        self.assertIn(r"coverage\\.module\\.com", coverage_cmake)

    def test_daemon_entry_point_tests_run_under_coverage(self) -> None:
        coverage_cmake = (REPO_ROOT / "cmake" / "Coverage.cmake").read_text(
            encoding="utf-8")
        # @scenario quality/coverage#Daemon entry-point tests run under coverage
        self.assertIn("--test-dir ${CMAKE_BINARY_DIR}", coverage_cmake)
        self.assertIn("--output-on-failure", coverage_cmake)
        self.assertIn("nexigen_.*_tests", coverage_cmake)
        self.assertIn("nexigen_can_tool_cli", coverage_cmake)
        for tool in ("exec", "chronod", "phmd", "sm", "em", "logd", "metricsd",
                     "traced", "recd", "export", "canrx", "cantx", "canmon",
                     "canvbus", "observe", "metrics_bridge", "host_facts"):
            self.assertIn(tool, coverage_cmake)

    def test_hardware_only_tests_stay_declared(self) -> None:
        coverage_cmake = (REPO_ROOT / "cmake" / "Coverage.cmake").read_text(
            encoding="utf-8")
        exclusions_text = (REPO_ROOT / "cmake" / "coverage-exclusions.tsv").read_text(
            encoding="utf-8")
        entries, errors = self.coverage.parse_exclusions(exclusions_text)
        # @scenario quality/coverage#Hardware-only tests stay declared
        self.assertEqual(errors, [])
        self.assertTrue(entries)
        self.assertFalse(any("/tests/" in pattern or pattern.startswith("tests/")
                             for pattern, _reason in entries))
        self.assertIn("canrx", coverage_cmake)
        self.assertIn("cantx", coverage_cmake)
        tools_cmake = (REPO_ROOT / "tools" / "CMakeLists.txt").read_text(
            encoding="utf-8")
        for test_name in ("nexigen_canrx_hw_help", "nexigen_cantx_hw_help"):
            self.assertIn(test_name, tools_cmake)

    def test_unbuilt_file_is_not_scored(self) -> None:
        source_dir = self.root
        built = source_dir / "src" / "core" / "built.cpp"
        unbuilt = source_dir / "src" / "core" / "unbuilt.cpp"
        built.parent.mkdir(parents=True)
        built.write_text("int built() { return 1; }\n", encoding="utf-8")
        unbuilt.write_text("int unbuilt() { return 1; }\n", encoding="utf-8")
        database = self.root / "compile_commands.json"
        database.write_text(json.dumps([{"file": str(built)}]), encoding="utf-8")
        compiled = self.coverage.load_compile_commands(str(database), str(source_dir))
        # @scenario quality/coverage#An unbuilt file is not scored
        self.assertEqual(compiled, {str(built.resolve())})
        counts = {(str(built.resolve()), 1): 1}
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            self.coverage.summarize(counts, {}, str(source_dir))
        self.assertNotIn("unbuilt.cpp", captured.getvalue())

    def test_exclusion_is_visible(self) -> None:
        entries, errors = self.coverage.parse_exclusions(
            "# path-glob\treason\nsrc/core/excluded.cpp\tdeclared fixture\n")
        self.assertEqual(errors, [])
        path = str(self.root / "src" / "core" / "excluded.cpp")
        counts = {(path, 1): 0, (path, 2): 0}
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            excluded = self.coverage.report_exclusions(
                counts, {}, set(), set(), entries, str(self.root))
        output = captured.getvalue()
        # @scenario quality/coverage#Exclusion is visible
        self.assertEqual(excluded, 2)
        self.assertIn("excluded: 1 file(s), 2 line(s)", output)
        self.assertIn("declared fixture", output)

    def test_local_and_ci_agree(self) -> None:
        validate = (REPO_ROOT / "scripts" / "validate.sh").read_text(
            encoding="utf-8")
        ci = (REPO_ROOT / ".github" / "workflows" / "ci.yml").read_text(
            encoding="utf-8")
        # @scenario quality/coverage#Local and CI agree
        # @scenario quality/definition-of-done#Parity holds
        self.assertIn('NEXIGEN_COVERAGE_RATCHET="$ROOT/quality/ratchet.tsv"', validate)
        self.assertGreaterEqual(
            ci.count('NEXIGEN_COVERAGE_RATCHET="$PWD/quality/ratchet.tsv"'), 2)
        self.assertIn("--tier coverage", validate)
        self.assertIn("--tier coverage-com", validate)
        self.assertIn("--target coverage", validate)
        self.assertIn("--target coverage", ci)

    def test_duplicated_floor_is_rejected(self) -> None:
        # @scenario quality/coverage#Duplicated floor is rejected
        # @scenario quality/definition-of-done#Drift is rejected
        self.assertEqual(self.duplicated_coverage_floors(REPO_ROOT), [])
        for relative in ("scripts/validate.sh", ".github/workflows/ci.yml"):
            text = (REPO_ROOT / relative).read_text(encoding="utf-8")
            self.assertNotIn("NEXIGEN_COVERAGE_FAIL_UNDER=", text)
            self.assertNotIn("--fail-under ", text)
        for index, relative in enumerate((
                "scripts/validate.sh", "cmake/Coverage.cmake",
                "CMakeLists.txt", ".github/workflows/ci.yml")):
            case_root = self.root / f"duplicate-{index}"
            (case_root / "quality").mkdir(parents=True)
            (case_root / "quality" / "ratchet.tsv").write_text(
                "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
                "coverage.module\tcore\t97.6\t97.6\t-\t-\n",
                encoding="utf-8")
            path = case_root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("coverage floor 97.6\n", encoding="utf-8")
            duplicates = self.duplicated_coverage_floors(case_root)
            self.assertTrue(duplicates, relative)
            diagnostic = "\n".join(duplicates)
            self.assertIn(relative, diagnostic)
            self.assertIn("coverage.module", diagnostic)
            self.assertIn("core", diagnostic)
            self.assertIn("97.6", diagnostic)

    def test_branch_coverage_below_floor_fails(self) -> None:
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            failed = self.coverage.evaluate(
                types.SimpleNamespace(fail_under=0.0), 90, 100, 40, 100,
                {"core": [100, 90]}, {"core": [100, 40]}, [], [], [("core", 80.0)], {})
        # @scenario quality/coverage#Branch coverage below its floor fails
        self.assertTrue(failed)
        self.assertIn("module 'core' branch coverage is 40.0%", captured.getvalue())
        self.assertIn("80.0%", captured.getvalue())

    def test_branch_data_unavailable_fails(self) -> None:
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            failed = self.coverage.evaluate(
                types.SimpleNamespace(fail_under=0.0), 90, 100, 0, 0,
                {"core": [100, 90]}, {}, [], [], [("core", 80.0)], {})
        # @scenario quality/coverage#Branch data is unavailable
        self.assertTrue(failed)
        self.assertIn("module 'core' has no branch data", captured.getvalue())

    def test_viewer_tests_run(self) -> None:
        coverage_cmake = (REPO_ROOT / "cmake" / "Coverage.cmake").read_text(
            encoding="utf-8")
        # @scenario quality/coverage#Viewer tests run
        for viewer in ("canview", "logview", "videoview"):
            self.assertIn(f"nexigen_{viewer}_tests", coverage_cmake)
        self.assertIn(r"nexigen_(canview|logview|videoview)_.*", coverage_cmake)
        self.assertIn("nexigen_logview_transport_tests", coverage_cmake)
        self.assertIn("nexigen_videoview_transport_tests", coverage_cmake)

    def test_excluded_gui_layer_is_declared(self) -> None:
        text = (REPO_ROOT / "cmake" / "coverage-exclusions.tsv").read_text(
            encoding="utf-8")
        entries, errors = self.coverage.parse_exclusions(text)
        self.assertEqual(errors, [])
        gui = [(pattern, reason) for pattern, reason in entries
               if "window" in pattern or "splash_image" in pattern]
        # @scenario quality/coverage#Excluded GUI layer is declared
        self.assertTrue(gui)
        for pattern, reason in gui:
            self.assertIn("OpenGL window", reason, pattern)
        path = str(self.root / "tools" / "nexigen-canview" / "ui" /
                   "main_window.cpp")
        counts = {(path, 1): 0, (path, 2): 0}
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            self.coverage.report_exclusions(
                counts, {}, set(), set(), entries, str(self.root))
        self.assertIn("excluded: 1 file(s), 2 line(s)", captured.getvalue())
        self.assertIn("requires an OpenGL window", captured.getvalue())

    def test_viewer_below_floor_fails(self) -> None:
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            failed = self.coverage.evaluate(
                types.SimpleNamespace(fail_under=0.0), 90, 100, 0, 0,
                {"canview": [100, 50]}, {}, [("canview", 91.0)], [], [], {})
        # @scenario quality/coverage#A viewer below its floor fails
        self.assertTrue(failed)
        self.assertIn("module 'canview' is 50.0%", captured.getvalue())
        self.assertIn("91.0%", captured.getvalue())

    def test_execution_manager_stays_above_gate(self) -> None:
        rows = {}
        for line in (REPO_ROOT / "quality" / "ratchet.tsv").read_text(
                encoding="utf-8").splitlines():
            if not line.startswith("coverage.module"):
                continue
            cells = line.split("\t")
            rows[(cells[0], cells[1])] = float(cells[2])
        # @scenario quality/coverage#ExecutionManager stays above the gate
        self.assertIn(("coverage.module", "exec"), rows)
        self.assertIn(("coverage.module.com", "exec"), rows)
        self.assertGreater(rows[("coverage.module", "exec")], 90.0)
        self.assertGreater(rows[("coverage.module.com", "exec")], 90.0)
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            failed = self.coverage.evaluate(
                types.SimpleNamespace(fail_under=0.0), 90, 100, 0, 0,
                {"exec": [100, 96]}, {}, [("exec", 96.0)], [], [], {})
        self.assertFalse(failed)
        self.assertEqual(captured.getvalue(), "")

    def test_lowered_floor_without_adr_rejected(self) -> None:
        header = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
        baseline, errors = self.ratchet.parse(
            header + "coverage.module\texec\t96.2\t96.2\t-\t-\n", self.root)
        self.assertEqual(errors, [])
        current, errors = self.ratchet.parse(
            header + "coverage.module\texec\t95.0\t95.0\t-\t-\n", self.root)
        self.assertEqual(errors, [])
        errors = self.ratchet.compare(current, baseline, self.root)
        # @scenario quality/coverage#A lowered floor without an ADR is rejected
        self.assertTrue(any("coverage.module exec" in error and "96.2" in error and
                            "95" in error and "without an ADR" in error
                            for error in errors), errors)

    def test_recorded_decision_permits_new_floor(self) -> None:
        header = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
        baseline, errors = self.ratchet.parse(
            header + "coverage.module\texec\t96.2\t96.2\t-\t-\n", self.root)
        self.assertEqual(errors, [])
        adr = self.root / "docs" / "adr" / "0010-coverage-decrease.md"
        adr.parent.mkdir(parents=True)
        adr.write_text("# ADR 0010\n- **Status:** Accepted\n"
                       "Lowers coverage.module for exec with recorded measured value.\n",
                       encoding="utf-8")
        current, errors = self.ratchet.parse(
            header + "coverage.module\texec\t95.0\t95.0\t-\t"
            "0010-coverage-decrease.md\n", self.root)
        self.assertEqual(errors, [])
        errors = self.ratchet.compare(current, baseline, self.root)
        # @scenario quality/coverage#A recorded decision permits the new floor
        self.assertEqual(errors, [])




def _load_viewer_duplication():
    spec = importlib.util.spec_from_file_location(
        "check_viewer_duplication",
        REPO_ROOT / "cmake" / "check_viewer_duplication.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ViewerCommonGateTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def _write(self, root: Path, relative: str, text: str) -> Path:
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path

    def test_headless_builds_stay_gui_free(self) -> None:
        for viewer, option in (("nexigen-canview", "NEXIGEN_CANVIEW_GUI"),
                               ("nexigen-logview", "NEXIGEN_LOGVIEW_GUI"),
                               ("nexigen-videoview", "NEXIGEN_VIDEOVIEW_GUI")):
            text = (REPO_ROOT / "tools" / viewer / "CMakeLists.txt").read_text(
                encoding="utf-8")
            prefix = text.split(f"if({option})", 1)[0]
            code = "\n".join(line for line in prefix.splitlines()
                              if not line.lstrip().startswith("#"))
            for token in ("nexigen_viewer_common_ui", "nexigen_imgui",
                          "nexigen_glfw", "PNG::PNG", "OpenGL", "X11"):
                self.assertNotIn(token, code, f"{viewer}: {token}")
        viewer_common = (REPO_ROOT / "tools" / "viewer-common" /
                         "CMakeLists.txt").read_text(encoding="utf-8")
        # @scenario quality/viewer-common#Headless builds stay GUI-free
        self.assertIn("target_link_libraries(nexigen_viewer_common PUBLIC nexigen_core)",
                      viewer_common)
        self.assertIn("target_link_libraries(nexigen_viewer_common_tests PRIVATE "
                      "nexigen_viewer_common)", viewer_common)

    def test_gui_part_built_only_with_a_viewer(self) -> None:
        text = (REPO_ROOT / "tools" / "viewer-common" /
                "CMakeLists.txt").read_text(encoding="utf-8")
        # @scenario quality/viewer-common#The GUI part is built only with a viewer
        guard = "if((NEXIGEN_BUILD_CANVIEW AND NEXIGEN_CANVIEW_GUI)"
        self.assertIn(guard, text)
        ui_block = text.split(guard, 1)[1]
        self.assertIn("add_library(nexigen_viewer_common_ui STATIC", ui_block)
        for viewer, option in (("nexigen-canview", "NEXIGEN_CANVIEW_GUI"),
                               ("nexigen-logview", "NEXIGEN_LOGVIEW_GUI")):
            viewer_text = (REPO_ROOT / "tools" / viewer /
                           "CMakeLists.txt").read_text(encoding="utf-8")
            prefix = viewer_text.split(f"if({option})", 1)[0]
            gui = viewer_text.split(f"if({option})", 1)[1]
            self.assertNotIn("nexigen_viewer_common_ui", prefix, viewer)
            self.assertIn("nexigen_viewer_common_ui", gui, viewer)

    def test_a_viewer_no_longer_carries_the_theme(self) -> None:
        viewer_themes = list((REPO_ROOT / "tools").glob(
            "nexigen-*/ui/theme.*")) + list((REPO_ROOT / "tools").glob(
                "nexigen-*/ui/theme.cpp"))
        viewer_themes += list((REPO_ROOT / "tools").glob("nexigen-*/ui/theme.hpp"))
        # @scenario quality/viewer-common#A viewer no longer carries the theme
        self.assertEqual(viewer_themes, [])
        self.assertTrue((REPO_ROOT / "tools" / "viewer-common" / "src" /
                         "theme.cpp").is_file())
        self.assertTrue((REPO_ROOT / "tools" / "viewer-common" / "include" /
                         "nexigen" / "viewer" / "theme.hpp").is_file())

    def test_resource_guard_has_one_implementation(self) -> None:
        definitions = []
        for path in (REPO_ROOT / "tools").rglob("*"):
            if path.suffix not in (".cpp", ".hpp") or not path.is_file():
                continue
            if "ResourceGuard::observe(" in path.read_text(encoding="utf-8",
                                                           errors="ignore"):
                definitions.append(path.relative_to(REPO_ROOT).as_posix())
        # @scenario quality/viewer-common#The resource guard has one implementation
        self.assertEqual(definitions, ["tools/viewer-common/src/resource_guard.cpp"])
        for viewer in ("nexigen-canview", "nexigen-logview", "nexigen-videoview"):
            sources = [path for path in (REPO_ROOT / "tools" / viewer).rglob("*")
                       if path.suffix in (".cpp", ".hpp") and path.is_file()]
            text = "\n".join(path.read_text(encoding="utf-8", errors="ignore")
                             for path in sources)
            self.assertIn("ResourceGuard", text, viewer)

    def test_splash_rendering_is_written_once(self) -> None:
        definitions = []
        for path in (REPO_ROOT / "tools").rglob("*.cpp"):
            if not path.is_file():
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            if re.search(r"\bvoid\s+draw_splash\s*\(", text):
                definitions.append(path.relative_to(REPO_ROOT).as_posix())
        # @scenario quality/viewer-common#Splash rendering is written once
        self.assertEqual(definitions, ["tools/viewer-common/src/splash_image.cpp"])
        self.assertTrue((REPO_ROOT / "tools" / "viewer-common" / "assets" /
                         "nexigen_splash.png").is_file())

    def test_shared_layer_has_no_viewer_dependency(self) -> None:
        forbidden = ("nexigen::canview", "nexigen::logview", "nexigen::videoview",
                     "nexigen-canview", "nexigen-logview", "nexigen-videoview")
        # @scenario quality/viewer-common#The shared layer has no viewer dependency
        for path in (REPO_ROOT / "tools" / "viewer-common").rglob("*"):
            if not path.is_file():
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            for token in forbidden:
                self.assertNotIn(token, text, f"{path}: {token}")

    def test_windows_remain_viewer_specific(self) -> None:
        windows = sorted((REPO_ROOT / "tools").glob("nexigen-*/ui/*window.cpp"))
        # @scenario quality/viewer-common#Windows remain viewer-specific
        self.assertEqual([path.relative_to(REPO_ROOT).as_posix() for path in windows],
                         ["tools/nexigen-canview/ui/canview_window.cpp",
                          "tools/nexigen-logview/ui/logview_window.cpp",
                          "tools/nexigen-videoview/ui/videoview_window.cpp"])
        self.assertFalse(list((REPO_ROOT / "tools" / "viewer-common").rglob(
            "*window*")))

    def _duplication_fixture(self, *, copy: bool = False, viewer: str = "nexigen-canview"):
        root = self.root
        self._write(root, "tools/viewer-common/CMakeLists.txt", "add_library(c)\n")
        self._write(root, "tools/viewer-common/include/nexigen/viewer/theme.hpp",
                    "#pragma once\n")
        self._write(root, "tools/viewer-common/src/theme.cpp", "void f() {}\n")
        self._write(root, f"tools/{viewer}/CMakeLists.txt", "add_executable(a)\n")
        if copy:
            self._write(root, f"tools/{viewer}/ui/theme.cpp", "void f() {}\n")
        return root

    def test_a_copied_file_fails_the_check(self) -> None:
        module = _load_viewer_duplication()
        root = self._duplication_fixture(copy=True)
        exceptions = {("nexigen-canview", "CMakeLists.txt"): "per-viewer build file"}
        errors = module.scan(root, exceptions)
        # @scenario quality/viewer-common#A copied file fails the check
        self.assertTrue(any("tools/nexigen-canview/ui/theme.cpp" in error and
                            "tools/viewer-common/src/theme.cpp" in error
                            for error in errors), errors)

    def test_an_exception_is_recorded(self) -> None:
        module = _load_viewer_duplication()
        root = self._duplication_fixture(copy=True)
        exceptions_text = (
            "# viewer\tpath\treason\n"
            "nexigen-canview\tCMakeLists.txt\tper-viewer build file\n"
            "nexigen-canview\tui/theme.cpp\tintentional fixture copy\n")
        exceptions, parse_errors = module.parse_exceptions(exceptions_text)
        # @scenario quality/viewer-common#An exception is recorded
        self.assertEqual(parse_errors, [])
        self.assertEqual(module.scan(root, exceptions), [])
        _bad, errors = module.parse_exceptions(
            "# viewer\tpath\treason\n"
            "nexigen-canview\tCMakeLists.txt\t\n")
        self.assertTrue(any("needs a reason" in error for error in errors), errors)

    def test_a_new_viewer_follows_the_recipe(self) -> None:
        recipe = (REPO_ROOT / "docs" / "agents" /
                  "monitor-tool-recipe.md").read_text(encoding="utf-8")
        # @scenario quality/viewer-common#A new viewer follows the recipe
        self.assertIn("tools/viewer-common", recipe)
        self.assertIn("Do not add", recipe)
        self.assertIn("check_viewer_duplication.py", recipe)
        module = _load_viewer_duplication()
        root = self._duplication_fixture(copy=True, viewer="nexigen-demo")
        errors = module.scan(
            root, {("nexigen-demo", "CMakeLists.txt"): "fixture build file"})
        self.assertTrue(any("tools/nexigen-demo/ui/theme.cpp" in error
                            for error in errors), errors)

    def test_golden_pane_lists_pin_each_viewer(self) -> None:
        expected = {
            "nexigen-canview": [
                ("Toolbar", "draw_toolbar"),
                ("Channels & CANopen", "draw_channels"),
                ("Inspector", "draw_inspector"),
                ("Status", "draw_status"),
                ("Heatmap", "draw_heatmap"),
            ],
            "nexigen-logview": [
                ("Toolbar", "draw_global_toolbar"),
                ("Sources", "draw_sources"),
                ("Workspace", "draw_workspace"),
                ("Inspector", "draw_inspector"),
                ("Minimap", "draw_minimap"),
                ("Status", "draw_status"),
            ],
            "nexigen-videoview": [
                ("Streams", "draw_stream_list"),
                ("Video", "draw_video"),
                ("Controls", "draw_controls"),
                ("Stats", "draw_stats"),
            ],
        }
        for viewer, panes in expected.items():
            text = (REPO_ROOT / "tools" / viewer / "ui" /
                    "pane_table.cpp").read_text(encoding="utf-8")
            pairs = re.findall(r'\{"([^"]+)",\s*"([^"]+)"\}', text)
            # @scenario quality/viewer-common#Golden pane lists pin each viewer's fixed panes
            self.assertEqual(pairs, panes, viewer)
            self.assertTrue((REPO_ROOT / "tools" / viewer / "tests" /
                             "pane_list_test.cpp").is_file(), viewer)
        for viewer, test_name in (("nexigen-canview", "nexigen_canview_tests"),
                                  ("nexigen-logview", "nexigen_logview_tests"),
                                  ("nexigen-videoview", "nexigen_videoview_tests")):
            cmake = (REPO_ROOT / "tools" / viewer / "CMakeLists.txt").read_text(
                encoding="utf-8")
            self.assertIn(f"add_test(NAME {test_name}", cmake)

    def test_fixed_pane_titles_come_from_the_pane_table(self) -> None:
        expected_ids = {
            "nexigen-canview": ("draw_toolbar", "draw_channels", "draw_inspector",
                                "draw_status", "draw_heatmap"),
            "nexigen-logview": ("draw_global_toolbar", "draw_sources",
                                "draw_workspace", "draw_inspector", "draw_minimap",
                                "draw_status"),
            "nexigen-videoview": ("draw_stream_list", "draw_video", "draw_controls",
                                  "draw_stats"),
        }
        for viewer, ids in expected_ids.items():
            sources = "\n".join(
                path.read_text(encoding="utf-8", errors="ignore")
                for path in (REPO_ROOT / "tools" / viewer / "ui").rglob("*.cpp"))
            # @scenario quality/viewer-common#Fixed pane titles and dock names come from the pane table
            self.assertIn("pane_label", sources, viewer)
            self.assertIn("pane_specs", sources, viewer)
            for pane_id in ids:
                self.assertIn(pane_id, sources, f"{viewer}: {pane_id}")
        recipe = (REPO_ROOT / "docs" / "agents" /
                  "monitor-tool-recipe.md").read_text(encoding="utf-8")
        self.assertIn("pane_label()", recipe)
        for script in ("ui_splash_test.sh", "ui_actions_test.sh",
                       "ui_input_test.sh"):
            self.assertTrue((REPO_ROOT / "tools" / "nexigen-logview" / "tests" /
                             script).is_file(), script)


if __name__ == "__main__":
    unittest.main()
