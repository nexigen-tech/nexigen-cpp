#!/usr/bin/env python3
"""Fixture tests for the bounded-parallel static gate runner (ADR 0080)."""

from __future__ import annotations

import importlib.util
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
RUNNER = REPO_ROOT / "cmake" / "quality_gate_runner.py"
SHELL_RUNNER = REPO_ROOT / "scripts" / "run-quality-gates.sh"
SPEC = importlib.util.spec_from_file_location("quality_gate_runner", RUNNER)
runner = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(runner)

STUB_TEMPLATE = '''#!__PYTHON__
import json
import os
import sys
import time
from pathlib import Path

name = Path(sys.argv[0]).stem
control_path = os.environ.get("STUB_CONTROL")
control = {}
if control_path and Path(control_path).is_file():
    control = json.loads(Path(control_path).read_text(encoding="utf-8")).get(name, {})
events = Path(os.environ["STUB_EVENTS"])
with events.open("a", encoding="utf-8") as handle:
    handle.write(json.dumps({"event": "start", "name": name}) + "\\n")
delay = float(control.get("delay_ms", 0)) / 1000.0
if delay > 0:
    time.sleep(delay)
failed = bool(control.get("fail", False))
with events.open("a", encoding="utf-8") as handle:
    handle.write(json.dumps({"event": "end", "name": name, "failed": failed}) + "\\n")
if failed:
    print("stub failure: " + name)
    sys.exit(1)
print("stub ok: " + name)
'''


class RunnerFixture:
    def __init__(self, testcase: unittest.TestCase) -> None:
        self._temp = tempfile.TemporaryDirectory()
        testcase.addCleanup(self._temp.cleanup)
        self.root = Path(self._temp.name) / "repo"
        (self.root / "scripts").mkdir(parents=True)
        (self.root / "cmake").mkdir()
        shutil.copy2(SHELL_RUNNER, self.root / "scripts" / "run-quality-gates.sh")
        shutil.copy2(RUNNER, self.root / "cmake" / "quality_gate_runner.py")
        self.scripts: set[str] = set()
        for _label, argv in runner.MANIFEST:
            for arg in argv:
                if arg.endswith(".py"):
                    self.scripts.add(arg)
                    path = self.root / arg
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(
                        STUB_TEMPLATE.replace("__PYTHON__", sys.executable),
                        encoding="utf-8")
                    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        self.events = Path(self._temp.name) / "events.jsonl"
        self.control = Path(self._temp.name) / "control.json"
        self.env = os.environ.copy()
        self.env["STUB_EVENTS"] = str(self.events)
        self.env["STUB_CONTROL"] = str(self.control)
        self.env.pop("SKIP_QUALITY_GATES", None)

    def write_control(self, control: dict[str, dict[str, object]]) -> None:
        self.control.write_text(json.dumps(control), encoding="utf-8")

    def run_shell(self, *args: str, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
        merged = self.env.copy()
        if env:
            merged.update(env)
        return subprocess.run(
            ["bash", str(self.root / "scripts" / "run-quality-gates.sh"), *args],
            cwd=self.root, capture_output=True, text=True, env=merged, timeout=60)

    def run_python(self, *args: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(self.root / "cmake" / "quality_gate_runner.py"),
             "--root", str(self.root), *args],
            cwd=self.root, capture_output=True, text=True, env=self.env, timeout=60)

    def read_events(self) -> list[dict[str, object]]:
        if not self.events.is_file():
            return []
        return [json.loads(line) for line in self.events.read_text(encoding="utf-8").splitlines()
                if line.strip()]


