#!/usr/bin/env python3
"""Configure-only packaging contract checks for the optional CLI tools.

Configures temporary trees with `NEXIGEN_BUILD_TOOLS=ON` and
`NEXIGEN_BUILD_TOOLS=OFF` and proves the generated install rules include or
omit `nexigen-export` (and that the retired `nexigen-hub` target is absent),
without configuring a compiler or building libraries.

Usage:
  packaging_contract_test.py --source-dir DIR --build-dir DIR --cmake PATH
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

INFRASTRUCTURE_TARGETS = (
    "nexigen-exec", "nexigen-recd", "nexigen-chronod", "nexigen-sm", "nexigen-phmd",
)
TOOL_TARGETS = ("nexigen-export",)
DEFAULT_OPTIONS = (
    "-G", "Ninja",
    "-DCMAKE_BUILD_TYPE=Debug",
    "-DNEXIGEN_BUILD_TESTS=OFF",
    "-DNEXIGEN_BUILD_EXAMPLES=OFF",
    "-DNEXIGEN_ENABLE_COM=OFF",
)


def configure(cmake: str, source: Path, directory: Path, tools: str,
              extra: list[str]) -> bool:
    command = [
        cmake, "-S", str(source), "-B", str(directory),
        *DEFAULT_OPTIONS, f"-DNEXIGEN_BUILD_TOOLS={tools}", *extra,
    ]
    result = subprocess.run(command, capture_output=True, text=True, timeout=600)
    if result.returncode != 0:
        print(f"packaging contract test FAILED: configure {directory.name} "
              f"exited {result.returncode}")
        print((result.stderr or result.stdout).strip()[-2000:])
        return False
    return True


def targets(cmake: str, directory: Path) -> str:
    result = subprocess.run([cmake, "--build", str(directory), "--target", "help"],
                            capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        return ""
    return result.stdout


def target_present(help_text: str, target: str) -> bool:
    return any(line.strip().startswith(f"{target}:") for line in help_text.splitlines())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source-dir", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--cmake", required=True)
    args = parser.parse_args()
    source = Path(args.source_dir).resolve()
    nlohmann = Path(args.build_dir) / "_deps" / "nlohmann_json-src"
    reuse = []
    if nlohmann.is_dir():
        reuse.append(f"-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON={nlohmann}")
    with tempfile.TemporaryDirectory(prefix="nexigen-packaging-") as directory:
        root = Path(directory)
        enabled_dir = root / "tools-on"
        disabled_dir = root / "tools-off"
        if not configure(args.cmake, source, enabled_dir, "ON", reuse):
            return 1
        if not configure(args.cmake, source, disabled_dir, "OFF", reuse):
            return 1

        enabled_targets = targets(args.cmake, enabled_dir)
        disabled_targets = targets(args.cmake, disabled_dir)
        install_file = enabled_dir / "tools" / "cmake_install.cmake"
        if not install_file.is_file():
            print("packaging contract test FAILED: tools ON did not generate "
                  "tools/cmake_install.cmake")
            return 1
        install_text = install_file.read_text(encoding="utf-8", errors="ignore")
        for target in TOOL_TARGETS:
            if target not in install_text:
                print(f"packaging contract test FAILED: tools ON install rules "
                      f"omit {target}")
                return 1
            if not target_present(enabled_targets, target):
                print(f"packaging contract test FAILED: tools ON target help "
                      f"omits {target}")
                return 1
        for removed in ("nexigen-hub", "nexigen_hub"):
            if removed in install_text or target_present(enabled_targets, removed):
                print(f"packaging contract test FAILED: retired {removed} is still "
                      f"defined or installed")
                return 1
        # @scenario packaging#COM-free configure omits infrastructure executables
        for target in INFRASTRUCTURE_TARGETS:
            if target_present(enabled_targets, target):
                print(f"packaging contract test FAILED: COM-free configure still "
                      f"defines {target}")
                return 1

        # @scenario packaging#Tools are skipped when disabled
        if (disabled_dir / "tools" / "cmake_install.cmake").exists():
            print("packaging contract test FAILED: tools OFF generated "
                  "tools/cmake_install.cmake")
            return 1
        for target in (*TOOL_TARGETS, *INFRASTRUCTURE_TARGETS):
            if target_present(disabled_targets, target):
                print(f"packaging contract test FAILED: tools OFF still lists "
                      f"{target}")
                return 1

    print("packaging contract test: COM-free configure omits infrastructure "
          "executables; tools ON installs nexigen-export and omits retired "
          "nexigen-hub; tools OFF omits tools")
    return 0


if __name__ == "__main__":
    sys.exit(main())

# @scenario packaging#Com-free libraries remain buildable
# @scenario packaging#Global COM-free matrix removal stays separate
