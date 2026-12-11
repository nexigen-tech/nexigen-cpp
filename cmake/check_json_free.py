#!/usr/bin/env python3
"""Enforce the JSON-free header list (spec core/json-free-vocabulary).

`cmake/json-free-headers.txt` names headers, relative to `include/nexigen/`,
whose transitive project-include closure must not reach any `nlohmann` include.
The check fails when a listed header reaches one (naming the shortest include
chain), and when a listed path does not exist.

Usage:
  check_json_free.py [--root DIR] [--list PATH]
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import deque
from pathlib import Path

DEFAULT_LIST = "cmake/json-free-headers.txt"
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
JSON_PREFIX = "nlohmann/"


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


def load_graph(base: Path) -> dict[str, list[tuple[str, str]]]:
    """Project header (relative to include/) -> (included project, raw include)."""
    graph: dict[str, list[tuple[str, str]]] = {}
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        edges: list[tuple[str, str]] = []
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            match = INCLUDE.match(line)
            if not match:
                continue
            target = match.group(1)
            if target.startswith("nexigen/") and (base / target).is_file():
                edges.append((target, target))
        graph[rel] = edges
    return graph


def json_includes(base: Path, header: str) -> list[str]:
    """nlohmann includes named directly by `header`."""
    path = base / header
    found: list[str] = []
    for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        match = INCLUDE.match(line)
        if match and match.group(1).startswith(JSON_PREFIX):
            found.append(match.group(1))
    return found


def chain_to_json(base: Path, graph: dict[str, list[tuple[str, str]]],
                  start: str) -> tuple[list[str], str] | None:
    """Shortest project-header chain from `start` to a header that includes JSON."""
    queue: deque[str] = deque([start])
    parent: dict[str, str | None] = {start: None}
    while queue:
        current = queue.popleft()
        direct = json_includes(base, current)
        if direct:
            chain: list[str] = []
            node: str | None = current
            while node is not None:
                chain.append(node)
                node = parent[node]
            chain.reverse()
            return chain, direct[0]
        for dependency, _raw in graph.get(current, ()):
            if dependency not in parent:
                parent[dependency] = current
                queue.append(dependency)
    return None


def run(root: Path, list_path: Path) -> int:
    if not list_path.is_file():
        print(f"json-free: list not found: {list_path}")
        return 1
    entries, errors = parse_list(list_path.read_text(encoding="utf-8"))
    base = root / "include"
    graph = load_graph(base)
    for entry in entries:
        header = f"nexigen/{entry}"
        if not (base / header).is_file():
            errors.append(f"json-free: stale entry, header not found: {entry}")
            continue
        found = chain_to_json(base, graph, header)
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
