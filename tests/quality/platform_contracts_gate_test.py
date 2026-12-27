#!/usr/bin/env python3
"""Fixture scenarios for cmake/check_contract_compatibility.py (quality/platform-contracts)."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
GATE = REPO_ROOT / "cmake" / "check_contract_compatibility.py"
HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
CONTRACT = "demo-contract"
SOURCE = "include/nexigen/demo/version.hpp"
ADR = "0104-demo-contracts.md"
NEW_ADR = "0105-demo-contracts-v2.md"
ROW = f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\tkVersion = 1U\t{ADR}"


class Fixture:
    def __init__(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.root = Path(self._temp.name)
        self.write(SOURCE, "inline constexpr unsigned kVersion = 1U;\n")
        self.write(
            f"docs/adr/{ADR}",
            "# ADR 0104: Demo platform contracts\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-25\n\n"
            "The `platform-contracts` registry records `demo-contract`.\n")
        self.write(
            f"docs/adr/{NEW_ADR}",
            "# ADR 0105: Demo platform contracts v2\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-25\n\n"
            "The `platform-contracts` registry changes `demo-contract` to v2.\n")
        self.registry(ROW + "\n")

    def cleanup(self) -> None:
        self._temp.cleanup()

    def write(self, relative: str, content: str) -> Path:
        path = self.root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")
        return path

    def registry(self, rows: str) -> Path:
        return self.write("quality/platform-contracts.tsv", HEADER + "\n" + rows)

    def baseline(self, rows: str) -> Path:
        return self.write("baseline.tsv", HEADER + "\n" + rows)

    def run_gate(self, *extra: str) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(GATE), "--root", str(self.root), *extra],
            capture_output=True, text=True, check=False, timeout=30)


class PlatformContractsGateTest(unittest.TestCase):
    def fixture(self) -> Fixture:
        fixture = Fixture()
        self.addCleanup(fixture.cleanup)
        return fixture

    def test_new_contract_with_marker_and_adr_accepted(self) -> None:
        fixture = self.fixture()
        fixture.baseline("")
        result = fixture.run_gate("--baseline", "baseline.tsv", "--report")
        # @scenario quality/platform-contracts#New contract needs source marker and ADR
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("1 contract(s)", result.stdout)
        self.assertIn(CONTRACT, result.stdout)

    def test_changed_row_needs_new_adr_backed_version(self) -> None:
        fixture = self.fixture()
        fixture.baseline(ROW + "\n")
        fixture.registry(
            f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\tkVersion = 1U\t{NEW_ADR}\n")
        adr_only = fixture.run_gate("--baseline", "baseline.tsv")
        # @scenario quality/platform-contracts#Contract change needs a new ADR-backed version
        self.assertEqual(adr_only.returncode, 1, adr_only.stdout + adr_only.stderr)
        self.assertIn(CONTRACT, adr_only.stdout)
        self.assertIn("changed row requires version greater than baseline 1",
                      adr_only.stdout)

        fixture.write(SOURCE, "inline constexpr unsigned kVersion = 2U;\n")
        fixture.registry(
            f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\tkVersion = 2U\t{ADR}\n")
        rejected = fixture.run_gate("--baseline", "baseline.tsv")
        self.assertEqual(rejected.returncode, 1, rejected.stdout + rejected.stderr)
        self.assertIn(CONTRACT, rejected.stdout)
        self.assertIn("1", rejected.stdout)
        self.assertIn(ADR, rejected.stdout)

        fixture.registry(
            f"{CONTRACT}\tdemo\tpod-wire\t2\t{SOURCE}\tkVersion = 2U\t{ADR}\n")
        same_adr = fixture.run_gate("--baseline", "baseline.tsv")
        self.assertEqual(same_adr.returncode, 1, same_adr.stdout + same_adr.stderr)
        self.assertIn(CONTRACT, same_adr.stdout)
        self.assertIn("new ADR", same_adr.stdout)

        fixture.registry(
            f"{CONTRACT}\tdemo\tpod-wire\t2\t{SOURCE}\tkVersion = 2U\t{NEW_ADR}\n")
        accepted = fixture.run_gate("--baseline", "baseline.tsv")
        self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)

    def test_version_decrease_rejected(self) -> None:
        fixture = self.fixture()
        fixture.write(SOURCE, "inline constexpr unsigned kVersion = 2U;\n")
        fixture.baseline(
            f"{CONTRACT}\tdemo\tpod-wire\t2\t{SOURCE}\tkVersion = 2U\t{ADR}\n")
        fixture.registry(
            f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\tkVersion = 2U\t{ADR}\n")
        result = fixture.run_gate("--baseline", "baseline.tsv")
        # @scenario quality/platform-contracts#Version decrease is rejected
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(CONTRACT, result.stdout)
        self.assertIn("decreased from 2 to 1", result.stdout)

    def test_removed_contract_rejected(self) -> None:
        fixture = self.fixture()
        fixture.baseline(ROW + "\n")
        fixture.registry("")
        result = fixture.run_gate("--baseline", "baseline.tsv")
        # @scenario quality/platform-contracts#Removed contract is rejected
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(CONTRACT, result.stdout)
        self.assertIn("removed", result.stdout)

    def test_source_marker_drift_fails(self) -> None:
        fixture = self.fixture()
        fixture.baseline(ROW + "\n")
        fixture.write(SOURCE, "inline constexpr unsigned kVersion = 9U;\n")
        result = fixture.run_gate("--baseline", "baseline.tsv")
        # @scenario quality/platform-contracts#Source marker drift fails
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(CONTRACT, result.stdout)
        self.assertIn(SOURCE, result.stdout)
        self.assertIn("kVersion = 1U", result.stdout)

    def test_malformed_or_stale_registry_row_fails(self) -> None:
        cases = {
            "duplicate": (ROW + "\n" + ROW + "\n", "duplicate row"),
            "unknown kind": (
                f"{CONTRACT}\tdemo\tunknown-kind\t1\t{SOURCE}\tkVersion = 1U\t{ADR}\n",
                "unknown kind"),
            "missing owner": (
                f"{CONTRACT}\t\tpod-wire\t1\t{SOURCE}\tkVersion = 1U\t{ADR}\n",
                "owner is required"),
            "missing source": (
                f"{CONTRACT}\tdemo\tpod-wire\t1\t\tkVersion = 1U\t{ADR}\n",
                "source is required"),
            "missing adr": (
                f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\tkVersion = 1U\t\n",
                "adr is required"),
            "missing marker": (
                f"{CONTRACT}\tdemo\tpod-wire\t1\t{SOURCE}\t\t{ADR}\n",
                "marker is required"),
            "malformed version": (
                f"{CONTRACT}\tdemo\tpod-wire\tv1\t{SOURCE}\tkVersion = 1U\t{ADR}\n",
                "positive integer"),
            "bad path": (
                f"{CONTRACT}\tdemo\tpod-wire\t1\t../escape.hpp\tkVersion = 1U\t{ADR}\n",
                "repo-relative POSIX path"),
        }
        for name, (rows, expected) in cases.items():
            with self.subTest(name=name):
                fixture = self.fixture()
                fixture.baseline("")
                fixture.registry(rows)
                result = fixture.run_gate("--baseline", "baseline.tsv")
                # @scenario quality/platform-contracts#Malformed or stale registry row fails
                self.assertEqual(result.returncode, 1,
                                 result.stdout + result.stderr)
                self.assertIn("platform-contracts:", result.stdout)
                self.assertIn(expected, result.stdout)

        fixture = self.fixture()
        fixture.baseline("")
        fixture.write(
            f"docs/adr/{ADR}",
            "# ADR 0104: Demo platform contracts\n\n"
            "- **Status:** Proposed\n\n"
            "The `platform-contracts` registry records `demo-contract`.\n")
        not_accepted = fixture.run_gate("--baseline", "baseline.tsv")
        self.assertEqual(not_accepted.returncode, 1,
                         not_accepted.stdout + not_accepted.stderr)
        self.assertIn("is not Accepted", not_accepted.stdout)

    def test_explicit_baseline_errors_exit_two(self) -> None:
        fixture = self.fixture()
        missing = fixture.run_gate("--baseline", "does-not-exist.tsv")
        self.assertEqual(missing.returncode, 2,
                         missing.stdout + missing.stderr)
        self.assertIn("cannot read baseline", missing.stderr)

        fixture.write("baseline.tsv", "not a baseline header\n")
        malformed = fixture.run_gate("--baseline", "baseline.tsv")
        self.assertEqual(malformed.returncode, 2,
                         malformed.stdout + malformed.stderr)
        self.assertIn("invalid baseline", malformed.stderr)

    def test_accepted_json_schema_profiles_contract_kind(self) -> None:
        fixture = self.fixture()
        fixture.baseline("")
        (fixture.root / "tools/nexigen-observe").mkdir(parents=True, exist_ok=True)
        fixture.write("quality/json-schema-profiles.tsv",
                      "# schema_profiles 1\n")
        fixture.write(
            "docs/adr/0123-demo-profiles.md",
            "# ADR 0123: Demo profile contract\n\n"
            "- **Status:** Accepted\n"
            "- **Date:** 2026-12-27\n\n"
            "The `platform-contracts` registry records `json-schema-profiles`.\n")
        fixture.registry(
            "json-schema-profiles\ttools/nexigen-observe\tjson-schema-profiles\t1\t"
            "quality/json-schema-profiles.tsv\tschema_profiles 1\t"
            "0123-demo-profiles.md\n")
        result = fixture.run_gate("--baseline", "baseline.tsv", "--report")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("json-schema-profiles", result.stdout)
        self.assertIn("kind=json-schema-profiles", result.stdout)

    def test_unchanged_registered_contracts_pass(self) -> None:
        fixture = self.fixture()
        fixture.baseline(ROW + "\n")
        result = fixture.run_gate("--baseline", "baseline.tsv")
        # @scenario quality/platform-contracts#Unchanged registered contracts pass
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("1 contract(s)", result.stdout)


if __name__ == "__main__":
    unittest.main()
