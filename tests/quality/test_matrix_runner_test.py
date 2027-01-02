#!/usr/bin/env python3
"""Contract tests for the sequential full test matrix runner.

Stub `cmake`/`ctest` executables on PATH record ordered start/end markers and
can fail selected steps, so these tests need no compiler or build tree.
"""

from __future__ import annotations

import json
import os
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNNER = REPO_ROOT / "cmake" / "run_test_matrix.py"
COMMITTED_MANIFEST = REPO_ROOT / "quality" / "test-matrix.tsv"
CONFIGS = [
    "debug-nocom",
    "debug-com",
    "release-nocom",
    "release-com",
    "tsan-nocom",
    "tsan-com",
    "asan-nocom",
    "asan-com",
]
ASAN_ENV = {
    "ASAN_OPTIONS": "detect_leaks=1:abort_on_error=1",
    "UBSAN_OPTIONS": "halt_on_error=1:print_stacktrace=1:print_summary=1",
}
HEADER = "# config\tcom\tbuild_type\tcmake_args\tctest_env"
EXPECTED_ROWS = [
    ("debug-nocom", "OFF", "Debug", "-DNEXIGEN_ENABLE_FAULT_INJECTION=ON", "-"),
    ("debug-com", "ON", "Debug", "-DNEXIGEN_ENABLE_FAULT_INJECTION=ON", "-"),
    ("release-nocom", "OFF", "Release",
     "-DNEXIGEN_NATIVE_ARCH=ON -DNEXIGEN_STRICT_LATENCY_TESTS=ON", "-"),
    ("release-com", "ON", "Release",
     "-DNEXIGEN_NATIVE_ARCH=ON -DNEXIGEN_STRICT_LATENCY_TESTS=ON", "-"),
    ("tsan-nocom", "OFF", "RelWithDebInfo", "-DNEXIGEN_ENABLE_TSAN=ON", "-"),
    ("tsan-com", "ON", "RelWithDebInfo", "-DNEXIGEN_ENABLE_TSAN=ON", "-"),
    ("asan-nocom", "OFF", "Debug", "-DNEXIGEN_ENABLE_ASAN=ON",
     "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;"
     "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1"),
    ("asan-com", "ON", "Debug", "-DNEXIGEN_ENABLE_ASAN=ON",
     "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;"
     "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1"),
]

STUB_TEMPLATE = """#!{python}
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


if tool == "cmake":
    if "--build" in argv:
        step = "build"
        build_dir = arg_after("--build")
    else:
        step = "configure"
        build_dir = arg_after("-B")
elif tool == "ctest":
    step = "ctest"
    build_dir = arg_after("--test-dir")
else:
    sys.stderr.write("unknown stub tool " + tool + "\\n")
    sys.exit(127)
cell = Path(build_dir).name
log_path = Path(os.environ["STUB_LOG"])


def emit(record):
    with log_path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record) + "\\n")


def listed(name):
    return [item for item in os.environ.get(name, "").split(",") if item]


emit({{
    "event": "start",
    "tool": tool,
    "step": step,
    "cell": cell,
    "args": argv,
    "asan": os.environ.get("ASAN_OPTIONS"),
    "ubsan": os.environ.get("UBSAN_OPTIONS"),
}})
time.sleep(float(os.environ.get("STUB_SLEEP", "0.01")))

rc = 0
if cell + ":" + step in listed("STUB_FAIL"):
    rc = 8 if step == "ctest" else 1
    if step == "ctest":
        print("33% tests passed, 2 tests failed out of 3")
    else:
        print("stub " + step + " failure for " + cell)
elif step == "ctest":
    if cell in listed("STUB_MISSING_SUMMARY"):
        print("Test project /tmp/stub")
        print("1/3 Test #1: a .............................   Passed    0.01 sec")
    elif cell in listed("STUB_ZERO_TESTS"):
        print("Test project /tmp/stub")
        print("100% tests passed, 0 tests failed out of 0")
    elif cell in listed("STUB_SKIP_CELLS"):
        print("Test project /tmp/stub")
        print("1/3 Test #1: a .............................   Passed    0.01 sec")
        print("2/3 Test #2: b .............................   Passed    0.01 sec")
        print("3/3 Test #3: c .............................***Skipped   0.01 sec")
        print("")
        print("100% tests passed, 0 tests failed out of 3")
        print("")
        print("The following tests did not run:")
        print("\\t3 - c (Skipped)")
    else:
        print("Test project /tmp/stub")
        print("1/3 Test #1: a .............................   Passed    0.01 sec")
        print("2/3 Test #2: b .............................   Passed    0.01 sec")
        print("3/3 Test #3: c .............................   Passed    0.01 sec")
        print("")
        print("100% tests passed, 0 tests failed out of 3")
else:
    print("stub " + step + " ok for " + cell)

emit({{"event": "end", "tool": tool, "step": step, "cell": cell, "rc": rc}})
sys.exit(rc)
"""


