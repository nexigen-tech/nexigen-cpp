#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_privileged_tools.py (quality/privileged-tools)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_privileged_tools.py"
HEADER = "# tool\toption\tcapabilities\tread_only\tadr"
TOOL = "tools/nexigen-demo"
OPTION = "NEXIGEN_BUILD_DEMO"
ADR = "0102-demo-boundary.md"
CAPS = "CAP_BPF,CAP_PERFMON"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write("cmake/ProbeOptions.cmake",
                   f'option({OPTION} "Build privileged demo" OFF)\n')
        self.write(
            f"docs/adr/{ADR}",
            "# ADR 0102: Demo privileged tool\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-25\n\n"
            "The `privileged-tools` contract registers `tools/nexigen-demo` as "
            "read-only and opt-in.\n")
        self.write(
            f"{TOOL}/CMakeLists.txt",
            "add_executable(nexigen-demo src/main.cpp)\n"
            "install(TARGETS nexigen-demo RUNTIME DESTINATION bin)\n"
            "if(NEXIGEN_BUILD_TESTS)\n"
            "    add_test(NAME nexigen_demo_tests COMMAND nexigen-demo)\n"
            "endif()\n")
        self.write(
            f"{TOOL}/src/main.cpp",
            'const char* caps = "CAP_BPF CAP_PERFMON CAP_AMBIENT_IS_SET '
            'CAP_LAST_CAP CAP_UNKNOWN";\n'
            "int main() { return 0; }\n")
        self.write(f"{TOOL}/tests/demo_test.cpp", "int main() { return 0; }\n")
        self.registry(f"{TOOL}\t{OPTION}\t{CAPS}\ttrue\t{ADR}\n")

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def registry(self, rows: str) -> Path:
        return self.write("cmake/privileged-tools.tsv", HEADER + "\n" + rows)

    def append_source(self, relative: str, content: str) -> None:
        path = self.root / relative
        path.write_text(path.read_text(encoding="utf-8") + content, encoding="utf-8")

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *extra],
            capture_output=True, text=True, check=False, timeout=30)


class PrivilegedToolsGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_valid_registered_tool_passes(self) -> None:
        fixture = self.fixture()
        result = fixture.run_gate("--report")
        # @scenario quality/privileged-tools#Valid privileged tool passes
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("1 registered tool(s)", result.stdout)
        self.assertIn(f"privileged-tools: {TOOL} option={OPTION}", result.stdout)

    def test_unregistered_privileged_tool_fails(self) -> None:
        fixture = self.fixture()
        fixture.write("tools/nexigen-rogue/CMakeLists.txt",
                      "add_executable(nexigen-rogue src/main.cpp)\n")
        fixture.write("tools/nexigen-rogue/src/main.cpp",
                      'const char* cap = "CAP_NET_ADMIN";\n')
        result = fixture.run_gate()
        # @scenario quality/privileged-tools#Unregistered privileged tool fails
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("tools/nexigen-rogue", result.stdout)
        self.assertIn("CAP_NET_ADMIN", result.stdout)

    def test_capability_drift_fails(self) -> None:
        fixture = self.fixture()
        fixture.append_source(
            f"{TOOL}/src/main.cpp",
            'const char* more = "CAP_SYS_ADMIN";\n')
        result = fixture.run_gate()
        # @scenario quality/privileged-tools#Capability drift fails
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(TOOL, result.stdout)
        self.assertIn("CAP_SYS_ADMIN", result.stdout)
        self.assertIn("unexpected capability", result.stdout)

    def test_option_must_be_declared_and_default_off(self) -> None:
        fixture = self.fixture()
        fixture.write("cmake/ProbeOptions.cmake", "")
        missing = fixture.run_gate()
        self.assertEqual(missing.returncode, 1, missing.stdout + missing.stderr)
        self.assertIn(TOOL, missing.stdout)
        self.assertIn(OPTION, missing.stdout)
        fixture.write("cmake/ProbeOptions.cmake",
                      f'option({OPTION} "Build privileged demo" ON)\n')
        enabled = fixture.run_gate()
        # @scenario quality/privileged-tools#Opt-in option must default OFF
        self.assertEqual(enabled.returncode, 1, enabled.stdout + enabled.stderr)
        self.assertIn(TOOL, enabled.stdout)
        self.assertIn(OPTION, enabled.stdout)

    def test_installed_headers_and_header_sets_are_forbidden(self) -> None:
        fixture = self.fixture()
        fixture.append_source(
            f"{TOOL}/CMakeLists.txt",
            "install(DIRECTORY include/ DESTINATION include)\n")
        directory = fixture.run_gate()
        self.assertEqual(directory.returncode, 1, directory.stdout + directory.stderr)
        self.assertIn(TOOL, directory.stdout)
        self.assertIn("install(DIRECTORY", directory.stdout)

        fixture = self.fixture()
        fixture.append_source(
            f"{TOOL}/CMakeLists.txt",
            "add_library(nexigen_demo_headers INTERFACE)\n"
            "target_sources(nexigen_demo_headers INTERFACE FILE_SET HEADERS "
            "BASE_DIRS include FILES include/nexigen/demo/api.hpp)\n")
        file_set = fixture.run_gate()
        # @scenario quality/privileged-tools#Installed headers are forbidden
        self.assertEqual(file_set.returncode, 1, file_set.stdout + file_set.stderr)
        self.assertIn(TOOL, file_set.stdout)
        self.assertIn("FILE_SET HEADERS", file_set.stdout)

    def test_read_only_mutation_is_rejected(self) -> None:
        fixture = self.fixture()
        fixture.append_source(
            f"{TOOL}/src/main.cpp",
            'const char* write_paths = "cgroup.procs kprobe_events unmount(";\n')
        result = fixture.run_gate()
        # @scenario quality/privileged-tools#Read-only mutation is rejected
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(TOOL, result.stdout)
        self.assertIn("cgroup.procs", result.stdout)
        self.assertIn("kprobe_events", result.stdout)
        self.assertIn("unmount(", result.stdout)

    def test_adr_and_security_tests_are_required(self) -> None:
        fixture = self.fixture()
        fixture.write(
            f"docs/adr/{ADR}",
            "# ADR 0102\n\n- **Status:** Accepted\n\nThe `privileged-tools` "
            "contract applies.\n")
        missing_adr = fixture.run_gate()
        self.assertEqual(missing_adr.returncode, 1,
                         missing_adr.stdout + missing_adr.stderr)
        self.assertIn(TOOL, missing_adr.stdout)
        self.assertIn("does not mention tool path", missing_adr.stdout)

        fixture = self.fixture()
        (fixture.root / f"{TOOL}/tests/demo_test.cpp").unlink()
        (fixture.root / f"{TOOL}/tests").rmdir()
        fixture.write(
            f"{TOOL}/CMakeLists.txt",
            "add_executable(nexigen-demo src/main.cpp)\n"
            "install(TARGETS nexigen-demo RUNTIME DESTINATION bin)\n")
        missing_tests = fixture.run_gate()
        # @scenario quality/privileged-tools#ADR and security tests are required
        self.assertEqual(missing_tests.returncode, 1,
                         missing_tests.stdout + missing_tests.stderr)
        self.assertIn(TOOL, missing_tests.stdout)
        self.assertIn("tests/", missing_tests.stdout)
        self.assertIn("add_test", missing_tests.stdout)

    def test_stale_and_malformed_registry_rows_fail(self) -> None:
        cases = {
            "missing tool": (f"tools/nexigen-missing\t{OPTION}\t{CAPS}\ttrue\t{ADR}\n",
                             "tool directory not found"),
            "duplicate": (f"{TOOL}\t{OPTION}\t{CAPS}\ttrue\t{ADR}\n"
                          f"{TOOL}\t{OPTION}\t{CAPS}\ttrue\t{ADR}\n",
                          "duplicate row"),
            "malformed": (f"{TOOL}\t{OPTION}\t{CAPS}\ttrue\n",
                          "expected 5 tab-separated fields"),
            "writable": (f"{TOOL}\t{OPTION}\t{CAPS}\tfalse\t{ADR}\n",
                         "must be true"),
            "unknown capability": (f"{TOOL}\t{OPTION}\tCAP_IPC_LOCK\ttrue\t{ADR}\n",
                                   "unknown capability"),
        }
        for name, (rows, expected) in cases.items():
            with self.subTest(case=name):
                fixture = self.fixture()
                fixture.registry(rows)
                result = fixture.run_gate()
                # @scenario quality/privileged-tools#Stale registry row fails
                self.assertEqual(result.returncode, 1,
                                 result.stdout + result.stderr)
                self.assertIn(TOOL if name != "missing tool" else "tools/nexigen-missing",
                              result.stdout)
                self.assertIn(expected, result.stdout)

    def test_probe_initial_row_and_ambient_constants(self) -> None:
        registry = (REPO_ROOT / "cmake" / "privileged-tools.tsv").read_text(
            encoding="utf-8").splitlines()
        data = [line for line in registry if line and not line.startswith("#")]
        self.assertEqual(data, [
            "tools/nexigen-probe\tNEXIGEN_BUILD_PROBE\t"
            "CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE\ttrue\t"
            "0102-privileged-tool-boundary.md",
        ])
        fixture = self.fixture()
        fixture.append_source(
            f"{TOOL}/src/main.cpp",
            'const char* ambient = "CAP_AMBIENT_IS_SET CAP_AMBIENT_CLEAR_ALL";\n')
        result = fixture.run_gate()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    result = unittest.main(exit=False)
    sys.exit(0 if result.result.wasSuccessful() else 1)
