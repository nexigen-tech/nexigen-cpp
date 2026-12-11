#!/usr/bin/env python3
"""Enforce the transitive project-include budget for public facades.

`cmake/header-closure-budget.tsv` lists headers, relative to
`include/nexigen/`, and the maximum number of other project headers their
transitive `#include` closure may reach (the header itself is not counted).
The gate is deterministic and needs no build tree: the closure count is the
cause, compile time is the symptom.

Usage:
  check_header_closure.py [--root DIR] [--budget PATH] [--report]

Exit codes: 0 within budget, 1 violation, 2 usage/read error.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

DEFAULT_BUDGET = "cmake/header-closure-budget.tsv"
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
HEADER = ["header", "budget", "note"]


def load_graph(base: Path) -> dict[str, list[str]]:
    """Project header (relative to include/nexigen) -> included project headers."""
    graph: dict[str, list[str]] = {}
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        edges: list[str] = []
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            match = INCLUDE.match(line)
            if not match:
                continue
            target = match.group(1)
            if not target.startswith("nexigen/"):
                continue
            dependency = target[len("nexigen/") :]
            if (base / dependency).is_file():
                edges.append(dependency)
        graph[rel] = edges
    return graph


def closure(graph: dict[str, list[str]], start: str) -> set[str]:
    """Transitive project headers reached from `start`, excluding `start`."""
    seen: set[str] = set()
    stack = list(graph.get(start, ()))
    while stack:
        current = stack.pop()
        if current == start or current in seen:
            continue
        seen.add(current)
        stack.extend(graph.get(current, ()))
    return seen


def parse_budget(text: str) -> tuple[list[tuple[str, int, str]], list[str]]:
    rows: list[tuple[str, int, str]] = []
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) < 2:
            errors.append(f"header-closure:{number}: expected header<TAB>budget[<TAB>note]")
            continue
        header = cells[0].strip()
        try:
            budget = int(cells[1].strip())
        except ValueError:
            errors.append(f"header-closure:{number}: budget is not an integer: {cells[1]!r}")
            continue
        note = cells[2].strip() if len(cells) > 2 else ""
        rows.append((header, budget, note))
    if not header_seen:
        errors.append("header-closure: missing the header/budget/note header")
    return rows, errors


def run(root: Path, budget_path: Path, report: bool) -> int:
    if not budget_path.is_file():
        print(f"header-closure: budget not found: {budget_path}", file=sys.stderr)
        return 2
    rows, errors = parse_budget(budget_path.read_text(encoding="utf-8"))
    base = root / "include" / "nexigen"
    graph = load_graph(base)
    for header, budget, _note in rows:
        if not (base / header).is_file():
            errors.append(f"header-closure: stale entry, header not found: {header}")
            continue
        count = len(closure(graph, header))
        if report:
            print(f"{header}\t{count}\t{budget}")
        if count > budget:
            errors.append(f"{header}: closure {count} exceeds budget {budget}")
    if errors:
        for message in errors:
            print(message)
        print(f"header-closure: {len(errors)} violation(s)")
        return 1
    if report:
        print(f"header-closure: ok ({len(rows)} header(s))")
        return 0
    print(f"header-closure: ok ({len(rows)} header(s) within budget)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--budget", default=DEFAULT_BUDGET)
    parser.add_argument("--report", action="store_true")
    arguments = parser.parse_args()
    root = Path(arguments.root)
    budget = Path(arguments.budget)
    if not budget.is_absolute():
        budget = root / budget
    return run(root, budget, arguments.report)


if __name__ == "__main__":
    sys.exit(main())
