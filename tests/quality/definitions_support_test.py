#!/usr/bin/env python3
"""Scenario tests for cmake/check_definitions_support.py (ADR 0051)."""

from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT = REPO_ROOT / "cmake" / "check_definitions_support.py"
SPEC = importlib.util.spec_from_file_location("check_definitions_support", SCRIPT)
definitions_support = importlib.util.module_from_spec(SPEC)
assert SPEC is not None and SPEC.loader is not None
SPEC.loader.exec_module(definitions_support)

HEADER = definitions_support.MANIFEST_HEADER + "\n"
EXPECTED = {
    "nexigen/app/detail/application_impl_definitions.hpp": ("com_only", "app"),
    "nexigen/app/detail/application_impl_state.hpp": ("com_only", "app"),
    "nexigen/app/detail/application_instruments_definitions.hpp": ("com_only", "app"),
    "nexigen/app/detail/com_policy_impl.hpp": ("com_only", "app"),
    "nexigen/app/detail/telemetry_core_impl.hpp": ("both", "app"),
    "nexigen/app/detail/policies_impl.hpp": ("both", "app"),
    "nexigen/metrics/detail/meter_impl.hpp": ("both", "metrics"),
    "nexigen/synchro/detail/sync_faults.hpp": ("com_only", "synchro"),
    "nexigen/synchro/detail/sync_generator_impl.hpp": ("com_only", "synchro"),
    "nexigen/synchro/detail/sync_consumer_impl.hpp": ("com_only", "synchro"),
    "nexigen/synchro/detail/sync_runner_impl.hpp": ("com_only", "synchro"),
    "nexigen/tracing/detail/tracer_provider_impl.hpp": ("both", "tracing"),
}
BOTH = {
    "nexigen/app/detail/telemetry_core_impl.hpp",
    "nexigen/app/detail/policies_impl.hpp",
    "nexigen/metrics/detail/meter_impl.hpp",
    "nexigen/tracing/detail/tracer_provider_impl.hpp",
}


def write_fixture(root: Path, manifest: str) -> Path:
    for header in (
        "nexigen/app/detail/foo.hpp",
        "nexigen/app/detail/bar.hpp",
        "nexigen/metrics/detail/meter.hpp",
    ):
        path = root / "include" / header
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n", encoding="utf-8")
    adr_dir = root / "docs" / "adr"
    adr_dir.mkdir(parents=True, exist_ok=True)
    (adr_dir / "0010-test.md").write_text("# ADR\n", encoding="utf-8")
    (adr_dir / "0050-meter.md").write_text("# ADR\n", encoding="utf-8")
    manifest_path = root / "cmake" / "definitions-support.tsv"
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(manifest, encoding="utf-8")
    return manifest_path


def valid_rows() -> str:
    return HEADER + (
        "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo support\n"
        "nexigen/app/detail/bar.hpp\tcom_only\tapp\t0010/0050\tbar support\n"
        "nexigen/metrics/detail/meter.hpp\tboth\tmetrics\t0050\tmeter support\n"
    )


