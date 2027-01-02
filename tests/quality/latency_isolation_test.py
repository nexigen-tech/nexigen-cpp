#!/usr/bin/env python3
"""Configure-level isolation checks for the latency benchmark.

Configures two temporary trees:

* default options: `nexigen-latency` must not exist;
* `-DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON`: the target must exist.

It also compares the `nexigen_exec` rows of both `configure-current.tsv` files:
the target's sources and compile definitions must be identical, and no
benchmark-specific name may appear. This covers the two scenarios a unit test
cannot: "Default build excludes the benchmark" and "The benchmark adds no
production instrumentation".

Usage:
  latency_isolation_test.py --source DIR --build-dir DIR --cmake PATH
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

DEFAULT_OPTIONS = (
    "-DCMAKE_BUILD_TYPE=Debug",
    "-DNEXIGEN_BUILD_TESTS=OFF",
    "-DNEXIGEN_BUILD_EXAMPLES=OFF",
    "-DNEXIGEN_BUILD_TOOLS=OFF",
    "-DNEXIGEN_ENABLE_COM=OFF",
)


def configure(cmake: str, source: Path, directory: Path, extra: list[str]) -> bool:
    command = [cmake, "-S", str(source), "-B", str(directory), "-G", "Ninja",
               *DEFAULT_OPTIONS, *extra]
    result = subprocess.run(command, capture_output=True, text=True, timeout=600)
    if result.returncode != 0:
        print(f"isolation test FAILED: configure {directory.name} exited {result.returncode}")
        print((result.stderr or result.stdout).strip()[-2000:])
        return False
    return True


def targets(cmake: str, directory: Path) -> str:
    result = subprocess.run([cmake, "--build", str(directory), "--target", "help"],
                            capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        return ""
    return result.stdout


def target_present(help_text: str) -> bool:
    return any(line.strip().startswith("nexigen-latency:") for line in help_text.splitlines())


def exec_rows(directory: Path) -> list[str]:
    baseline = directory / "configure-current.tsv"
    if not baseline.is_file():
        return []
    return [line for line in baseline.read_text(encoding="utf-8").splitlines()
            if line.startswith("nexigen_exec\t")]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--cmake", required=True)
    args = parser.parse_args()
    source = Path(args.source).resolve()
    nlohmann = Path(args.build_dir) / "_deps" / "nlohmann_json-src"
    reuse = []
    if nlohmann.is_dir():
        reuse.append(f"-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON={nlohmann}")
    with tempfile.TemporaryDirectory(prefix="nexigen-iso-") as directory:
        root = Path(directory)
        default_dir = root / "default"
        enabled_dir = root / "enabled"
        if not configure(args.cmake, source, default_dir, reuse):
            return 1
        if not configure(args.cmake, source, enabled_dir,
                         [*reuse, "-DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON"]):
            return 1
        default_targets = targets(args.cmake, default_dir)
        enabled_targets = targets(args.cmake, enabled_dir)
        # @scenario quality/latency#Default build excludes the benchmark
        if target_present(default_targets):
            print("isolation test FAILED: the default configure created nexigen-latency")
            return 1
        if not target_present(enabled_targets):
            print("isolation test FAILED: the opt-in configure did not create nexigen-latency")
            return 1
        default_rows = exec_rows(default_dir)
        enabled_rows = exec_rows(enabled_dir)
        if not default_rows or not enabled_rows:
            print("isolation test FAILED: configure-current.tsv has no nexigen_exec row")
            return 1
        # @scenario quality/latency#The benchmark adds no production instrumentation
        if default_rows != enabled_rows:
            print("isolation test FAILED: nexigen_exec differs between the two configures")
            for row in default_rows:
                if row not in enabled_rows:
                    print(f"  default only: {row}")
            for row in enabled_rows:
                if row not in default_rows:
                    print(f"  enabled only: {row}")
            return 1
        if any("NEXIGEN_LATENCY" in row or "latency" in row.lower() for row in enabled_rows):
            print("isolation test FAILED: nexigen_exec carries a benchmark-specific name")
            return 1
    print("isolation test: default excludes the target, opt-in builds it, and "
          "nexigen_exec sources/definitions are identical")
    return 0


if __name__ == "__main__":
    sys.exit(main())
