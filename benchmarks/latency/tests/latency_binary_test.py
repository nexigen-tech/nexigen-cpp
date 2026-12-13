#!/usr/bin/env python3
"""Binary-level regression tests for `nexigen-latency`.

Covers the two failure paths a unit test of the checker cannot reach:

* a refused `sched_setaffinity` exits non-zero and writes no artifact;
* a COM-free build exits 2 naming `NEXIGEN_ENABLE_COM=ON` (a COM build must
  produce the complete five-row artifact).

Usage:
  latency_binary_test.py --binary PATH [--com]

Exit status 77 (a CTest skip) when the pin scenario cannot be exercised because
the host allows the candidate CPU.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

PIN_CANDIDATE = 1023  # CPU_SETSIZE - 1; rejected unless the host really has 1024 CPUs


def run(binary: Path, directory: Path, cpu: int | None = None) -> subprocess.CompletedProcess[str]:
    directory.mkdir(parents=True, exist_ok=True)
    output = directory / "latency.tsv"
    command = [str(binary), "--output", str(output), "--file-dir", str(directory)]
    if cpu is not None:
        command.extend(["--cpu", str(cpu)])
    result = subprocess.run(command, capture_output=True, text=True, timeout=300)
    return result


def check_pin_failure(binary: Path, directory: Path) -> bool | None:
    allowed = os.sched_getaffinity(0)
    if PIN_CANDIDATE in allowed:
        print(f"pin test: skipped (CPU {PIN_CANDIDATE} is allowed)")
        return None
    result = run(binary, directory, PIN_CANDIDATE)
    output = directory / "latency.tsv"
    if result.returncode == 0:
        print("pin test FAILED: a refused pin returned 0")
        return False
    if "sched_setaffinity" not in result.stderr:
        print(f"pin test FAILED: stderr does not name sched_setaffinity: {result.stderr!r}")
        return False
    if output.exists():
        print("pin test FAILED: a refused pin wrote an artifact")
        return False
    print("pin test: refused affinity exits non-zero and writes no artifact")
    return True


def check_com(binary: Path, directory: Path, com_enabled: bool) -> bool:
    result = run(binary, directory)
    output = directory / "latency.tsv"
    if com_enabled:
        if result.returncode != 0:
            print(f"com test FAILED: a COM build exited {result.returncode}: {result.stderr!r}")
            return False
        lines = output.read_text(encoding="utf-8").splitlines()
        if len(lines) != 6:
            print(f"com test FAILED: expected 6 artifact lines, got {len(lines)}")
            return False
        print("com test: a COM build wrote the header and five scenario rows")
        return True
    if result.returncode != 2:
        print(f"com test FAILED: a COM-free build exited {result.returncode}, not 2")
        return False
    if "NEXIGEN_ENABLE_COM=ON" not in result.stderr:
        print(f"com test FAILED: the missing-option message is absent: {result.stderr!r}")
        return False
    if output.exists():
        print("com test FAILED: a failed run left a partial artifact")
        return False
    print("com test: a COM-free build exits 2 naming the missing option and writes no artifact")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", required=True)
    parser.add_argument("--com", action="store_true", help="the binary was built with COM")
    args = parser.parse_args()
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        print(f"binary test FAILED: {binary} does not exist")
        return 1
    with tempfile.TemporaryDirectory(prefix="nexigen-latency-test-") as directory:
        root = Path(directory)
        pin_ok = check_pin_failure(binary, root / "pin")
        com_ok = check_com(binary, root / "com", args.com)
    if not com_ok:
        return 1
    if pin_ok is None:
        print("binary test: skipped (the pin scenario is not exercisable on this host)")
        return 77
    return 0 if pin_ok else 1


if __name__ == "__main__":
    sys.exit(main())
