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
GATE_SCRIPTS = (
    "check_naming.py",
    "check_safety_traceability.py",
    "check_complexity.py",
    "check_result_value.py",
    "check_layering.py",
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

    def run(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            ["bash", str(self.root / "scripts" / "validate.sh"), *args],
            cwd=self.root,
            capture_output=True,
            text=True,
            env=self.env,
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
