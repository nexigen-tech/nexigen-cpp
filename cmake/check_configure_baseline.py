#!/usr/bin/env python3
"""Compare a configure baseline fixture with a fresh dump.

The baseline is produced by `cmake -DNEXIGEN_CONFIGURE_BASELINE=<file>` and
records every library target's sources, include directories, definitions,
options, links and PCH (see `cmake/ConfigureBaseline.cmake`). The per-module
build split must not change any of it.

Usage:
  check_configure_baseline.py BASELINE CURRENT [--label NAME]
"""

from __future__ import annotations

import argparse
import difflib
import posixpath
import re
import sys
from pathlib import Path


_PATH = re.compile(r"^(?:.*?)((?:include/nexigen|src)/.*)$")


def _canonical_value(value: str) -> str:
    """Normalise source-relative paths so a fixture is location independent.

    Before the per-module split a header was written `include/nexigen/...`;
    after it, `../../include/nexigen/...` from `src/<module>/`. Both name the
    same file, so the comparison resolves them to `${SOURCE}/<tail>`.
    """
    if not value:
        return value
    entries = []
    for entry in value.split(","):
        match = _PATH.match(entry)
        if match:
            entries.append("${SOURCE}/" + posixpath.normpath(match.group(1)))
        elif entry.startswith("${SOURCE}/"):
            entries.append("${SOURCE}/" + posixpath.normpath(
                entry[len("${SOURCE}/"):]))
        else:
            entries.append(entry)
    return ",".join(entries)


def read(path: Path) -> list[str]:
    lines = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#") or "\t" not in line:
            lines.append(line)
            continue
        target, target_type, prop, value = line.split("\t", 3)
        lines.append("\t".join((target, target_type, prop,
                                _canonical_value(value))))
    return lines


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("baseline")
    parser.add_argument("current")
    parser.add_argument("--label", default="configure")
    args = parser.parse_args()

    baseline = read(Path(args.baseline))
    current = read(Path(args.current))
    if baseline == current:
        print(f"{args.label}-baseline: ok ({len(baseline) - 1} row(s))")
        return 0

    diff = difflib.unified_diff(baseline, current, fromfile=args.baseline,
                                tofile=args.current, lineterm="")
    for line in diff:
        print(line)
    print(f"{args.label}-baseline: mismatch")
    return 1


if __name__ == "__main__":
    sys.exit(main())
