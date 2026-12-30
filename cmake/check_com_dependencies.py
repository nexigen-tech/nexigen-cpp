#!/usr/bin/env python3
"""Enforce the transport-free COM vocabulary boundary (spec com/compiled-units,
spec com/transport-backend).

`cmake/com-groups.tsv` lists every header under `include/nexigen/com/`. Every
row is `vocabulary`: an installed COM header must not reach `iox2/` or
`nlohmann/json.hpp`; its serialization surface is declared with
`<nlohmann/json_fwd.hpp>` and defined in `src/com/` or the private backend.
The `transport` group is retired by the com-transport-backend-seam change.

The same zero-baseline installed-header scan covers every header under
`include/nexigen/` (public and definitions-support): direct or transitive
`<iox2/...>` includes, `namespace iox2` blocks and non-comment lowercase `iox2`
tokens are rejected with file/line diagnostics.

The check fails when a COM header is unlisted or stale, when a COM header
reaches `iox2/` or `nlohmann/json.hpp`, when any installed header contains a
forbidden transport include/token, or when the baseline is stale, expired or
above its `# ceiling 0` allowance.

`cmake/com-vocabulary-baseline.tsv` keeps its documented JSON-heavy allowance
shape for historical fixtures, but the committed file has `# ceiling 0` and
zero data rows.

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
JSON_HEAVY = "nlohmann/json.hpp"
TRANSPORT_PREFIX = "iox2/"
GROUPS_HEADER = ["header", "group"]
BASELINE_HEADER = ["header", "include", "deadline", "reason"]
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
CEILING = re.compile(r"^#\s*ceiling\s+(\d+)\s*$")
NAMESPACE_IOX2 = re.compile(r"\bnamespace\s+iox2\b")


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
        if group == "transport":
            errors.append(
                f"com-groups:{number}: group 'transport' is retired; "
                f"every com header is vocabulary ({header})"
            )
            continue
        if group != "vocabulary":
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
    if ceiling is not None and ceiling != 0:
        errors.append(f"com-baseline: ceiling must be 0, got {ceiling}")
    return rows, ceiling, errors


def strip_comments(text: str) -> list[str]:
    """Return text lines with C/C++ comments replaced by spaces.

    String and character literals are preserved; line breaks and line numbers
    stay aligned with the source file.
    """
    out: list[str] = []
    state = "normal"
    escaped = False
    index = 0
    while index < len(text):
        char = text[index]
        nxt = text[index + 1] if index + 1 < len(text) else ""
        if state == "block":
            if char == "*" and nxt == "/":
                out.append("  ")
                index += 2
                state = "normal"
                continue
            out.append("\n" if char == "\n" else " ")
            index += 1
            continue
        if state == "line":
            if char == "\n":
                out.append("\n")
                state = "normal"
            else:
                out.append(" ")
            index += 1
            continue
        if state in ("string", "char"):
            out.append(char)
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif (state == "string" and char == '"') or (state == "char" and char == "'"):
                state = "normal"
            index += 1
            continue
        if char == "/" and nxt == "/":
            state = "line"
            out.append("  ")
            index += 2
            continue
        if char == "/" and nxt == "*":
            state = "block"
            out.append("  ")
            index += 2
            continue
        if char == '"':
            state = "string"
        elif char == "'":
            state = "char"
        out.append(char)
        index += 1
    return "".join(out).splitlines()


def load_graph(base: Path) -> tuple[dict[str, list[tuple[str, int]]],
                                    dict[str, set[tuple[str, int]]],
                                    dict[str, Path]]:
    """Project header graph with include lines and direct heavy includes."""
    graph: dict[str, list[tuple[str, int]]] = {}
    heavy: dict[str, set[tuple[str, int]]] = {}
    files: dict[str, Path] = {}
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        files[rel] = path
        edges: list[tuple[str, int]] = []
        direct: set[tuple[str, int]] = set()
        lines = path.read_text(encoding="utf-8", errors="ignore").splitlines()
        for number, line in enumerate(lines, start=1):
            match = INCLUDE.match(line)
            if not match:
                continue
            target = match.group(1)
            if target.startswith(TRANSPORT_PREFIX):
                direct.add((target, number))
            elif target == JSON_HEAVY:
                direct.add((target, number))
            if target.startswith("nexigen/"):
                dep = target[len("nexigen/"):]
                if (base / dep).is_file():
                    edges.append((dep, number))
            elif target.endswith(".hpp"):
                candidate = (path.parent / target).resolve()
                try:
                    dep = candidate.relative_to(base.resolve()).as_posix()
                except ValueError:
                    dep = ""
                if dep and (base / dep).is_file():
                    edges.append((dep, number))
        graph[rel] = edges
        heavy[rel] = direct
    return graph, heavy, files


def chain_to_heavy(graph: dict[str, list[tuple[str, int]]],
                   heavy: dict[str, set[tuple[str, int]]],
                   start: str, transport_only: bool) -> tuple[list[str], str, int] | None:
    """Shortest project-header chain from `start` to a forbidden include."""
    queue: deque[str] = deque([start])
    parent: dict[str, str | None] = {start: None}
    while queue:
        current = queue.popleft()
        direct = [
            (include, line) for include, line in sorted(heavy.get(current, set()))
            if (include.startswith(TRANSPORT_PREFIX) if transport_only else True)
        ]
        if direct:
            include, line = direct[0]
            chain: list[str] = []
            node: str | None = current
            while node is not None:
                chain.append(node)
                node = parent[node]
            chain.reverse()
            return chain, include, line
        for dependency, _line in graph.get(current, ()):
            if dependency not in parent:
                parent[dependency] = current
                queue.append(dependency)
    return None


def discovered(base: Path) -> set[str]:
    if not (base / COM_ROOT).is_dir():
        return set()
    return {path.relative_to(base).as_posix()
            for path in (base / COM_ROOT).rglob("*.hpp")}


def pretty_chain(chain: list[str], include: str) -> str:
    parts = [f"nexigen/{node}" for node in chain]
    parts.append(include)
    return " -> ".join(parts)


def forbidden_tokens(rel: str, path: Path) -> list[str]:
    """Report non-comment lowercase iox2 tokens/namespace blocks with lines."""
    errors: list[str] = []
    text = path.read_text(encoding="utf-8", errors="ignore")
    stripped_lines = strip_comments(text)
    source_lines = text.splitlines()
    for number, code in enumerate(stripped_lines, start=1):
        if "iox2" not in code:
            continue
        if number <= len(source_lines) and INCLUDE.match(source_lines[number - 1]):
            target = INCLUDE.match(source_lines[number - 1]).group(1)  # type: ignore[union-attr]
            if target.startswith(TRANSPORT_PREFIX):
                continue
        if NAMESPACE_IOX2.search(code):
            errors.append(f"{rel}:{number}: forbidden namespace iox2 block")
        else:
            errors.append(f"{rel}:{number}: forbidden iox2 token")
    return errors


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
    graph, heavy, installed = load_graph(base)
    com_headers = discovered(base)
    for header in sorted(com_headers):
        if header not in groups:
            errors.append(f"{header}: no group row in {groups_path.name}")
    for header, group in sorted(groups.items()):
        if header not in com_headers:
            errors.append(f"{header}: listed in {groups_path.name} but not found under "
                          f"{INCLUDE_ROOT / COM_ROOT}")
            continue
        if group != "vocabulary":
            continue
        found_transport = chain_to_heavy(graph, heavy, header, transport_only=True)
        if found_transport is not None:
            chain, include, line = found_transport
            origin = chain[-1]
            errors.append(
                f"{header}: vocabulary header reaches {include} via "
                f"{pretty_chain(chain, include)} [{origin}:{line}]"
            )
        found_json = chain_to_heavy(graph, heavy, header, transport_only=False)
        if found_json is not None:
            chain, include, line = found_json
            origin = chain[-1]
            if not include.startswith(TRANSPORT_PREFIX):
                # A COM vocabulary chain may end at another installed header;
                # JSON baseline rows remain a documented historical allowance.
                if origin not in groups or groups[origin] != "vocabulary" or \
                        (origin, include) not in baseline:
                    suffix = " (no baseline row for the direct includer)"
                    errors.append(
                        f"{header}: vocabulary header reaches {include} via "
                        f"{pretty_chain(chain, include)} [{origin}:{line}]{suffix}"
                    )

    for header in sorted(installed):
        if header not in groups:
            found = chain_to_heavy(graph, heavy, header, transport_only=True)
            if found is not None:
                chain, include, line = found
                origin = chain[-1]
                errors.append(
                    f"{origin}:{line}: installed header reaches {include} via "
                    f"{pretty_chain(chain, include)} (from {header})"
                )
        errors.extend(forbidden_tokens(header, installed[header]))

    for header, include, deadline, _reason in baseline_rows:
        if header not in com_headers:
            errors.append(f"com-baseline: stale entry, header not found: {header}")
            continue
        if groups.get(header) != "vocabulary":
            errors.append(f"com-baseline: {header} is not a vocabulary header")
            continue
        if include not in (JSON_HEAVY,):
            errors.append(f"com-baseline: {header} names an unsupported include {include}")
            continue
        if not any(inc == include for inc, _line in heavy.get(header, set())):
            errors.append(f"com-baseline: stale entry, {header} no longer includes {include}")
        if deadline < today:
            errors.append(f"com-baseline: {header} {include} expired on {deadline.isoformat()}")

    if ceiling is not None and len(baseline_rows) > ceiling:
        errors.append(
            f"com-baseline: {len(baseline_rows)} row(s) exceed the ceiling of {ceiling}")

    if errors:
        for message in errors:
            print(message)
        print(f"com-dependencies: {len(errors)} violation(s)")
        return 1
    vocabulary = sum(1 for group in groups.values() if group == "vocabulary")
    print(f"com-dependencies: ok ({len(groups)} header(s): {vocabulary} vocabulary, "
          f"{len(groups) - vocabulary} transport)")
    print(f"com-dependencies: installed headers check ok ({len(installed)} header(s))")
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