def write_stubs(bin_dir: Path) -> None:
    bin_dir.mkdir(parents=True, exist_ok=True)
    script = STUB_TEMPLATE.format(python=sys.executable)
    for name in ("cmake", "ctest"):
        path = bin_dir / name
        path.write_text(script, encoding="utf-8")
        path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


class MatrixFixture:
    def __init__(self, testcase: unittest.TestCase) -> None:
        self._temp = tempfile.TemporaryDirectory()
        testcase.addCleanup(self._temp.cleanup)
        base = Path(self._temp.name)
        self.root = base / "repo"
        (self.root / "quality").mkdir(parents=True)
        (self.root / "quality" / "test-matrix.tsv").write_text(
            COMMITTED_MANIFEST.read_text(encoding="utf-8"), encoding="utf-8")
        self.bin_dir = base / "bin"
        write_stubs(self.bin_dir)
        self.log = base / "stub-events.jsonl"
        self.build_root = base / "build-root"
        self.summary = self.build_root / "test-matrix-summary.tsv"

    def env(self, **extra: str) -> dict[str, str]:
        env = os.environ.copy()
        env.pop("ASAN_OPTIONS", None)
        env.pop("UBSAN_OPTIONS", None)
        env.pop("NEXIGEN_ICEORYX2_SOURCE_DIR", None)
        env["PATH"] = f"{self.bin_dir}{os.pathsep}{env.get('PATH', '')}"
        env["STUB_LOG"] = str(self.log)
        env.update(extra)
        return env

    def run(self, *args: str, **extra_env: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(RUNNER), "--root", str(self.root), *args],
            capture_output=True,
            text=True,
            env=self.env(**extra_env),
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

    def summary_rows(self) -> list[dict[str, str]]:
        lines = self.summary.read_text(encoding="utf-8").splitlines()
        header_cells = lines[0].lstrip("# ").split("\t")
        rows = []
        for line in lines[1:]:
            if not line.strip() or line.startswith("#"):
                continue
            cells = line.split("\t")
            if len(cells) != len(header_cells):
                raise AssertionError(f"bad summary row: {line!r}")
            rows.append(dict(zip(header_cells, cells)))
        return rows

    def write_manifest(self, text: str) -> None:
        (self.root / "quality" / "test-matrix.tsv").write_text(
            text, encoding="utf-8")


