#!/usr/bin/env python3
"""Enforce the `com` vocabulary/transport split (spec com/compiled-units).

`cmake/com-groups.tsv` lists every header under `include/nexigen/com/` with its
group:

* `vocabulary` -- a header that must not reach `iox2/iceoryx2.hpp` or
  `nlohmann/json.hpp`. Its serialization surface is declared with
  `<nlohmann/json_fwd.hpp>` and defined in `src/com/`.
* `transport` -- a header that names the transport and may include it; its
  closure is budgeted by `cmake/header-closure-budget.tsv`.

The check fails when a header is unlisted, when a listed header is missing, when
a vocabulary header reaches a heavy include (printing the shortest chain) and
when the baseline is stale, expired or above its ceiling.

`cmake/com-vocabulary-baseline.tsv` is the dated, shrink-only allowance for the
headers that still carry a heavy include:

```
# header	include	deadline	reason
com/pubsub/error.hpp	nlohmann/json.hpp	2027-03-31	JSON writer/reader migration
```

A row is keyed by the header that includes the heavy header directly. A
vocabulary header that reaches the heavy include through a baselined vocabulary
header is allowed; the row disappears when that header is migrated. A chain
that ends at a transport or non-`com` header is never allowed, baseline or not.

Usage:
  check_com_dependencies.py [--root DIR] [--groups PATH] [--baseline PATH]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from collections import deque
from pathlib import Path

DEFAULT_GROUPS = "cmake/com-groups.tsv"
DEFAULT_BASELINE = "cmake/com-vocabulary-baseline.tsv"
INCLUDE_ROOT = Path("include") / "nexigen"
COM_ROOT = Path("com")
HEAVY = ("iox2/iceoryx2.hpp", "nlohmann/json.hpp")
GROUPS_HEADER = ["header", "group"]
BASELINE_HEADER = ["header", "include", "deadline", "reason"]
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
CEILING = re.compile(r"^#\s*ceiling\s+(\d+)\s*$")


def parse_groups(text: str) -> tuple[dict[str, str], list[str]]:
    rows: dict[str, str] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == GROUPS_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) < 2:
            errors.append(f"com-groups:{number}: expected header<TAB>group")
            continue
        header = cells[0].strip()
        group = cells[1].strip()
        if group not in ("vocabulary", "transport"):
            errors.append(f"com-groups:{number}: unknown group '{group}' for {header}")
            continue
        if header in rows:
            errors.append(f"com-groups:{number}: duplicate header {header}")
            continue
        rows[header] = group
    if not header_seen:
        errors.append("com-groups: missing the header/group header")
    return rows, errors


def parse_baseline(text: str) -> tuple[list[tuple[str, str, _dt.date, str]], int | None,
                                       list[str]]:
    rows: list[tuple[str, str, _dt.date, str]] = []
    errors: list[str] = []
    ceiling: int | None = None
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            match = CEILING.match(raw.strip())
            if match is not None:
                ceiling = int(match.group(1))
                continue
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == BASELINE_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) < 4:
            errors.append(f"com-baseline:{number}: expected header<TAB>include<TAB>deadline"
                          f"<TAB>reason")
            continue
        header, include, deadline, reason = (cell.strip() for cell in cells[:4])
        try:
            expiry = _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"com-baseline:{number}: deadline '{deadline}' is not YYYY-MM-DD")
            continue
        rows.append((header, include, expiry, reason))
    if not header_seen and rows:
        errors.append("com-baseline: missing the header/include/deadline/reason header")
    return rows, ceiling, errors


def load_graph(base: Path) -> tuple[dict[str, list[str]], dict[str, set[str]]]:
    """Project header -> included project headers, and its direct heavy includes."""
    graph: dict[str, list[str]] = {}
    heavy: dict[str, set[str]] = {}
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        edges: list[str] = []
        direct: set[str] = set()
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            match = INCLUDE.match(line)
            if not match:
                continue
            target = match.group(1)
            if target in HEAVY:
                direct.add(target)
            if target.startswith("nexigen/") and (base / target[len("nexigen/"):]).is_file():
                edges.append(target[len("nexigen/"):])
        graph[rel] = edges
        heavy[rel] = direct
    return graph, heavy


def chain_to_heavy(graph: dict[str, list[str]], heavy: dict[str, set[str]],
                   start: str) -> tuple[list[str], str] | None:
    """Shortest project-header chain from `start` to a header that includes HEAVY."""
    queue: deque[str] = deque([start])
    parent: dict[str, str | None] = {start: None}
    while queue:
        current = queue.popleft()
        direct = heavy.get(current, set())
        if direct:
            include = sorted(direct)[0]
            chain: list[str] = []
            node: str | None = current
            while node is not None:
                chain.append(node)
                node = parent[node]
            chain.reverse()
            return chain, include
        for dependency in graph.get(current, ()):
            if dependency not in parent:
                parent[dependency] = current
                queue.append(dependency)
    return None


def discovered(base: Path) -> set[str]:
    return {path.relative_to(base).as_posix()
            for path in (base / COM_ROOT).rglob("*.hpp")}


def pretty_chain(chain: list[str], include: str) -> str:
    parts = [f"nexigen/{node}" for node in chain]
    parts.append(include)
    return " -> ".join(parts)


def run(root: Path, groups_path: Path, baseline_path: Path,
        today: _dt.date | None = None) -> int:
    today = today or _dt.date.today()
    if not groups_path.is_file():
        print(f"com-dependencies: group file not found: {groups_path}")
        return 2
    groups, errors = parse_groups(groups_path.read_text(encoding="utf-8"))
    if baseline_path.is_file():
        baseline_rows, ceiling, baseline_errors = parse_baseline(
            baseline_path.read_text(encoding="utf-8"))
        errors.extend(baseline_errors)
    else:
        baseline_rows, ceiling = [], None
    baseline = {(header, include) for header, include, _deadline, _reason in baseline_rows}

    base = root / INCLUDE_ROOT
    graph, heavy = load_graph(base)
    headers = discovered(base)
    for header in sorted(headers):
        if header not in groups:
            errors.append(f"{header}: no group row in {groups_path.name}")
    for header, group in sorted(groups.items()):
        if header not in headers:
            errors.append(f"{header}: listed in {groups_path.name} but not found under "
                          f"{INCLUDE_ROOT / COM_ROOT}")
            continue
        if group != "vocabulary":
            continue
        found = chain_to_heavy(graph, heavy, header)
        if found is None:
            continue
        chain, include = found
        origin = chain[-1]
        suffix = ""
        if origin not in groups or groups[origin] != "vocabulary":
            suffix = " (the chain ends at a transport or non-com header)"
        elif (origin, include) not in baseline:
            suffix = " (no baseline row for the direct includer)"
        if suffix == "":
            continue
        errors.append(f"{header}: vocabulary header reaches {include} via "
                      f"{pretty_chain(chain, include)}{suffix}")

    for header, include, deadline, _reason in baseline_rows:
        if header not in headers:
            errors.append(f"com-baseline: stale entry, header not found: {header}")
            continue
        if groups.get(header) != "vocabulary":
            errors.append(f"com-baseline: {header} is not a vocabulary header")
            continue
        if include not in HEAVY:
            errors.append(f"com-baseline: {header} names an unknown include {include}")
            continue
        if include not in heavy.get(header, set()):
            errors.append(f"com-baseline: stale entry, {header} no longer includes {include}")
        if deadline < today:
            errors.append(f"com-baseline: {header} {include} expired on {deadline.isoformat()}")

    if ceiling is not None and len(baseline_rows) > ceiling:
        errors.append(f"com-baseline: {len(baseline_rows)} row(s) exceed the ceiling of {ceiling}")

    if errors:
        for message in errors:
            print(message)
        print(f"com-dependencies: {len(errors)} violation(s)")
        return 1
    vocabulary = sum(1 for group in groups.values() if group == "vocabulary")
    print(f"com-dependencies: ok ({len(groups)} header(s): {vocabulary} vocabulary, "
          f"{len(groups) - vocabulary} transport)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--groups", default=DEFAULT_GROUPS)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--today", default=None, help="override today's date (YYYY-MM-DD)")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    groups = Path(args.groups)
    if not groups.is_absolute():
        groups = root / groups
    baseline = Path(args.baseline)
    if not baseline.is_absolute():
        baseline = root / baseline
    today = _dt.date.fromisoformat(args.today) if args.today else None
    return run(root, groups, baseline, today)


if __name__ == "__main__":
    sys.exit(main())
