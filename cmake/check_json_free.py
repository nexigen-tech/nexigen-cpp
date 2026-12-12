#!/usr/bin/env python3
"""Enforce the JSON-free header list (spec core/json-free-vocabulary).

`cmake/json-free-headers.txt` names headers, relative to `include/nexigen/`,
whose transitive project-include closure must not reach the full
`nlohmann/json.hpp` parser. A forward declaration (`nlohmann/json_fwd.hpp`) is
allowed: it is cheap and is what a vocabulary header uses to declare its JSON
pair (ADR 0030, ADR 0031). The check fails when a listed header reaches the
parser (naming the shortest include chain), and when a listed path does not
exist.

Usage:
  check_json_free.py [--root DIR] [--list PATH]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

import header_graph  # noqa: E402  (shared project-include graph)

DEFAULT_LIST = "cmake/json-free-headers.txt"


def parse_list(text: str) -> tuple[list[str], list[str]]:
    entries: list[str] = []
    errors: list[str] = []
    for number, raw in enumerate(text.splitlines(), start=1):
        line = raw.strip()
        if line == "" or line.startswith("#"):
            continue
        if line in entries:
            errors.append(f"json-free:{number}: '{line}' is listed twice")
            continue
        entries.append(line)
    return entries, errors


def run(root: Path, list_path: Path) -> int:
    if not list_path.is_file():
        print(f"json-free: list not found: {list_path}")
        return 1
    entries, errors = parse_list(list_path.read_text(encoding="utf-8"))
    base = root / "include"
    graph = header_graph.load_graph(base)
    for entry in entries:
        header = f"nexigen/{entry}"
        if not (base / header).is_file():
            errors.append(f"json-free: stale entry, header not found: {entry}")
            continue
        found = header_graph.chain_to_json(base, graph, header)
        if found is None:
            continue
        chain, include = found
        pretty = " -> ".join(chain)
        errors.append(f"{entry}: reaches nlohmann via {pretty} ({include})")
    if errors:
        for message in errors:
            print(message)
        print(f"json-free: {len(errors)} violation(s)")
        return 1
    print(f"json-free: ok ({len(entries)} header(s), none reach nlohmann)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--list", default=DEFAULT_LIST)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    list_path = Path(args.list)
    if not list_path.is_absolute():
        list_path = root / list_path
    return run(root, list_path)


if __name__ == "__main__":
    sys.exit(main())
