#!/usr/bin/env python3
"""Fail when a library header writes to stdout/stderr or includes a source file.

Spec `app/compile-surface`: headers under `include/nexigen/` must not call
`fprintf`, `printf`, `puts` or `std::cerr` (cold-path failures return
diagnostics; the CLI prints them), and no header may textually include a `.cpp`,
`.cc` or `.c` file. Template definitions that a consumer needs are delivered as
a definitions-support header, never as a source file inside a header.

Usage: check_header_prints.py [--root DIR] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

PRINT = re.compile(r"\b(?:fprintf|printf|puts)\s*\(|std::cerr\b")
SOURCE_INCLUDE = re.compile(
    r'^\s*#\s*include\s*[<"][^>"]+\.(?:cpp|cc|c)[>"]', re.IGNORECASE)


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
            if SOURCE_INCLUDE.match(line):
                errors.append(f"header-includes-source: "
                              f"{path.relative_to(root).as_posix()}:{number}: {stripped}")
    return errors


def run(root: Path) -> int:
    errors = scan(root)
    if errors:
        for message in errors:
            print(f"header-prints: {message}")
        print(f"header-prints: {len(errors)} violation(s)")
        return 1
    print("header-prints: ok (no library header prints or includes a source)")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        header = root / "include" / "nexigen" / "demo.hpp"
        header.parent.mkdir(parents=True)
        header.write_text("#include <cstdio>\nvoid f() { std::fprintf(stderr, \"x\"); }\n")
        if run(root) == 0:
            print("header-prints selftest: expected a print violation")
            return 1
        header.write_text("#include \"demo.cpp\"\n")
        if run(root) == 0:
            print("header-prints selftest: expected a source-include violation")
            return 1
        header.write_text("// std::printf is banned\n// #include \"demo.cpp\"\nvoid f() {}\n")
        if run(root) != 0:
            print("header-prints selftest: a comment should not count")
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
