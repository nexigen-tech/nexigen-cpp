#!/usr/bin/env python3
"""Shared project-include graph for the static header gates.

`load_graph` reads every `.hpp` under `include/` and records, per header, the
project headers it includes. `closure` walks that graph transitively, and
`chain_to_json` finds the shortest path to a JSON carrier.

Header keys are paths relative to `include/` (for example
`nexigen/core/result.hpp`), so the modules that scan the tree (`json-free`,
build budget, header closure) all agree about what a project include is.

Usage:
  imported by the gates; not a standalone command.
"""

from __future__ import annotations

import re
from collections import deque
from pathlib import Path

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
JSON_PREFIX = "nlohmann/"
JSON_PARSER = "nlohmann/json.hpp"


def load_graph(base: Path) -> dict[str, list[tuple[str, str]]]:
    """Project header (relative to `base`) -> (included project, raw include)."""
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


def included(base: Path, header: str) -> list[str]:
    """Raw include targets named by `header`, in file order."""
    found: list[str] = []
    path = base / header
    for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        match = INCLUDE.match(line)
        if match:
            found.append(match.group(1))
    return found


def json_includes(base: Path, header: str) -> list[str]:
    """nlohmann includes named directly by `header` (parser or forward declaration)."""
    return [target for target in included(base, header) if target.startswith(JSON_PREFIX)]


def json_parser_includes(base: Path, header: str) -> list[str]:
    """Includes of the full `nlohmann/json.hpp` parser named directly by `header`."""
    return [target for target in included(base, header) if target == JSON_PARSER]


def closure(graph: dict[str, list[tuple[str, str]]], start: str) -> set[str]:
    """Transitive project headers reached from `start`, excluding `start`."""
    seen: set[str] = set()
    stack = [dependency for dependency, _raw in graph.get(start, ())]
    while stack:
        current = stack.pop()
        if current == start or current in seen:
            continue
        seen.add(current)
        stack.extend(dependency for dependency, _raw in graph.get(current, ()))
    return seen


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
