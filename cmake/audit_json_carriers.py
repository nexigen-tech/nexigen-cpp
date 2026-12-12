#!/usr/bin/env python3
"""Audit the out-of-line JSON program (spec quality/json-out-of-line).

Read-only analysis over the project include graph under `include/`:

* ``--table``  per module: public headers, direct JSON carriers, and of those
  the non-template *pair* headers that can declare with ``json_fwd`` and
  compile their definition in the module (the convertible set), plus the
  headers that must keep the parser.
* ``--keep``   the direct carriers that are not convertible, with the reason.
* ``--ladder`` simulate waves by module over the include graph: a converted
  header drops its ``nlohmann/json.hpp`` include and replaces
  ``core/enum_traits.hpp`` with the JSON-free ``core/enum_engine.hpp`` (the
  design recipe); the share is then recomputed exactly as
  ``check_build_budget.py`` measures it.

A header is convertible when every ``nlohmann::json`` mention is inside its own
``to_json``/``from_json`` declaration or definition, and no pair is a template
(templates cannot be compiled). Anything else — a parser helper, a settings
loader, ``Result<json>``, an inline function that iterates a document — keeps
the parser and stays a direct carrier. A precompiled-header umbrella
(``*/pch.hpp``) is not a pair header and keeps its parser include.

Usage:
  audit_json_carriers.py [--root DIR] [--table | --keep | --ladder]
"""

from __future__ import annotations

import argparse
import re
import sys
from collections import Counter
from pathlib import Path

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

import header_graph  # noqa: E402  (shared project-include graph)

PAIR = re.compile(r'\b(?:void|auto)\s+(to_json|from_json)\s*\(')
JSON = re.compile(r'nlohmann::json(?![_\w])')
ENUM_TRAITS = "nexigen/core/enum_traits.hpp"
ENUM_ENGINE = "nexigen/core/enum_engine.hpp"

# The wave ladder is ordered by convertible count and measured carrier delta
# (ADR 0032).
WAVES = (
    ("1", ("exec", "chrono", "canopen")),
    ("2", ("tracing", "metrics", "synchro", "app")),
    ("3", ("hw", "recorder", "logging", "hub", "phm", "contracts")),
    ("4", ("core", "sm", "runtime", "diagnostics")),
)


def module_of(header: str) -> str:
    parts = header.split("/")
    return parts[1] if len(parts) > 2 else "(root)"


def is_shim(path: Path) -> bool:
    with path.open(encoding="utf-8", errors="ignore") as stream:
        return stream.readline().startswith("// nexigen-shim:")


def public_headers(base: Path) -> list[str]:
    """Installed public headers: under `nexigen/`, excluding `detail/` and shims."""
    found: list[str] = []
    for path in sorted((base / "nexigen").rglob("*.hpp")):
        rel = path.relative_to(base).as_posix()
        if "/detail/" in f"/{rel}" or is_shim(path):
            continue
        found.append(rel)
    return found


def mask_comments(text: str) -> str:
    """Blank comment bytes but keep every offset and newline in place."""
    out = list(text)
    index = 0
    while index < len(text):
        if text.startswith("//", index):
            while index < len(text) and text[index] != "\n":
                out[index] = " "
                index += 1
        elif text.startswith("/*", index):
            while index < len(text) and not text.startswith("*/", index):
                if text[index] != "\n":
                    out[index] = " "
                index += 1
            for _step in range(2):
                if index < len(text):
                    out[index] = " "
                    index += 1
        else:
            index += 1
    return "".join(out)


def match_paren(text: str, start: int) -> int:
    depth = 0
    index = start
    while index < len(text):
        if text[index] == "(":
            depth += 1
        elif text[index] == ")":
            depth -= 1
            if depth == 0:
                return index
        index += 1
    return -1


def pair_spans(text: str) -> list[tuple[int, int, bool]]:
    """(start, end, is_template) of each pair signature, body included."""
    spans: list[tuple[int, int, bool]] = []
    pos = 0
    while (match := PAIR.search(text, pos)) is not None:
        start = match.start()
        close = match_paren(text, match.end() - 1)
        if close < 0:
            pos = match.end()
            continue
        line_start = text.rfind("\n", 0, start) + 1
        same_line = text[line_start:start].strip()
        previous = text[max(0, line_start - 120):line_start]
        is_template = same_line.startswith("template") or "template" in previous
        index = close + 1
        while index < len(text) and text[index] in " \t\r\n":
            index += 1
        end = close + 1
        brace = index
        while brace < len(text) and text[brace] not in "{;":
            brace += 1
        if brace < len(text) and text[brace] == "{":
            depth = 0
            cursor = brace
            while cursor < len(text):
                if text[cursor] == "{":
                    depth += 1
                elif text[cursor] == "}":
                    depth -= 1
                    if depth == 0:
                        end = cursor + 1
                        break
                cursor += 1
        else:
            semicolon = text.find(";", close)
            end = semicolon + 1 if semicolon >= 0 else close + 1
        spans.append((start, end, is_template))
        pos = end
    return spans