class MatrixRunnerTest(unittest.TestCase):
    def test_committed_manifest_has_exact_eight_rows(self) -> None:
        lines = COMMITTED_MANIFEST.read_text(encoding="utf-8").splitlines()
        self.assertEqual(lines[0], HEADER)
        rows = [tuple(line.split("\t")) for line in lines[1:] if line.strip()]
        self.assertEqual(rows, EXPECTED_ROWS)
        self.assertEqual(len(rows), 8)

        selftest = subprocess.run(
            [sys.executable, str(RUNNER), "--self-test"],
            capture_output=True, text=True, timeout=60)
        self.assertEqual(selftest.returncode, 0, selftest.stdout + selftest.stderr)
        self.assertIn("self-test: OK", selftest.stdout)

    def test_list_prints_eight_cells(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run("--list")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        listed = [line.split("\t")[0] for line in result.stdout.splitlines() if line]
        self.assertEqual(listed, CONFIGS)
        self.assertEqual(fixture.events(), [])

    def test_malformed_manifests_rejected(self) -> None:
        canonical = COMMITTED_MANIFEST.read_text(encoding="utf-8")
        cases = {
            "bad_header": (canonical.replace(HEADER, "# config\tcom", 1), "header"),
            "extra_column": (
                canonical.replace(
                    "debug-nocom\tOFF\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON\t-",
                    "debug-nocom\tOFF\tDebug\t-DNEXIGEN_ENABLE_FAULT_INJECTION=ON\t-\textra",
                    1,
                ),
                "5 tab-separated",
            ),
            "duplicate": (
                canonical + canonical.splitlines()[1] + "\n", "duplicate"),
            "missing": (
                "\n".join(
                    line for line in canonical.splitlines()
                    if not line.startswith("asan-com\t")
                ) + "\n",
                "missing required cell",
            ),
            "unknown": (
                canonical.replace("debug-nocom\t", "debug-mystery\t", 1),
                "unknown cell",
            ),
            "wrong_build_type": (
                canonical.replace("debug-nocom\tOFF\tDebug\t",
                                  "debug-nocom\tOFF\tRelease\t", 1),
                "build_type",
            ),
            "wrong_flag": (
                canonical.replace(
                    "tsan-com\tON\tRelWithDebInfo\t-DNEXIGEN_ENABLE_TSAN=ON\t-",
                    "tsan-com\tON\tRelWithDebInfo\t-DNEXIGEN_ENABLE_ASAN=ON\t-",
                    1,
                ),
                "cmake_args",
            ),
            "wrong_env": (
                canonical.replace(
                    "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1;"
                    "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1",
                    "ASAN_OPTIONS=detect_leaks=1:abort_on_error=1",
                    1,
                ),
                "ctest_env",
            ),
        }
        for name, (manifest, needle) in cases.items():
            with self.subTest(case=name):
                fixture = MatrixFixture(self)
                fixture.write_manifest(manifest)
                result = fixture.run("--dry-run")
                self.assertNotEqual(result.returncode, 0, result.stdout)
                self.assertIn(needle, result.stderr)
                self.assertEqual(fixture.events(), [])
                self.assertFalse(fixture.build_root.exists())

    def test_invalid_jobs_values_rejected(self) -> None:
        for value in ("0", "-1", "abc"):
            with self.subTest(value=value):
                fixture = MatrixFixture(self)
                result = fixture.run("--dry-run", "-j", value)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("positive integer", result.stderr)
                self.assertEqual(fixture.events(), [])

    def test_invalid_progress_interval_values_rejected(self) -> None:
        for value in ("0", "-1", "abc", "nan", "inf"):
            with self.subTest(value=value):
                fixture = MatrixFixture(self)
                result = fixture.run(
                    "--dry-run", "--progress-interval", value)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("progress interval must be a positive number",
                              result.stderr)
                self.assertEqual(fixture.events(), [])

    def test_progress_reports_cells_steps_heartbeats_and_not_run(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
            "--progress-interval", "0.01",
            STUB_FAIL="debug-com:configure",
            STUB_SLEEP="0.05",
        )
        self.assertNotEqual(result.returncode, 0)
        lines = result.stdout.splitlines()
        self.assertIn(
            "== test matrix: 8 cell(s), -j 64, sequential ==", lines)
        self.assertIn(
            "== [1/8] debug-nocom (COM=OFF, Debug) ==", lines)
        self.assertIn(
            "== [2/8] debug-com (COM=ON, Debug) ==", lines)
        self.assertIn(
            "== [8/8] asan-com (COM=ON, Debug) ==", lines)
        for step in ("configure", "build", "ctest"):
            self.assertTrue(any(
                f"[1/8 debug-nocom] {step} started" in line
                for line in lines), result.stdout)
            self.assertTrue(any(
                f"[1/8 debug-nocom] {step} still running (" in line
                for line in lines), result.stdout)
        self.assertTrue(any(
            "[1/8 debug-nocom] configure PASS (" in line for line in lines),
            result.stdout)
        self.assertTrue(any(
            "[2/8 debug-com] configure FAIL rc=1 (" in line
            for line in lines), result.stdout)
        self.assertIn("  NOT RUN asan-com", lines)
        self.assertLess(
            lines.index("== [1/8] debug-nocom (COM=OFF, Debug) =="),
            lines.index("  PASS debug-nocom"),
        )
        self.assertLess(
            lines.index("== [8/8] asan-com (COM=ON, Debug) =="),
            lines.index("== summary =="),
        )

    def test_success_runs_all_cells_sequentially_with_default_jobs(self) -> None:
        fixture = MatrixFixture(self)
        # Real run with default jobs (must be 64) and one skipped test.
        result = fixture.run(
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
            STUB_SKIP_CELLS="tsan-com",
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertTrue(fixture.build_root.is_dir())

        events = fixture.events()
        starts = [event for event in events if event["event"] == "start"]
        ends = [event for event in events if event["event"] == "end"]
        self.assertEqual(len(starts), len(ends))
        expected_sequence = [
            (config, step)
            for config in CONFIGS
            for step in ("configure", "build", "ctest")
        ]
        # @scenario quality/definition-of-done#All eight cells run one at a time
        self.assertEqual(
            [(event["cell"], event["step"]) for event in starts],
            expected_sequence,
        )
        # No process overlaps: every start sees no active cell, every end
        # closes the one active cell, and events strictly alternate.
        active: tuple[str, str] | None = None
        for event in events:
            key = (str(event["cell"]), str(event["step"]))
            if event["event"] == "start":
                self.assertIsNone(active, f"overlap at {key}")
                active = key
            else:
                self.assertEqual(active, key)
                active = None
        self.assertIsNone(active)

        by_cell_step = {
            (str(event["cell"]), str(event["step"])): event for event in starts
        }
        for config, com, build_type, cmake_args, env_text in EXPECTED_ROWS:
            configure = by_cell_step[(config, "configure")]
            args = configure["args"]
            build_dir = str(fixture.build_root / config)
            self.assertEqual(args[args.index("-S") + 1], str(fixture.root))
            self.assertEqual(args[args.index("-B") + 1], build_dir)
            self.assertEqual(args[args.index("-G") + 1], "Ninja")
            self.assertIn(f"-DCMAKE_BUILD_TYPE={build_type}", args)
            self.assertIn(f"-DNEXIGEN_ENABLE_COM={com}", args)
            self.assertIn("-DNEXIGEN_BUILD_TESTS=ON", args)
            self.assertIn("-DNEXIGEN_BUILD_TOOLS=ON", args)
            self.assertIn("-DNEXIGEN_BUILD_EXAMPLES=ON", args)
            for token in cmake_args.split():
                self.assertIn(token, args)

            build = by_cell_step[(config, "build")]
            self.assertEqual(
                build["args"], ["--build", build_dir, "-j", "64"])
            ctest = by_cell_step[(config, "ctest")]
            self.assertEqual(
                ctest["args"],
                ["--test-dir", build_dir, "-j", "64", "--output-on-failure"],
            )
            if env_text == "-":
                self.assertIsNone(ctest["asan"])
                self.assertIsNone(ctest["ubsan"])
            else:
                self.assertEqual(ctest["asan"], ASAN_ENV["ASAN_OPTIONS"])
                self.assertEqual(ctest["ubsan"], ASAN_ENV["UBSAN_OPTIONS"])

        rows = fixture.summary_rows()
        # @scenario quality/definition-of-done#Evidence covers every cell
        self.assertEqual([row["config"] for row in rows], CONFIGS)
        self.assertEqual([row["result"] for row in rows], ["PASS"] * 8)
        self.assertEqual([row["configure"] for row in rows], ["PASS"] * 8)
        self.assertEqual([row["build"] for row in rows], ["PASS"] * 8)
        self.assertEqual([row["ctest"] for row in rows], ["PASS"] * 8)
        for row in rows:
            self.assertEqual(row["tests_total"], "3")
            self.assertEqual(row["tests_failed"], "0")
            self.assertTrue(row["wall_s"].isdigit())
            if row["config"] == "tsan-com":
                self.assertEqual(row["tests_passed"], "2")
                self.assertEqual(row["tests_skipped"], "1")
            else:
                self.assertEqual(row["tests_passed"], "3")
                self.assertEqual(row["tests_skipped"], "0")
        self.assertIn("summary", result.stdout)

    def test_fail_fast_leaves_later_cells_not_run(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
            STUB_FAIL="debug-com:configure",
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("FAIL debug-com", result.stdout)
        self.assertIn("matrix-configure.log", result.stdout)
        executed = [
            (event["cell"], event["step"])
            for event in fixture.events() if event["event"] == "start"
        ]
        self.assertEqual(
            executed,
            [("debug-nocom", "configure"), ("debug-nocom", "build"),
             ("debug-nocom", "ctest"), ("debug-com", "configure")],
        )
        rows = fixture.summary_rows()
        self.assertEqual(rows[0]["result"], "PASS")
        failed = rows[1]
        self.assertEqual(failed["config"], "debug-com")
        self.assertEqual(failed["configure"], "FAIL")
        self.assertEqual(failed["build"], "NOT RUN")
        self.assertEqual(failed["ctest"], "NOT RUN")
        self.assertEqual(failed["result"], "FAIL")
        self.assertEqual(failed["tests_total"], "-")
        for row in rows[2:]:
            self.assertEqual(row["configure"], "NOT RUN")
            self.assertEqual(row["build"], "NOT RUN")
            self.assertEqual(row["ctest"], "NOT RUN")
            self.assertEqual(row["result"], "NOT RUN")

    def test_failure_steps_and_keep_going(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
            "--keep-going",
            STUB_FAIL="debug-com:build,release-nocom:ctest",
        )
        self.assertNotEqual(result.returncode, 0)
        for cell in ("debug-com", "release-nocom"):
            self.assertIn(f"FAIL {cell}", result.stdout)
        rows = {row["config"]: row for row in fixture.summary_rows()}
        self.assertEqual(rows["debug-com"]["build"], "FAIL")
        self.assertEqual(rows["debug-com"]["ctest"], "NOT RUN")
        self.assertEqual(rows["debug-com"]["result"], "FAIL")
        self.assertEqual(rows["release-nocom"]["ctest"], "FAIL")
        self.assertEqual(rows["release-nocom"]["result"], "FAIL")
        self.assertEqual(rows["asan-com"]["result"], "PASS")
        starts = [
            (event["cell"], event["step"])
            for event in fixture.events() if event["event"] == "start"
        ]
        self.assertIn(("asan-com", "ctest"), starts)
        self.assertNotIn(("debug-com", "ctest"), starts)

    def test_zero_tests_missing_summary_fail_and_name_cell(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
            "--keep-going",
            STUB_ZERO_TESTS="tsan-nocom",
            STUB_MISSING_SUMMARY="asan-nocom",
        )
        self.assertNotEqual(result.returncode, 0)
        # @scenario quality/definition-of-done#Failures and incomplete matrix are red
        self.assertIn("FAIL tsan-nocom", result.stdout)
        self.assertIn("zero tests", result.stdout)
        self.assertIn("FAIL asan-nocom", result.stdout)
        self.assertIn("missing CTest summary", result.stdout)
        rows = {row["config"]: row for row in fixture.summary_rows()}
        self.assertEqual(rows["tsan-nocom"]["result"], "FAIL")
        self.assertEqual(rows["tsan-nocom"]["tests_total"], "0")
        self.assertEqual(rows["asan-nocom"]["result"], "FAIL")
        self.assertEqual(rows["asan-nocom"]["tests_total"], "-")

    def test_release_and_sanitizer_cells_match_ci_profiles(self) -> None:
        manifest = COMMITTED_MANIFEST.read_text(encoding="utf-8")
        optimizations = (REPO_ROOT / "cmake" / "Optimizations.cmake").read_text(
            encoding="utf-8")
        sanitizers = (REPO_ROOT / "cmake" / "Sanitizers.cmake").read_text(
            encoding="utf-8")
        release_rows = [line.split("\t") for line in manifest.splitlines()
                        if line.startswith("release-")]
        # @scenario quality/definition-of-done#Release uses production flags and latency gates
        self.assertEqual(len(release_rows), 2)
        for row in release_rows:
            self.assertEqual(row[2], "Release")
            self.assertIn("-DNEXIGEN_NATIVE_ARCH=ON", row[3])
            self.assertIn("-DNEXIGEN_STRICT_LATENCY_TESTS=ON", row[3])
        self.assertIn("set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE PARENT_SCOPE)",
                      optimizations)
        self.assertIn("-flto", optimizations)
        self.assertIn("if(NEXIGEN_NATIVE_ARCH)", optimizations)

        tsan_rows = [line.split("\t") for line in manifest.splitlines()
                     if line.startswith("tsan-")]
        asan_rows = [line.split("\t") for line in manifest.splitlines()
                     if line.startswith("asan-")]
        # @scenario quality/definition-of-done#Sanitizer cells use their CI settings
        self.assertTrue(tsan_rows and asan_rows)
        for row in tsan_rows:
            self.assertEqual(row[2], "RelWithDebInfo")
            self.assertIn("-DNEXIGEN_ENABLE_TSAN=ON", row[3])
            self.assertEqual(row[4], "-")
        for row in asan_rows:
            self.assertEqual(row[2], "Debug")
            self.assertIn("-DNEXIGEN_ENABLE_ASAN=ON", row[3])
            self.assertIn("ASAN_OPTIONS=detect_leaks=1:abort_on_error=1", row[4])
            self.assertIn("UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:"
                          "print_summary=1", row[4])
        self.assertIn("Cannot enable both ASan and TSan at the same time",
                      sanitizers)

    def test_iceoryx2_source_forwarded_to_com_cells(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--dry-run",
            NEXIGEN_ICEORYX2_SOURCE_DIR="/opt/iceoryx2",
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        blocks = result.stdout.split("\n[")
        self.assertEqual(len(blocks), 8)
        for config, com, *_ in EXPECTED_ROWS:
            block = next(
                part for part in blocks if part.startswith(f"{config}]") or
                part.startswith(f"[{config}]")
            )
            flag = "-DFETCHCONTENT_SOURCE_DIR_ICEORYX2=/opt/iceoryx2"
            if com == "ON":
                self.assertIn(flag, block)
            else:
                self.assertNotIn(flag, block)

    def test_dry_run_executes_nothing_and_creates_no_files(self) -> None:
        fixture = MatrixFixture(self)
        result = fixture.run(
            "--dry-run",
            "--build-root", str(fixture.build_root),
            "--summary", str(fixture.summary),
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for config in CONFIGS:
            self.assertIn(f"[{config}]", result.stdout)
        self.assertEqual(result.stdout.count("configure: cmake"), 8)
        self.assertEqual(result.stdout.count("build: cmake --build"), 8)
        self.assertEqual(result.stdout.count("ctest: ctest"), 8)
        self.assertEqual(result.stdout.count("-j 64"), 16)
        self.assertEqual(fixture.events(), [])
        self.assertFalse(fixture.build_root.exists())
        self.assertFalse(fixture.summary.exists())


if __name__ == "__main__":
    unittest.main()
