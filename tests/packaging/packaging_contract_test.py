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
import json
import os
import re
import shlex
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



STUB_TARGETS = ("nexigen_com",)


def stub_smoke(cmake: str, source: Path, reuse: list[str]) -> bool:
    """Configure and build the stub backend without iceoryx2."""
    with tempfile.TemporaryDirectory(prefix="nexigen-stub-smoke-") as directory:
        build = Path(directory) / "build"
        baseline = Path(directory) / "configure-stub.tsv"
        command = [
            cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
            "-DCMAKE_BUILD_TYPE=Debug",
            "-DNEXIGEN_BUILD_TESTS=OFF",
            "-DNEXIGEN_BUILD_EXAMPLES=OFF",
            "-DNEXIGEN_BUILD_TOOLS=OFF",
            "-DNEXIGEN_BUILD_OBSERVE=OFF",
            "-DNEXIGEN_ENABLE_COM=ON",
            "-DNEXIGEN_COM_BACKEND=stub",
            f"-DNEXIGEN_CONFIGURE_BASELINE={baseline}",
            *reuse,
        ]
        result = subprocess.run(command, capture_output=True, text=True, timeout=600)
        if result.returncode != 0:
            print("packaging contract test FAILED: stub configure failed")
            print((result.stderr or result.stdout).strip()[-2000:])
            return False
        cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="ignore")
        if "NEXIGEN_COM_BACKEND:STRING=stub" not in cache:
            print("packaging contract test FAILED: stub backend not in CMakeCache")
            return False
        baseline_text = baseline.read_text(encoding="utf-8", errors="ignore").lower()
        if "iceoryx2-cxx" in baseline_text or "iox2" in baseline_text:
            print("packaging contract test FAILED: stub configure baseline references iceoryx2")
            return False
        # Keep the nested stub build bounded so it cannot starve concurrent
        # timing-sensitive quality tests when the shared lock is not held.
        build_result = subprocess.run(
            [cmake, "--build", str(build), "--target", *STUB_TARGETS, "-j", "4"],
            capture_output=True, text=True, timeout=600)
        if build_result.returncode != 0:
            print("packaging contract test FAILED: stub build failed")
            print((build_result.stderr or build_result.stdout).strip()[-3000:])
            return False
        commands = build / "compile_commands.json"
        if not commands.is_file():
            print("packaging contract test FAILED: stub compile_commands.json is missing")
            return False
        for entry in json.loads(commands.read_text(encoding="utf-8")):
            for token in shlex.split(entry.get("command", "")):
                if token.startswith(("-I", "-isystem", "-iquote")) and \
                        re.search("iox2|iceoryx2", token, re.IGNORECASE):
                    print(f"packaging contract test FAILED: stub compile command leaks {token}")
                    return False
                if token.startswith("-D") and \
                        re.search("iox2|iceoryx2", token, re.IGNORECASE):
                    print(f"packaging contract test FAILED: stub compile definition leaks {token}")
                    return False
    return True


def unknown_backend_fails(cmake: str, source: Path, reuse: list[str]) -> bool:
    with tempfile.TemporaryDirectory(prefix="nexigen-bad-backend-") as directory:
        result = subprocess.run(
            [cmake, "-S", str(source), "-B", str(Path(directory) / "build"), "-G", "Ninja",
             "-DNEXIGEN_ENABLE_COM=ON", "-DNEXIGEN_COM_BACKEND=invalid-backend",
             "-DNEXIGEN_BUILD_TESTS=OFF", "-DNEXIGEN_BUILD_EXAMPLES=OFF",
             "-DNEXIGEN_BUILD_TOOLS=OFF", "-DNEXIGEN_BUILD_OBSERVE=OFF", *reuse],
            capture_output=True, text=True, timeout=300)
        if result.returncode == 0:
            print("packaging contract test FAILED: unknown backend configured successfully")
            return False
        text = " ".join((result.stderr + result.stdout).split())
        if "Unsupported NEXIGEN_COM_BACKEND" not in text or "iceoryx2, stub" not in text:
            print("packaging contract test FAILED: unknown backend diagnostic lacks allowed values")
            return False
    return True


def main() -> int:
    # Background nested builds must never starve concurrent timing-sensitive
    # quality tests when the shared heavy-COM lock is not held.
    try:
        os.nice(19)
    except OSError:
        pass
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

    real_com = ((source / "CMakeLists.txt").is_file()
                and "NEXIGEN_COM_BACKEND" in (source / "CMakeLists.txt").read_text(
                    encoding="utf-8", errors="ignore")
                and (source / "src" / "com" / "CMakeLists.txt").is_file())
    if real_com:
        if not unknown_backend_fails(args.cmake, source, reuse):
            return 1
        if not stub_smoke(args.cmake, source, reuse):
            return 1

    print("packaging contract test: COM-free configure omits infrastructure "
          "executables; tools ON installs nexigen-export and omits retired "
          "nexigen-hub; tools OFF omits tools; unknown backend fails; stub "
          "configure/build links without iceoryx2")
    return 0


if __name__ == "__main__":
    sys.exit(main())

# @scenario packaging#Com-free libraries remain buildable
# @scenario packaging#Global COM-free matrix removal stays separate
