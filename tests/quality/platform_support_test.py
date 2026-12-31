#!/usr/bin/env python3
"""Scenario tests for capability quality/platform-support (ADR 0141)."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "cmake"
CAPABILITY = "quality/platform-support"
FORBIDDEN = "cross-" + "platform"
sys.path.insert(0, str(CMAKE))
import check_architecture_docs as docs_gate  # noqa: E402

EXPECTED_MODULES = {
    "app", "canopen", "chrono", "com", "contracts", "core", "diagnostics",
    "exec", "hw", "logging", "metrics", "phm", "recorder", "runtime", "sm",
    "synchro", "tracing", "wire",
}
ACTIVE_DOCS = (
    "README.md", "AGENTS.md", "docs/architecture.md", "docs/project-brief.md",
    "docs/project-overview.md", "docs/project-overview-rus.md",
    "docs/platform-support.md", "docs/agents/quality-gates.md",
    "docs/articles/chrono.md", "docs/articles/platform.md", "docs/time-base.md",
)


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def config_text(modules: tuple[str, ...] = ("core", "runtime"),
                project: str = "Project: nexigen-cpp — Linux-only C++23 core.") -> str:
    lines = [
        "schema: spec-driven",
        "",
        "context: |",
        f"  {project}",
        "  Namespace & Directory Mapping:",
    ]
    for module in sorted(modules):
        lines.append(
            f"  - nexigen::{module} -> include/nexigen/{module}/, src/{module}/")
    lines += ["", "  Strict mandates follow."]
    return "\n".join(lines) + "\n"


def write_fixture(root: Path, config: str,
                  modules: tuple[str, ...] = ("core", "runtime")) -> None:
    (root / "cmake").mkdir(parents=True, exist_ok=True)
    (root / "openspec").mkdir(parents=True, exist_ok=True)
    rank_lines = ["# module\trank\tnote"] + [
        f"{module}\t{index}\tfixture" for index, module in enumerate(modules)]
    (root / "cmake" / "layering.tsv").write_text(
        "\n".join(rank_lines) + "\n", encoding="utf-8")
    (root / "openspec" / "config.yaml").write_text(config, encoding="utf-8")


def run_cmake(args: list[str]) -> subprocess.CompletedProcess[str]:
    cmake = shutil.which("cmake")
    assert cmake is not None, "cmake not found"
    return subprocess.run([cmake, *args], cwd=ROOT, capture_output=True,
                          text=True, timeout=120)


class PlatformSupportTest(unittest.TestCase):
    # @scenario quality/platform-support#Tier 1 and Tier 2 are documented consistently
    def test_tier_documentation_consistent(self) -> None:
        doc = read("docs/platform-support.md")
        adr = read("docs/adr/0141-platform-support-and-build-profiles.md")
        readme = read("README.md")
        config = read("openspec/config.yaml")
        for name, text in (("docs/platform-support.md", doc),
                           ("ADR 0141", adr), ("README.md", readme),
                           ("openspec/config.yaml", config)):
            self.assertNotIn(FORBIDDEN, text.lower(), name)
        for name, text in (("docs/platform-support.md", doc), ("ADR 0141", adr)):
            lowered = text.lower()
            for token in ("linux x86-64", "linux arm64", "experimental",
                          "no ci, latency, abi", "unsupported", "windows",
                          "macos", "bsd"):
                self.assertIn(token, lowered, (name, token))
        self.assertIn("tier 1", adr.lower())
        self.assertIn("tier 2", adr.lower())
        self.assertIn("tier 1 is linux x86-64", readme.lower())
        self.assertIn("tier 2 is experimental linux arm64", readme.lower())
        self.assertIn("non-linux platforms are unsupported", readme.lower())
        self.assertIn("no ci, latency, abi or package guarantees", readme.lower())
        self.assertIn("tier 1 linux x86-64", config.lower())
        self.assertIn("tier 2 experimental linux arm64", config.lower())
        self.assertIn("non-linux platforms unsupported", config.lower())

    # @scenario quality/platform-support#Non-Linux configure fails closed
    def test_non_linux_configure_fails_closed(self) -> None:
        text = read("CMakeLists.txt")
        project_at = text.index("project(nexigen-cpp")
        guard_at = text.index('if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")')
        endif_at = text.index("\nendif()", guard_at)
        subdir_at = text.index("add_subdirectory(src/core)")
        self.assertLess(project_at, guard_at)
        self.assertLess(endif_at, subdir_at)
        guard = text[guard_at:endif_at + len("\nendif()")]
        lowered = guard.lower()
        for token in ("fatal_error", "linux-only", "tier 1 linux x86-64",
                      "tier 2 linux arm64 experimental"):
            self.assertIn(token, lowered, token)
        with tempfile.TemporaryDirectory(prefix="nexigen-platform-nonlinux-") as tmp:
            result = run_cmake([
                "-S", str(ROOT), "-B", str(Path(tmp) / "build"),
                "-DCMAKE_SYSTEM_NAME=Windows",
                "-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY",
                "-DNEXIGEN_BUILD_TESTS=OFF",
                "-DNEXIGEN_BUILD_EXAMPLES=OFF",
                "-DNEXIGEN_BUILD_TOOLS=OFF",
            ])
            combined = " ".join((result.stdout + result.stderr).lower().split())
            self.assertNotEqual(result.returncode, 0, combined)
            self.assertIn("linux-only", combined)
            self.assertIn("tier 1 linux x86-64", combined)
            self.assertIn("tier 2 linux arm64 experimental", combined)

    # @scenario quality/platform-support#Linux x86-64 configure remains available
    def test_linux_configure_remains_available(self) -> None:
        text = read("CMakeLists.txt")
        self.assertRegex(text, r"option\(NEXIGEN_ENABLE_COM\s+\"[^\"]*\"\s+OFF\)")
        for token in ("NEXIGEN_COM_BACKEND", '"iceoryx2"', '"stub"',
                      "NEXIGEN_BUILD_TESTS", "NEXIGEN_BUILD_EXAMPLES",
                      "NEXIGEN_BUILD_TOOLS"):
            self.assertIn(token, text, token)
        guard_at = text.index('if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")')
        endif_at = text.index("\nendif()", guard_at) + len("\nendif()")
        with tempfile.TemporaryDirectory(prefix="nexigen-platform-linux-") as tmp:
            script = Path(tmp) / "guard.cmake"
            script.write_text(
                'set(CMAKE_SYSTEM_NAME "Linux")\n'
                + text[guard_at:endif_at] + "\n", encoding="utf-8")
            result = run_cmake(["-P", str(script)])
            self.assertEqual(result.returncode, 0,
                             result.stdout + result.stderr)

    # @scenario quality/platform-support#Base COM-free profile is declared supported
    def test_base_com_free_profile_declared(self) -> None:
        doc = read("docs/platform-support.md").lower()
        for token in ("base / com-free", "`nexigen_enable_com=off` (**default**",
                      "supported base profile", "no rust/iceoryx2", "-fno-rtti",
                      "eight `com_only`", "four `both`", "nexigen-export"):
            self.assertIn(token, doc, token)
        cmake = read("CMakeLists.txt")
        self.assertRegex(
            cmake, r"option\(NEXIGEN_ENABLE_COM\s+\"[^\"]*\"\s+OFF\)")
        optimizations = read("cmake/Optimizations.cmake")
        self.assertIn("if(NEXIGEN_ENABLE_COM)", optimizations)
        self.assertIn("-frtti", optimizations)
        self.assertIn("-fno-rtti", optimizations)
        rows = [line.split("\t") for line in
                read("cmake/definitions-support.tsv").splitlines()
                if line and not line.startswith("#")]
        self.assertEqual(sum(row[1] == "both" for row in rows), 4)
        self.assertEqual(sum(row[1] == "com_only" for row in rows), 8)
        packaging = read("tests/packaging/packaging_contract_test.py")
        self.assertIn("COM-free configure omits infrastructure executables",
                      packaging)

    # @scenario quality/platform-support#Full COM profile separates producer and consumer requirements
    def test_full_com_profile_producer_consumer_requirements(self) -> None:
        doc = read("docs/platform-support.md").lower()
        for token in ("full / com + iceoryx2", "producer", "rust/cargo",
                      "-frtti", "consumer", "self-contained",
                      "find_dependency(iceoryx2-cxx)",
                      "nexigen::_com_backend_iceoryx2"):
            self.assertIn(token, doc, token)
        backend = read("cmake/Iceoryx2Backend.cmake")
        for token in ("nexigen::_com_backend_iceoryx2",
                      "libiceoryx2_cxx.a", "libiceoryx2_ffi_c.a",
                      "EXCLUDE_FROM_ALL"):
            self.assertIn(token, backend, token)
        config_template = read("cmake/nexigenConfig.cmake.in")
        self.assertNotIn("find_dependency(iceoryx2-cxx)", config_template)
        self.assertIn("NEXIGEN_CONFIG_COM_BACKEND_BLOCK", config_template)
        self.assertIn("find_dependency(iceoryx2-cxx)",
                      read("tests/packaging/smoke_test.sh"))

    # @scenario quality/platform-support#Stub remains non-production
    def test_stub_remains_non_production(self) -> None:
        doc = read("docs/platform-support.md").lower()
        for token in ("seam / stub", "non-production, test-only, fail-closed",
                      "absent from production matrix cells and release artifacts",
                      "never claimed as a release profile", "no rust/iceoryx2"):
            self.assertIn(token, doc, token)
        matrix = read("quality/test-matrix.tsv")
        self.assertNotIn("stub", matrix.lower())
        self.assertEqual(len([line for line in matrix.splitlines()
                              if line and not line.startswith("#")]), 8)
        cmake = read("CMakeLists.txt")
        self.assertIn(
            'if(NEXIGEN_ENABLE_COM AND NEXIGEN_COM_BACKEND STREQUAL "iceoryx2")',
            cmake)
        self.assertIn("include(Iceoryx2Backend)", cmake)
        packaging = read("tests/packaging/packaging_contract_test.py")
        self.assertIn("stub_smoke", packaging)
        self.assertIn("stub COM package installed iceoryx2 artifacts",
                      read("tests/packaging/smoke_test.sh"))

    # @scenario quality/platform-support#Config module map matches the layering authority
    def test_config_map_matches_layering_authority(self) -> None:
        self.assertEqual(docs_gate.check_platform_config(ROOT), [])
        table = [line.split("\t") for line in
                 read("cmake/layering.tsv").splitlines()
                 if line and not line.startswith("#")]
        self.assertEqual({row[0] for row in table}, EXPECTED_MODULES)
        rows = re.findall(
            r"^\s*-\s+nexigen::([a-z0-9_]+)\s*->\s+"
            r"include/nexigen/([a-z0-9_]+)/",
            read("openspec/config.yaml"), re.M)
        self.assertEqual(len(rows), 18)
        self.assertEqual({module for module, _ in rows}, EXPECTED_MODULES)
        self.assertTrue(all(module == path for module, path in rows))
        result = subprocess.run(
            [sys.executable, str(CMAKE / "check_architecture_docs.py"),
             "--root", str(ROOT)], cwd=ROOT, capture_output=True, text=True,
            timeout=120)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("platform claim", result.stdout)
        self.assertNotIn("module mapping", result.stdout)

    # @scenario quality/platform-support#Missing extra duplicate or malformed module rows fail closed
    def test_negative_config_fixtures_fail_closed(self) -> None:
        valid = config_text()
        core_row = "  - nexigen::core -> include/nexigen/core/, src/core/\n"
        runtime_row = "  - nexigen::runtime -> include/nexigen/runtime/, src/runtime/\n"
        cases = [
            ("missing", valid.replace(runtime_row, ""),
             "openspec/config.yaml: missing module mapping for 'runtime'"),
            ("extra", valid.replace(
                runtime_row,
                "  - nexigen::ghost -> include/nexigen/ghost/, src/ghost/\n"
                + runtime_row),
             "openspec/config.yaml:7: module mapping 'ghost'"),
            ("duplicate", valid.replace(
                runtime_row, core_row + runtime_row),
             "openspec/config.yaml:7: duplicate module mapping 'core' "
             "(first at line 6)"),
            ("malformed", valid.replace(
                runtime_row, "  - nexigen::runtime include/nexigen/runtime/\n"),
             "openspec/config.yaml:7: malformed namespace mapping row for "
             "module 'runtime'"),
            ("wrong-path", valid.replace(
                "nexigen::core -> include/nexigen/core/",
                "nexigen::core -> include/nexigen/other/"),
             "openspec/config.yaml:6: module 'core' include path"),
        ]
        for name, text, needle in cases:
            with self.subTest(case=name), tempfile.TemporaryDirectory(
                    prefix="nexigen-platform-config-") as tmp:
                root = Path(tmp)
                write_fixture(root, text)
                errors = docs_gate.check_platform_config(root)
                self.assertTrue(any(needle in error for error in errors),
                                (name, errors))
                self.assertTrue(all("openspec/config.yaml:" in error or
                                    "missing module" in error
                                    for error in errors), errors)

    # @scenario quality/platform-support#Cross-platform claim is rejected
    def test_forbidden_claim_rejected(self) -> None:
        text = config_text(
            project=f"Project: nexigen-cpp — {FORBIDDEN} C++23 core.")
        with tempfile.TemporaryDirectory(
                prefix="nexigen-platform-claim-") as tmp:
            root = Path(tmp)
            write_fixture(root, text)
            errors = docs_gate.check_platform_config(root)
            self.assertTrue(any(
                f"openspec/config.yaml:4: forbidden platform claim "
                f"'{FORBIDDEN}'" in error for error in errors), errors)
        self.assertEqual(docs_gate.check_platform_config(ROOT), [])

    # @scenario quality/platform-support#Existing required config markers survive synchronization
    def test_existing_config_markers_survive(self) -> None:
        config = read("openspec/config.yaml")
        for marker in ("ADR 0122", "frozen value", "net-zero",
                       "current ceiling 480", "ADR 0131", "ADR 0132",
                       "0127", "archive-fact-corrections.tsv", "0134",
                       "0135", "0136", "0137", "0138", "0141",
                       "docs/platform-support.md"):
            self.assertIn(marker, config, marker)
        self.assertEqual(docs_gate.check_platform_config(ROOT), [])

    # @scenario quality/platform-support#Canonical platform contract is linked
    def test_canonical_platform_contract_linked(self) -> None:
        links = {
            "README.md": "docs/platform-support.md",
            "docs/architecture.md": "platform-support.md",
            "docs/project-overview.md": "platform-support.md",
            "docs/project-overview-rus.md": "platform-support.md",
            "docs/project-brief.md": "platform-support.md",
            "AGENTS.md": "docs/platform-support.md",
            "openspec/config.yaml": "docs/platform-support.md",
            "mkdocs.yml": "platform-support.md",
        }
        for relative, link in links.items():
            self.assertIn(link, read(relative), relative)
            if relative != "mkdocs.yml":
                self.assertIn("0141", read(relative), relative)
        self.assertTrue((ROOT / "docs/platform-support.md").is_file())
        self.assertIn("0141-platform-support-and-build-profiles.md",
                      read("docs/adr/README.md"))
        for relative in ("docs/architecture.md", "docs/project-overview.md",
                         "docs/project-overview-rus.md",
                         "docs/project-brief.md", "README.md", "AGENTS.md"):
            text = read(relative)
            self.assertIn("Tier 1", text, relative)
            self.assertIn("Tier 2", text, relative)
            self.assertIn("Linux x86-64", text, relative)
            self.assertIn("ARM64", text, relative)

    # @scenario quality/platform-support#Stale platform claims are removed
    def test_stale_platform_claims_removed(self) -> None:
        joined = "\n".join(read(relative) for relative in ACTIVE_DOCS)
        self.assertNotIn(FORBIDDEN, joined.lower())
        self.assertNotIn("x86-64/ARM64", joined)
        self.assertNotIn("Tier 1 ARM64", joined)
        stale = (
            "работает при выключенном", "его не отключает",
            "| `nexigen-chronod` | всегда |",
            "единственный «всегда собирается» демон, без COM",
            "Без gate собираются `nexigen-exec`, `nexigen-chronod`",
            "142 записи", "142 CTest",
        )
        for phrase in stale:
            self.assertNotIn(phrase, joined, phrase)
        self.assertIsNone(re.search(r"\b142\s+(записи|записей|CTest)",
                                    joined))

    def test_capability_bindings_and_registration(self) -> None:
        text = Path(__file__).read_text(encoding="utf-8")
        self.assertLessEqual(len(text.splitlines()), 500)
        annotations = re.findall(
            "@" + r"scenario quality/platform-support#(.+?)\s*$", text, re.M)
        self.assertEqual(len(annotations), 12)
        self.assertEqual(len(set(annotations)), 12)
        spec = (ROOT / "openspec/specs" / CAPABILITY / "spec.md"
                if (ROOT / "openspec/specs" / CAPABILITY / "spec.md").is_file()
                else ROOT / "openspec/changes/platform-support-and-build-profiles"
                / "specs" / CAPABILITY / "spec.md")
        headings = re.findall(r"^#### Scenario:\s*(.+?)\s*$",
                              spec.read_text(encoding="utf-8"), re.M)
        self.assertEqual(set(annotations), set(headings))
        cmake = read("tests/CMakeLists.txt")
        self.assertGreaterEqual(cmake.count("nexigen_platform_support_test"), 4)
        self.assertIn("tests/quality/platform_support_test.py", cmake)
        self.assertIn('LABELS "quality" TIMEOUT 120', cmake)
        self.assertIn("SKIP_RETURN_CODE 77", cmake)


if __name__ == "__main__":
    unittest.main()