class CommittedManifestTest(unittest.TestCase):
    def test_committed_manifest_is_exactly_the_twelve_headers(self) -> None:
        rows, errors = definitions_support.load_manifest(REPO_ROOT)
        self.assertEqual(errors, [])
        actual = {row["header"]: (row["com_mode"], row["owner"]) for row in rows}
        self.assertEqual(actual, EXPECTED)
        self.assertEqual(len(rows), 12)
        both = [row for row in rows if row["com_mode"] == "both"]
        com_only = [row for row in rows if row["com_mode"] == "com_only"]
        self.assertEqual(len(both), 4)
        self.assertEqual(len(com_only), 8)

    def test_every_row_has_an_existing_header_adr_and_reason(self) -> None:
        rows, errors = definitions_support.load_manifest(REPO_ROOT)
        self.assertEqual(errors, [])
        for row in rows:
            self.assertTrue((REPO_ROOT / "include" / row["header"]).is_file(),
                            row["header"])
            self.assertTrue(row["reason"].strip(), row["header"])
            for token in row["adr"].split("/"):
                self.assertTrue(
                    list((REPO_ROOT / "docs" / "adr").glob(f"{token}-*.md")),
                    f"missing ADR {token} for {row['header']}")

    def test_selection_follows_com_mode(self) -> None:
        rows, errors = definitions_support.load_manifest(REPO_ROOT)
        self.assertEqual(errors, [])
        self.assertEqual(definitions_support.allowed_for_com(rows, False), BOTH)
        self.assertEqual(
            definitions_support.allowed_for_com(rows, True), set(EXPECTED))

    def test_gate_cli_passes_and_reports_counts(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--root", str(REPO_ROOT)],
            capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("definitions-support: ok (12 headers: 4 both, 8 com_only)",
                      result.stdout)

    def test_self_test_passes(self) -> None:
        result = subprocess.run(
            [sys.executable, str(SCRIPT), "--self-test"],
            capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


class SyntheticManifestTest(unittest.TestCase):
    def test_adding_a_row_changes_only_manifest_results(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            manifest = write_fixture(root, valid_rows() + (
                "nexigen/app/detail/extra.hpp\tcom_only\tapp\t0010\textra support\n"))
            extra = root / "include" / "nexigen" / "app" / "detail" / "extra.hpp"
            extra.write_text("#pragma once\n", encoding="utf-8")
            rows, errors = definitions_support.load_manifest(root)
            self.assertEqual(errors, [])
            self.assertEqual(len(rows), 4)
            self.assertNotIn("nexigen/app/detail/extra.hpp",
                             definitions_support.allowed_for_com(rows, False))
            self.assertIn("nexigen/app/detail/extra.hpp",
                          definitions_support.allowed_for_com(rows, True))
            self.assertTrue(manifest.is_file())

    def test_invalid_manifests_fail_with_diagnostics(self) -> None:
        cases = {
            "missing manifest": None,
            "missing header": "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\n",
            "wrong field count": HEADER + "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\n",
            "duplicate row": HEADER + (
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tone\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\ttwo\n"),
            "unknown mode": HEADER + "nexigen/app/detail/foo.hpp\tcom\tapp\t0010\tfoo\n",
            "missing file": HEADER + (
                "nexigen/app/detail/missing.hpp\tboth\tapp\t0010\tfoo\n"),
            "wrong owner": HEADER + "nexigen/app/detail/foo.hpp\tboth\tmetrics\t0010\tfoo\n",
            "bad adr token": HEADER + "nexigen/app/detail/foo.hpp\tboth\tapp\t10\tfoo\n",
            "missing adr file": HEADER + (
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0099\tfoo\n"),
            "missing reason": HEADER + "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\t\n",
            "bad header path": HEADER + (
                "../include/nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\n"),
            "inline comment": HEADER + (
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\t# comment\n"),
        }
        for name, content in cases.items():
            with self.subTest(case=name), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                if content is None:
                    rows, errors = definitions_support.load_manifest(root)
                else:
                    write_fixture(root, content)
                    rows, errors = definitions_support.load_manifest(root)
                # @scenario quality/definition-of-done#Invalid registry fails fast
                self.assertTrue(errors, f"{name} was accepted")
                self.assertTrue(any(error.startswith("definitions-support")
                                    for error in errors))
                if name in ("unknown mode", "missing reason", "wrong owner"):
                    self.assertTrue(any("com_mode" in error or "reason" in error or
                                        "owner" in error for error in errors), errors)
                if name == "duplicate row":
                    self.assertTrue(any("duplicate header" in error for error in errors),
                                    errors)
                if content is None:
                    self.assertEqual(rows, [])

    def test_cli_exit_codes_for_valid_invalid_and_missing(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            payload = valid_rows()
            for header in (
                "nexigen/app/detail/foo.hpp",
                "nexigen/app/detail/bar.hpp",
                "nexigen/metrics/detail/meter.hpp",
            ):
                path = root / "include" / header
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("#pragma once\n", encoding="utf-8")
            adr_dir = root / "docs" / "adr"
            adr_dir.mkdir(parents=True, exist_ok=True)
            (adr_dir / "0010-test.md").write_text("# ADR\n", encoding="utf-8")
            (adr_dir / "0050-meter.md").write_text("# ADR\n", encoding="utf-8")
            missing = subprocess.run(
                [sys.executable, str(SCRIPT), "--root", str(root)],
                capture_output=True, text=True, check=False)
            self.assertEqual(missing.returncode, 2, missing.stdout + missing.stderr)
            manifest = root / "cmake" / "definitions-support.tsv"
            manifest.parent.mkdir(parents=True, exist_ok=True)
            manifest.write_text(payload, encoding="utf-8")
            valid = subprocess.run(
                [sys.executable, str(SCRIPT), "--root", str(root)],
                capture_output=True, text=True, check=False)
            self.assertEqual(valid.returncode, 0, valid.stdout + valid.stderr)
            manifest.write_text(HEADER + "bad row\n", encoding="utf-8")
            invalid = subprocess.run(
                [sys.executable, str(SCRIPT), "--root", str(root)],
                capture_output=True, text=True, check=False)
            self.assertEqual(invalid.returncode, 1, invalid.stdout + invalid.stderr)


    def test_install_rules_and_packaging_follow_registry_com_modes(self) -> None:
        cmake_install = (REPO_ROOT / "cmake" / "DefinitionsSupport.cmake").read_text(
            encoding="utf-8")
        smoke = (REPO_ROOT / "tests" / "packaging" / "smoke_test.sh").read_text(
            encoding="utf-8")
        # @scenario quality/definition-of-done#Installed set follows the COM mode
        self.assertIn("if(NEXIGEN_ENABLE_COM)", cmake_install)
        self.assertIn("set(_mode COM)", cmake_install)
        self.assertIn("set(_mode NOCOM)", cmake_install)
        self.assertIn('DEFINITIONS_SUPPORT_TSV="$SOURCE_DIR/cmake/definitions-support.tsv"',
                      smoke)
        self.assertIn('FORBIDDEN_SUPPORT["$header"]=1', smoke)
        self.assertIn("COM-only definitions-support header installed in COM-free package",
                      smoke)
        self.assertIn('[[ -f "$NEXIGEN_INCLUDE/${header#nexigen/}" ]]', smoke)


class ConsumerConsistencyTest(unittest.TestCase):
    def test_layering_gate_uses_the_shared_loader(self) -> None:
        layering_path = REPO_ROOT / "cmake" / "check_layering.py"
        text = layering_path.read_text(encoding="utf-8")
        self.assertIn("check_definitions_support", text)
        self.assertNotIn("DEFINITIONS_SUPPORT = frozenset", text)

    def test_install_surface_uses_the_shared_loader(self) -> None:
        text = (REPO_ROOT / "tests" / "quality" / "install_surface_test.py").read_text(
            encoding="utf-8")
        self.assertIn("check_definitions_support", text)
        self.assertNotIn("DEFINITIONS_SUPPORT = {", text)

    # @scenario quality/definition-of-done#One registry drives all consumers
    def test_registry_drives_cmake_layering_install_surface_and_packaging(self) -> None:
        root_cmake = (REPO_ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        install_cmake = (REPO_ROOT / "cmake" / "DefinitionsSupport.cmake").read_text(
            encoding="utf-8")
        layering = (REPO_ROOT / "cmake" / "check_layering.py").read_text(
            encoding="utf-8")
        install_test = (REPO_ROOT / "tests" / "quality" / "install_surface_test.py").read_text(
            encoding="utf-8")
        smoke = (REPO_ROOT / "tests" / "packaging" / "smoke_test.sh").read_text(
            encoding="utf-8")
        self.assertIn("nexigen_install_definitions_support()", root_cmake)
        self.assertIn("cmake/definitions-support.tsv", install_cmake)
        self.assertIn("from check_definitions_support import", layering)
        self.assertIn("check_definitions_support", install_test)
        self.assertIn("cmake/definitions-support.tsv", smoke)
        self.assertNotIn("DEFINITIONS_SUPPORT = frozenset", layering)


if __name__ == "__main__":
    unittest.main()
