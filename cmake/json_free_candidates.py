#!/usr/bin/env python3
"""One-off analysis for the slim-result-header change.

Two read-only queries over the project include graph under `include/`:

* ``--list``   headers whose only path to an ``nlohmann`` include is through
  the three core carriers (``result.hpp``, ``enum_traits.hpp``,
  ``serialization_mandate.hpp``) and whose own code does not use JSON, so
  rewriting the carrier include to the light header can make them JSON-free.
  These are the migration candidates.
* ``--cycles`` strongly connected components of two or more project headers.

The list is the reproducible source for the per-module split recorded in the
change's ``design.md``.

Usage:
  json_free_candidates.py [--root DIR] [--list | --cycles]
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import defaultdict
from pathlib import Path

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
JSON_INCLUDE = re.compile(r'^nlohmann/')
JSON_USE = re.compile(
    r'nlohmann|to_json|from_json|\bjson\b|read_enum|read_optional_enum|enum_to_json')
CARRIERS = frozenset({
    "nexigen/core/result.hpp",
    "nexigen/core/enum_traits.hpp",
    "nexigen/core/serialization_mandate.hpp",
})


def load_graph(root: Path) -> dict[str, set[str]]:
    """Project header -> included project headers, relative to `include/`."""
    base = root / "include"
    graph: dict[str, set[str]] = {}
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        edges: set[str] = set()
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            match = INCLUDE.match(line)
            if not match:
                continue
            target = match.group(1)
            if not target.startswith("nexigen/"):
                continue
            if (base / target).is_file():
                edges.add(target)
        graph[rel] = edges
    return graph


def direct_json(root: Path) -> set[str]:
    base = root / "include"
    found: set[str] = set()
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            match = INCLUDE.match(line)
            if match and JSON_INCLUDE.match(match.group(1)):
                found.add(rel)
                break
    return found


def closure(graph: dict[str, set[str]], start: str) -> set[str]:
    seen: set[str] = set()
    stack = [start]
    while stack:
        current = stack.pop()
        for dependency in graph.get(current, ()):
            if dependency not in seen:
                seen.add(dependency)
                stack.append(dependency)
    return seen


def uses_json(root: Path, header: str) -> bool:
    """True when the header's own code mentions JSON (comments stripped)."""
    text = (root / "include" / header).read_text(encoding="utf-8", errors="ignore")
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r"^\s*#.*$", "", text, flags=re.M)
    return bool(JSON_USE.search(text))


def candidates(root: Path) -> list[str]:
    graph = load_graph(root)
    json_headers = direct_json(root)
    result: list[str] = []
    for header in graph:
        if header in CARRIERS or header in json_headers:
            continue
        reached = closure(graph, header) & json_headers
        if reached and reached <= CARRIERS and not uses_json(root, header):
            result.append(header)
    return sorted(result)


def module_of(header: str) -> str:
    parts = header.split("/")
    return parts[1] if len(parts) > 1 else "?"


def cycles(root: Path) -> list[list[str]]:
    """Tarjan SCC over the project include graph, keeping components >= 2."""
    graph = load_graph(root)
    index: dict[str, int] = {}
    low: dict[str, int] = {}
    stack: list[str] = []
    on_stack: set[str] = set()
    components: list[list[str]] = []
    counter = 0

    def visit(node: str) -> None:
        nonlocal counter
        index[node] = counter
        low[node] = counter
        counter += 1
        stack.append(node)
        on_stack.add(node)
        for dependency in sorted(graph.get(node, ())):
            if dependency not in index:
                visit(dependency)
                low[node] = min(low[node], low[dependency])
            elif dependency in on_stack:
                low[node] = min(low[node], index[dependency])
        if low[node] == index[node]:
            component: list[str] = []
            while True:
                member = stack.pop()
                on_stack.discard(member)
                component.append(member)
                if member == node:
                    break
            if len(component) >= 2:
                components.append(sorted(component))

    for node in sorted(graph):
        if node not in index:
            visit(node)
    return sorted(components)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--list", action="store_true", dest="list_headers")
    parser.add_argument("--cycles", action="store_true")
    args = parser.parse_args()
    root = Path(args.root).resolve()

    if args.list_headers:
        found = candidates(root)
        counts: dict[str, int] = defaultdict(int)
        for header in found:
            counts[module_of(header)] += 1
            print(header)
        print(f"# {len(found)} candidate(s): "
              + ", ".join(f"{module}={counts[module]}" for module in sorted(counts)),
              file=sys.stderr)
        return 0
    if args.cycles:
        components = cycles(root)
        for component in components:
            print("cycle: " + " -> ".join(component))
        if components:
            print(f"cycles: {len(components)} file-level cycle(s)")
            return 1
        print("cycles: none")
        return 0
    parser.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
