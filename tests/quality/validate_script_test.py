#!/usr/bin/env python3
"""Contract tests for scripts/validate.sh --tier ci.

Uses stub cmake/ctest executables and a tiny temporary repository with empty
static-gate scripts, so no compiler, build tree or heavy build is required.
"""

from __future__ import annotations

import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
VALIDATE_SCRIPT = REPO_ROOT / "scripts" / "validate.sh"
COVERAGE_CMAKE = REPO_ROOT / "cmake" / "Coverage.cmake"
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
        self._assert_sequential(events, expected)
        for event in events:
            if event["event"] != "start":
                continue
            args = list(event["args"])
            self.assertIn("-j", args)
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
        self.assertIn("scope=com-viewers", probe)
        self.assertIn("fail_under=95.3", probe)
        for gate in ("canview=91.0", "logview=91.3", "videoview=92.8", "tools=94.0",
                     "tools-hw=100.0", "com=97.4", "hw=96.4", "app=97.5"):
            self.assertIn(f"--module-fail-under;{gate}", probe)

        result, probe = run_probe("scope_com", {"NEXIGEN_ENABLE_COM": "ON"})
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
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


if __name__ == "__main__":
    unittest.main()
