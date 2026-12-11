#!/usr/bin/env python3
"""Fail when a library header writes to stdout/stderr.

Spec `app/compile-surface`, requirement "Library headers do not write to
stderr": headers under `include/nexigen/` must not call `fprintf`, `printf`,
`puts` or `std::cerr`. Cold-path failures return diagnostics; the CLI prints
them.

Usage: check_header_prints.py [--root DIR] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

PRINT = re.compile(r"\b(?:fprintf|printf|puts)\s*\(|std::cerr\b")


def scan(root: Path) -> list[str]:
    base = root / "include" / "nexigen"
    errors: list[str] = []
    for path in sorted(base.rglob("*.hpp")):
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(),
                                       start=1):
            stripped = line.strip()
            if stripped.startswith("//") or stripped.startswith("*"):
                continue
            if PRINT.search(line):
                errors.append(f"{path.relative_to(root).as_posix()}:{number}: {stripped}")
    return errors


def run(root: Path) -> int:
    errors = scan(root)
    if errors:
        for message in errors:
            print(f"header-prints: {message}")
        print(f"header-prints: {len(errors)} violation(s)")
        return 1
    print("header-prints: ok (no library header prints)")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        header = root / "include" / "nexigen" / "demo.hpp"
        header.parent.mkdir(parents=True)
        header.write_text("#include <cstdio>\nvoid f() { std::fprintf(stderr, \"x\"); }\n")
        if run(root) == 0:
            print("header-prints selftest: expected a violation")
            return 1
        header.write_text("// std::printf is banned\nvoid f() {}\n")
        if run(root) != 0:
            print("header-prints selftest: comment should not count")
            return 1
    print("header-prints selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        return self_test()
    return run(Path(arguments.root))


if __name__ == "__main__":
    sys.exit(main())