def classify(text: str) -> tuple[bool, list[str]]:
    """(convertible, reasons it must keep the parser)."""
    body = mask_comments(text)
    spans = pair_spans(body)
    reasons = [f"{sum(1 for span in spans if span[2])} template pair(s)"] if any(
        span[2] for span in spans) else []
    for match in JSON.finditer(body):
        if any(start <= match.start() < end for start, end, _template in spans):
            continue
        line = body.count("\n", 0, match.start()) + 1
        reasons.append(f"L{line}: {text.splitlines()[line - 1].strip()[:100]}")
    return not reasons, reasons


def analyse(root: Path) -> tuple[
        list[str], dict[str, bool], dict[str, list[str]], dict[str, Counter]]:
    base = root / "include"
    headers = public_headers(base)
    verdict: dict[str, bool] = {}
    reasons: dict[str, list[str]] = {}
    for header in headers:
        if not header_graph.json_parser_includes(base, header):
            continue
        if header.endswith("/pch.hpp"):
            # A precompiled-header umbrella exists to seed the parser for every
            # translation unit; it is not a pair header and keeps the include.
            verdict[header] = False
            reasons[header] = ["precompiled-header umbrella"]
            continue
        text = (base / header).read_text(encoding="utf-8", errors="ignore")
        convertible, why = classify(text)
        verdict[header] = convertible
        reasons[header] = why
    table: dict[str, Counter] = {}
    for header in headers:
        counts = table.setdefault(module_of(header), Counter())
        counts["public"] += 1
        if header in verdict:
            counts["direct"] += 1
            counts["convertible" if verdict[header] else "keep"] += 1
    return headers, verdict, reasons, table


def print_table(headers: list[str], verdict: dict[str, bool], table: dict[str, Counter]) -> None:
    print(f"{'module':14} {'public':>7} {'direct':>7} {'conv':>6} {'keep':>6}")
    for module in sorted(table, key=lambda name: (-table[name]["direct"], name)):
        counts = table[module]
        print(f"{module:14} {counts['public']:7d} {counts['direct']:7d} "
              f"{counts['convertible']:6d} {counts['keep']:6d}")
    total = Counter()
    for counts in table.values():
        total.update(counts)
    print(f"{'total':14} {total['public']:7d} {total['direct']:7d} "
          f"{total['convertible']:6d} {total['keep']:6d}")
    print(f"convertible: {sum(1 for value in verdict.values() if value)}, "
          f"keep: {sum(1 for value in verdict.values() if not value)}")


def print_keep(verdict: dict[str, bool], reasons: dict[str, list[str]]) -> None:
    for header in sorted(verdict):
        if verdict[header]:
            continue
        print(header)
        for reason in reasons[header][:4]:
            print(f"    {reason}")


def share(root: Path, converted: set[str]) -> tuple[float, int, int, int]:
    """Recompute `json_reach_share` with `converted` headers out of the carrier set."""
    base = root / "include"
    graph = header_graph.load_graph(base)
    headers = public_headers(base)
    carriers = {header for header in headers
                if header_graph.json_parser_includes(base, header)} - converted

    def edges(header: str) -> list[str]:
        out = []
        for dependency, _raw in graph.get(header, ()):
            if header in converted and dependency == ENUM_TRAITS:
                out.append(ENUM_ENGINE)
                continue
            out.append(dependency)
        return out

    reaching = 0
    for header in headers:
        if header in carriers:
            reaching += 1
            continue
        seen: set[str] = set()
        stack = edges(header)
        hit = False
        while stack:
            current = stack.pop()
            if current in seen:
                continue
            seen.add(current)
            if current in carriers:
                hit = True
                break
            stack.extend(edges(current))
        reaching += hit
    value = round(100.0 * reaching / len(headers), 1) if headers else 0.0
    return value, reaching, len(headers), len(carriers)


def print_ladder(root: Path, verdict: dict[str, bool]) -> None:
    base = root / "include"
    graph = header_graph.load_graph(base)
    headers = public_headers(base)
    initial = sum(1 for header in headers if header_graph.json_parser_includes(base, header))
    value, reaching, surface, _direct = share(root, set())
    print(f"baseline: direct={initial} share={value}% ({reaching}/{surface})")
    converted: set[str] = set()
    for name, modules in WAVES:
        converted |= {header for header, ok in verdict.items()
                      if ok and module_of(header) in modules}
        value, reaching, surface, direct = share(root, converted)
        print(f"wave {name} ({','.join(modules)}): converted={len(converted)} "
              f"direct={direct} share={value}% ({reaching}/{surface})")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--table", action="store_true")
    parser.add_argument("--keep", action="store_true")
    parser.add_argument("--ladder", action="store_true")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    headers, verdict, reasons, table = analyse(root)
    if not (args.table or args.keep or args.ladder):
        args.table = args.keep = args.ladder = True
    if args.table:
        print_table(headers, verdict, table)
        if args.keep or args.ladder:
            print()
    if args.keep:
        print_keep(verdict, reasons)
        if args.ladder:
            print()
    if args.ladder:
        print_ladder(root, verdict)
    return 0


if __name__ == "__main__":
    sys.exit(main())
