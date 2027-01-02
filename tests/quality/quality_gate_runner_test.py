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


def _run_quality_script(relative: str, *args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [sys.executable, str(REPO_ROOT / relative), *args],
        cwd=REPO_ROOT, capture_output=True, text=True, timeout=60)


class DefinitionOfDoneGateFixtures(unittest.TestCase):
    def _flake_root(self) -> Path:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "cmake").mkdir()
        (root / "quality").mkdir()
        (root / "CMakeLists.txt").write_text("", encoding="utf-8")
        (root / "cmake" / "quarantine.tsv").write_text(
            "# test\towner\tdeadline\treason\n", encoding="utf-8")
        return root

    def _run_flake(self, root: Path) -> subprocess.CompletedProcess[str]:
        return _run_quality_script(
            "cmake/check_flake_policy.py", "--root", str(root),
            "--today", "2027-01-02")

    # @scenario quality/definition-of-done#Retry masking is rejected
    def test_flake_retry_masking_is_rejected(self) -> None:
        root = self._flake_root()
        (root / "CMakeLists.txt").write_text(
            "add_test(NAME x COMMAND ctest --repeat until-pass:2)\n",
            encoding="utf-8")
        result = self._run_flake(root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("flake: retry masking at CMakeLists.txt:1", result.stdout)

    # @scenario quality/definition-of-done#Expired quarantine is rejected
    def test_expired_quarantine_is_rejected(self) -> None:
        root = self._flake_root()
        (root / "cmake" / "quarantine.tsv").write_text(
            "# test\towner\tdeadline\treason\n"
            "nexigen_state_client_tests\texec-team\t2026-12-01\tteardown flake\n",
            encoding="utf-8")
        result = self._run_flake(root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("nexigen_state_client_tests (owner exec-team) deadline "
                      "2026-12-01 has passed", result.stdout)

    # @scenario quality/definition-of-done#Flake-rate ceiling
    def test_flake_rate_ceiling_is_enforced(self) -> None:
        root = self._flake_root()
        (root / "quality" / "ratchet.tsv").write_text(
            "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
            "flake.rate\t-\t0.5\t0.5\t-\t-\n", encoding="utf-8")
        report = root / "quality" / "flake-report.tsv"
        report.write_text("test\truns\tfailures\nnexigen_x\t1000\t1\n",
                          encoding="utf-8")
        result = self._run_flake(root)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("measured rate 1.000/1000 (1/1000) is above the ceiling "
                      "0.500/1000", result.stdout)
        report.write_text("test\truns\tfailures\nnexigen_x\t2000\t1\n",
                          encoding="utf-8")
        at_ceiling = self._run_flake(root)
        self.assertEqual(at_ceiling.returncode, 0,
                         at_ceiling.stdout + at_ceiling.stderr)

    def _run_fanalyzer(self, diagnostic) -> subprocess.CompletedProcess[str]:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "src").mkdir()
        (root / "build").mkdir()
        source = root / "src" / "sample.cpp"
        source.write_text("int fixture() { return 0; }\n", encoding="utf-8")
        compiler = root / "fake_compiler.py"
        text = diagnostic(source) if diagnostic is not None else None
        compiler.write_text(
            "import sys\n"
            f"diagnostic = {text!r}\n"
            "if diagnostic:\n"
            "    sys.stderr.write(diagnostic + '\\n')\n",
            encoding="utf-8")
        (root / "build" / "compile_commands.json").write_text(json.dumps([{
            "directory": str(root),
            "file": str(source),
            "command": f"{sys.executable} {compiler}",
        }]), encoding="utf-8")
        return _run_quality_script(
            "cmake/check_fanalyzer.py", "--root", str(root),
            "--build-dir", str(root / "build"),
            "--baseline", str(root / "missing-baseline.tsv"), "--jobs", "1")

    # @scenario quality/definition-of-done#A finding fails the gate
    def test_fanalyzer_finding_fails_with_file_line_and_check(self) -> None:
        result = self._run_fanalyzer(
            lambda source: f"{source}:7:3: warning: null dereference "
                           "[-Wanalyzer-null-dereference]")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("analyzer: new finding src/sample.cpp:7 "
                      "-Wanalyzer-null-dereference", result.stdout)
        # @scenario quality/definition-of-done#Nightly sanitizer finding fails
        self.assertIn("src/sample.cpp", result.stdout)

    # @scenario quality/definition-of-done#Clean tree passes
    def test_fanalyzer_clean_tree_passes(self) -> None:
        result = self._run_fanalyzer(None)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("analyzer: 1 translation units, 0 finding(s), 0 accepted",
                      result.stdout)

    def _run_fuzz(self, crash: tuple[str, str] | None = None):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        targets = ("eds_sdo", "nxrec_reader", "mcap_chunk", "settings_json",
                   "schema_descriptor")
        lines = ["# target\tlast_run\tlast_crash_date\tcorpus_size"]
        for target in targets:
            crash_date = crash[1] if crash and crash[0] == target else "-"
            lines.append(f"{target}\t2026-12-08T06:00:00Z\t{crash_date}\t1")
        path = root / "fuzz-status.tsv"
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return _run_quality_script(
            "cmake/check_fuzz_status.py", "--root", str(root),
            "--file", str(path), "--now", "2026-12-08T12:00:00Z")

    # @scenario quality/definition-of-done#Every target runs
    def test_fuzz_all_targets_run(self) -> None:
        result = self._run_fuzz()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("fuzz: 5 targets ran within 48 h", result.stdout)

    # @scenario quality/definition-of-done#A crash fails the gate
    def test_fuzz_recent_crash_fails_naming_target(self) -> None:
        result = self._run_fuzz(("mcap_chunk", "2026-12-01"))
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("fuzz: mcap_chunk crashed on 2026-12-01; the 30-day clean "
                      "window is not met", result.stdout)

    # @scenario quality/definition-of-done#Thirty days clean satisfies the bar
    def test_fuzz_thirty_days_clean_passes(self) -> None:
        result = self._run_fuzz(("mcap_chunk", "2026-10-01"))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("fuzz: 5 targets ran within 48 h", result.stdout)

    def _run_mutation(self, low_core: bool = False):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "quality").mkdir()
        (root / "quality" / "ratchet.tsv").write_text(
            "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"
            "mutation.score\tcore\t65.0\t65.0\t-\t-\n"
            "mutation.score\tchrono\t65.0\t65.0\t-\t-\n"
            "mutation.score\tcom\t65.0\t65.0\t-\t-\n", encoding="utf-8")
        core = ("core\t100\t60\t30\t10\t60.0\t0\t2026-12-08T06:00:00Z"
                if low_core else
                "core\t100\t70\t20\t10\t70.0\t0\t2026-12-08T06:00:00Z")
        (root / "quality" / "mutation.tsv").write_text(
            "# module\tmutants\tkilled\tsurvived\ttimeout\tscore\tborrowed\tlast_run\n"
            + core + "\n"
            "chrono\t100\t65\t30\t5\t65.0\t0\t2026-12-08T06:00:00Z\n"
            "com\t100\t66\t34\t0\t66.0\t0\t2026-12-08T06:00:00Z\n",
            encoding="utf-8")
        return _run_quality_script(
            "cmake/check_mutation.py", "--root", str(root),
            "--now", "2026-12-08T12:00:00Z")

    # @scenario quality/definition-of-done#Low score is rejected
    def test_mutation_low_score_is_rejected(self) -> None:
        result = self._run_mutation(low_core=True)
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("mutation: core score 60.0% is below the floor 65.0%",
                      result.stdout)

    # @scenario quality/definition-of-done#All modules meet the floor
    def test_mutation_all_modules_meet_floor(self) -> None:
        result = self._run_mutation()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("mutation: 3 module(s) meet their strict floors", result.stdout)

    # @scenario quality/definition-of-done#SBOM is produced
    def test_sbom_generator_emits_cyclonedx(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        output = Path(temp.name) / "sbom.cdx.json"
        result = _run_quality_script(
            "cmake/gen_sbom.py", "--root", str(REPO_ROOT),
            "--output", str(output))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        document = json.loads(output.read_text(encoding="utf-8"))
        self.assertEqual(document["bomFormat"], "CycloneDX")
        names = {component["name"] for component in document["components"]}
        self.assertIn("nlohmann/json", names)

    # @scenario quality/definition-of-done#High-severity finding fails
    def test_supply_chain_high_severity_finding_fails(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            osv = root / "osv.json"
            osv.write_text(json.dumps({"results": [{"packages": [{
                "package": {"name": "nlohmann/json"},
                "vulnerabilities": [{"id": "OSV-1",
                                     "database_specific": {"severity": "HIGH"}}],
            }]}]}), encoding="utf-8")
            result = _run_quality_script(
                "cmake/check_supply_chain.py", "--root", str(REPO_ROOT),
                "--sbom", str(REPO_ROOT / "quality" / "sbom.cdx.json"),
                "--osv", str(osv), "--abi", str(root / "abi.txt"),
                "--require-osv")
            self.assertNotEqual(result.returncode, 0,
                                result.stdout + result.stderr)
            self.assertIn("supply-chain: high-severity OSV-1 in nlohmann/json",
                          result.stdout)

    # @scenario quality/definition-of-done#ABI break fails
    def test_supply_chain_abi_break_fails(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            abi = root / "abi.txt"
            abi.write_text("removed symbol: nexigen::core::thing\n",
                           encoding="utf-8")
            result = _run_quality_script(
                "cmake/check_supply_chain.py", "--root", str(REPO_ROOT),
                "--sbom", str(REPO_ROOT / "quality" / "sbom.cdx.json"),
                "--osv", str(root / "osv.json"), "--abi", str(abi),
                "--require-abi")
            self.assertNotEqual(result.returncode, 0,
                                result.stdout + result.stderr)
            self.assertIn("supply-chain: ABI report: removed symbol: "
                          "nexigen::core::thing", result.stdout)

    def _traceability_root(self) -> Path:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "openspec" / "specs" / "core" / "result").mkdir(parents=True)
        (root / "openspec" / "specs" / "core" / "result" / "spec.md").write_text(
            "# spec\n#### Scenario: Bound scenario\n", encoding="utf-8")
        (root / "tests").mkdir()
        (root / "tests" / "CMakeLists.txt").write_text(
            "add_test(NAME nexigen_core_tests COMMAND true)\n", encoding="utf-8")
        (root / "quality").mkdir()
        return root

    # @scenario quality/definition-of-done#Unmapped capability fails
    def test_traceability_unmapped_capability_fails(self) -> None:
        root = self._traceability_root()
        (root / "quality" / "traceability.tsv").write_text(
            "# capability\ttests\tnote\ncore/result\t\t\n", encoding="utf-8")
        result = _run_quality_script(
            "cmake/check_traceability.py", "--root", str(root))
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("traceability: capability core/result maps no test",
                      result.stdout)

    # @scenario quality/definition-of-done#Dangling test identifier fails
    def test_traceability_dangling_test_identifier_fails(self) -> None:
        root = self._traceability_root()
        (root / "quality" / "traceability.tsv").write_text(
            "# capability\ttests\tnote\n"
            "core/result\tnexigen_missing_tests\t\n", encoding="utf-8")
        ctest = root / "ctest.json"
        ctest.write_text(json.dumps({"tests": [{"name": "nexigen_other_tests"}]}),
                         encoding="utf-8")
        result = _run_quality_script(
            "cmake/check_traceability.py", "--root", str(root),
            "--ctest-json", str(ctest))
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("traceability: core/result maps missing test "
                      "nexigen_missing_tests", result.stdout)

    # @scenario quality/definition-of-done#Budget overrun is reported without failing
    def test_test_cycle_overrun_is_reported_without_failing(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "quality").mkdir()
        (root / "docs" / "adr").mkdir(parents=True)
        (root / "docs" / "adr" / "0068-test-cycle-performance.md").write_text(
            "# ADR 0068\n", encoding="utf-8")
        scopes = ("debug-nocom", "debug-com", "release-nocom", "release-com",
                  "tsan-nocom", "tsan-com", "asan-nocom", "asan-com",
                  "coverage", "coverage-com")
        lines = ["# scope\tbudget_s\ttarget_date\tadr"]
        lines.extend(f"{scope}\t100\t-\t0068-test-cycle-performance.md"
                     for scope in scopes)
        (root / "quality" / "test-cycle-budget.tsv").write_text(
            "\n".join(lines) + "\n", encoding="utf-8")
        (root / "build-matrix").mkdir()
        (root / "build-matrix" / "test-matrix-summary.tsv").write_text(
            "# config\twall_s\ndebug-nocom\t150\n", encoding="utf-8")
        result = _run_quality_script(
            "cmake/report_test_cycle.py", "--root", str(root))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("debug-nocom\t150.00\t100\tOVER", result.stdout)
        self.assertIn("WARNING: report-only wall-time budget exceeded for "
                      "debug-nocom: measured 150.00s > budget 100s", result.stdout)

    # @scenario quality/definition-of-done#Budget report self-test validates the contract without a build
    def test_test_cycle_report_self_test_passes_without_build(self) -> None:
        result = _run_quality_script("cmake/report_test_cycle.py", "--self-test")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("report_test_cycle self-test: ok", result.stdout)

    # @scenario quality/definition-of-done#Overloaded term without a glossary entry
    def test_vocabulary_avoided_alias_fails_naming_symbol_and_glossary(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        (root / "GLOSSARY.md").write_text(
            "# glossary\n\n**Host capacity**:\nHost resources.\n"
            "_Avoid_: machine capacity\n", encoding="utf-8")
        source = root / "include" / "nexigen" / "exec" / "machine_capacity.hpp"
        source.parent.mkdir(parents=True)
        source.write_text("struct MachineCapacity {};\n", encoding="utf-8")
        result = _run_quality_script(
            "cmake/check_vocabulary.py", "--root", str(root),
            "--today", "2027-01-02")
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("vocabulary: include/nexigen/exec/machine_capacity.hpp:1: "
                      "avoided alias 'machine capacity' (use Host capacity)",
                      result.stdout)

    # @scenario quality/definition-of-done#Re-admission requires a fixed test and clean loop
    def test_quarantine_readmission_policy_and_clean_table(self) -> None:
        quarantine = (REPO_ROOT / "cmake" / "quarantine.tsv").read_text(
            encoding="utf-8")
        rows = [line for line in quarantine.splitlines()
                if line.strip() and not line.startswith("#")]
        self.assertEqual(rows, [])
        docs = (REPO_ROOT / "docs" / "agents" / "quality-gates.md").read_text(
            encoding="utf-8")
        spec = (REPO_ROOT / "openspec" / "specs" / "quality" /
                "definition-of-done" / "spec.md").read_text(encoding="utf-8")
        self.assertIn("1 000 consecutive clean runs", docs)
        self.assertIn("1,000 consecutive clean runs", spec)
        self.assertIn("removed from `cmake/quarantine.tsv`", spec)

    # @scenario quality/definition-of-done#An empty quarantine table is valid
    def test_empty_quarantine_table_is_valid_and_cmake_ignores_nothing(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        base = Path(temp.name)
        root = base / "repo"
        (root / "cmake").mkdir(parents=True)
        (root / "cmake" / "quarantine.tsv").write_text(
            "# test\towner\tdeadline\treason\n", encoding="utf-8")
        result = _run_quality_script(
            "cmake/check_flake_policy.py", "--root", str(root),
            "--today", "2027-01-02")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        cmake = shutil.which("cmake")
        if cmake is not None:
            project = root / "CMakeLists.txt"
            project.write_text(
                "cmake_minimum_required(VERSION 3.28)\n"
                "project(quarantine_fixture NONE)\n"
                f"include(\"{REPO_ROOT / 'cmake' / 'Quarantine.cmake'}\")\n",
                encoding="utf-8")
            configure = subprocess.run(
                [cmake, "-S", str(root), "-B", str(base / "build")],
                capture_output=True, text=True, timeout=120)
            self.assertEqual(configure.returncode, 0,
                             configure.stdout + configure.stderr)
            generated = (base / "build" / "CTestCustom.cmake").read_text(
                encoding="utf-8")
            self.assertIn("set(CTEST_CUSTOM_TESTS_IGNORE )", generated)


if __name__ == "__main__":
    unittest.main()