class QualityGateRunnerTest(unittest.TestCase):
    @staticmethod
    def _script_for_label(label: str) -> str:
        for entry_label, argv in runner.MANIFEST:
            if entry_label == label:
                for arg in argv:
                    if arg.endswith(".py"):
                        return Path(arg).stem
        raise AssertionError(f"no script for label {label}")

    def test_all_gates_run_and_failure_sets_verdict(self) -> None:
        # @scenario quality/definition-of-done#Every gate runs and a failure sets the verdict
        fixture = RunnerFixture(self)
        last_script = self._script_for_label(runner.MANIFEST[-1][0])
        fixture.write_control({last_script: {"fail": True}})
        result = fixture.run_shell()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("stub failure: " + last_script, result.stdout)
        self.assertNotIn("quality gates: green", result.stdout)
        events = fixture.read_events()
        starts = [e for e in events if e["event"] == "start"]
        ends = [e for e in events if e["event"] == "end"]
        self.assertEqual(len(starts), len(runner.MANIFEST))
        self.assertEqual(len(ends), len(runner.MANIFEST))
        self.assertEqual(sorted(str(e["name"]) for e in starts),
                         sorted(self._script_for_label(label) for label, _ in runner.MANIFEST))

        fixture.events.unlink()
        fixture.write_control({})
        green = fixture.run_shell()
        self.assertEqual(green.returncode, 0, green.stdout + green.stderr)
        self.assertIn("quality gates: green", green.stdout)

    def test_deterministic_output_and_first_failure_order(self) -> None:
        # @scenario quality/definition-of-done#Deterministic output and first failure order
        fixture = RunnerFixture(self)
        delays = {self._script_for_label(label): {"delay_ms": 20 if i % 2 else 1}
                  for i, (label, _argv) in enumerate(runner.MANIFEST)}
        fixture.write_control(delays)
        expected_headers = [f"quality gates: {label}" for label, _argv in runner.MANIFEST]
        for _ in range(3):
            result = fixture.run_shell(env={"NEXIGEN_GATE_JOBS": "4"})
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            headers = [line for line in result.stdout.splitlines()
                       if line.startswith("quality gates: ") and line != "quality gates: green"]
            self.assertEqual(headers, expected_headers)

        first = runner.MANIFEST[1][0]
        second = runner.MANIFEST[2][0]
        first_script = self._script_for_label(first)
        second_script = self._script_for_label(second)
        fixture.events.unlink()
        fixture.write_control({
            first_script: {"fail": True, "delay_ms": 80},
            second_script: {"fail": True, "delay_ms": 5},
        })
        failed = fixture.run_shell(env={"NEXIGEN_GATE_JOBS": "4"})
        self.assertEqual(failed.returncode, 1, failed.stdout + failed.stderr)
        self.assertIn("quality gates: " + first, failed.stdout)
        self.assertIn("stub failure: " + first_script, failed.stdout)
        self.assertNotIn("stub failure: " + second_script, failed.stdout)
        self.assertEqual(failed.stdout.count("stub failure:"), 1)

    def test_skip_and_staged_format_modes_remain_compatible(self) -> None:
        # @scenario quality/definition-of-done#Skip and staged-format modes remain compatible
        fixture = RunnerFixture(self)
        fixture.write_control({})
        skipped = fixture.run_shell(env={"SKIP_QUALITY_GATES": "1"})
        self.assertEqual(skipped.returncode, 0, skipped.stdout + skipped.stderr)
        self.assertIn("quality gates: skipped (SKIP_QUALITY_GATES=1)", skipped.stdout)
        self.assertEqual(fixture.read_events(), [])

        subprocess.run(["git", "-C", str(fixture.root), "init", "-q"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["git", "-C", str(fixture.root), "config", "user.email",
                        "gate-test@example.invalid"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.run(["git", "-C", str(fixture.root), "config", "user.name",
                        "gate-test"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        (fixture.root / "x.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
        subprocess.run(["git", "-C", str(fixture.root), "add", "x.cpp"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        bin_dir = Path(fixture._temp.name) / "bin"
        bin_dir.mkdir()
        marker = Path(fixture._temp.name) / "clang-format-args.txt"
        clang_format = bin_dir / "clang-format"
        clang_format.write_text(
            f"#!{sys.executable}\n"
            "import sys\n"
            f"open({str(marker)!r}, 'a', encoding='utf-8').write(' '.join(sys.argv[1:]) + '\\n')\n"
            "sys.exit(1 if '--fail' in sys.argv else 0)\n",
            encoding="utf-8")
        clang_format.chmod(clang_format.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
        staged = fixture.run_shell(
            "--format-staged",
            env={"PATH": str(bin_dir) + os.pathsep + fixture.env.get("PATH", "")})
        self.assertEqual(staged.returncode, 0, staged.stdout + staged.stderr)
        self.assertIn("x.cpp", marker.read_text(encoding="utf-8"))

        bad = fixture.run_python("--jobs", "0")
        self.assertEqual(bad.returncode, 2)
        self.assertIn("jobs must be >= 1", bad.stderr)


if __name__ == "__main__":
    unittest.main()
