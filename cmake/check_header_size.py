#!/usr/bin/env python3
"""Enforce the shrink-only per-header source-size budget (spec quality/header-cost).

`cmake/header-size-budget.tsv` lists headers, relative to `include/nexigen/`,
that exceed the 1 000-line threshold with an exact line ceiling, a review
deadline and a reason. The registry also carries a `# ceiling` row-count cap.
Any header under `include/nexigen/` above the threshold needs a row, a listed
header may not grow over its ceiling, may not shrink below it without lowering
the ceiling, and becomes stale once it reaches the threshold or below or once
its deadline passes. Every listed header must also have a row in
`cmake/header-closure-budget.tsv`. The check is deterministic and needs no
build tree, compiler or PyYAML.

Usage:
  check_header_size.py [--root DIR] [--budget PATH] [--closure-budget PATH]
                       [--report] [--today YYYY-MM-DD]

Exit codes: 0 within budget, 1 violation, 2 usage/read error.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from pathlib import Path, PurePosixPath

DEFAULT_BUDGET = "cmake/header-size-budget.tsv"
DEFAULT_CLOSURE_BUDGET = "cmake/header-closure-budget.tsv"
THRESHOLD = 1000
BUDGET_HEADER = ["header", "budget", "deadline", "reason"]
CEILING = re.compile(r"^#\s*ceiling\s+(\d+)\s*$")


def parse_budget(text: str) -> tuple[list[tuple[str, int, _dt.date, str]], int | None,
                                      list[str]]:
    rows: list[tuple[str, int, _dt.date, str]] = []
    errors: list[str] = []
    ceiling: int | None = None
    header_seen = False
    seen: set[str] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if raw.startswith("#"):
            match = CEILING.match(raw.strip())
            if match is not None:
                if ceiling is not None:
                    errors.append(f"header-size:{number}: duplicate # ceiling row")
                ceiling = int(match.group(1))
                continue
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == BUDGET_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"header-size:{number}: expected header<TAB>budget<TAB>deadline"
                          f"<TAB>reason")
            continue
        header, budget_text, deadline_text, reason = (cell.strip() for cell in cells)
        if not header:
            errors.append(f"header-size:{number}: empty header path")
            continue
        path = PurePosixPath(header)
        if (path.is_absolute() or ".." in path.parts or path.as_posix() != header
                or not header.endswith(".hpp")):
            errors.append(f"header-size:{number}: header path must be a relative .hpp path "
                          f"under include/nexigen/: {header!r}")
            continue
        try:
            budget = int(budget_text)
        except ValueError:
            errors.append(f"header-size:{number}: budget is not an integer: {budget_text!r}")
            continue
        if budget <= 0:
            errors.append(f"header-size:{number}: budget must be positive: {budget_text!r}")
            continue
        try:
            deadline = _dt.date.fromisoformat(deadline_text)
        except ValueError:
            errors.append(f"header-size:{number}: deadline '{deadline_text}' is not YYYY-MM-DD")
            continue
        if not reason:
            errors.append(f"header-size:{number}: missing reason for {header}")
            continue
        if header in seen:
            errors.append(f"header-size:{number}: duplicate header {header}")
            continue
        seen.add(header)
        rows.append((header, budget, deadline, reason))
    if not header_seen:
        errors.append("header-size: missing the header/budget/deadline/reason header")
    if ceiling is None:
        errors.append("header-size: missing the # ceiling row")
    return rows, ceiling, errors


def parse_closure_headers(text: str) -> set[str]:
    headers: set[str] = set()
    for raw in text.splitlines():
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if cells and cells[0].strip():
            headers.add(cells[0].strip())
    return headers


def line_count(path: Path) -> int:
    return len(path.read_text(encoding="utf-8", errors="ignore").splitlines())


def run(root: Path, budget_path: Path, closure_budget_path: Path, report: bool = False,
        today: _dt.date | None = None) -> int:
    today = today or _dt.date.today()
    if not budget_path.is_file():
        print(f"header-size: budget not found: {budget_path}")
        return 2
    if not closure_budget_path.is_file():
        print(f"header-size: closure budget not found: {closure_budget_path}")
        return 2
    rows, ceiling, errors = parse_budget(budget_path.read_text(encoding="utf-8"))
    closure_headers = parse_closure_headers(
        closure_budget_path.read_text(encoding="utf-8"))
    if ceiling is not None and len(rows) != ceiling:
        errors.append(f"header-size: {len(rows)} row(s) do not match the # ceiling of "
                      f"{ceiling}")
    base = root / "include" / "nexigen"
    measured: dict[str, int] = {}
    if base.is_dir():
        for path in sorted(base.rglob("*.hpp")):
            measured[path.relative_to(base).as_posix()] = line_count(path)
    listed = {header for header, _budget, _deadline, _reason in rows}
    for header in sorted(measured):
        count = measured[header]
        if count > THRESHOLD and header not in listed:
            errors.append(f"header-size: {header}: {count} lines exceeds {THRESHOLD} with "
                          f"no budget row")
    for header, budget, deadline, _reason in rows:
        if header not in measured:
            errors.append(f"header-size: stale budget row for {header}: header not found "
                          f"(deadline {deadline.isoformat()})")
            continue
        count = measured[header]
        if report:
            print(f"{header}\t{count}\t{budget}\t{deadline.isoformat()}")
        if count <= THRESHOLD:
            errors.append(f"header-size: stale budget row for {header}: {count} lines is at "
                          f"or below {THRESHOLD}; remove the row and lower # ceiling "
                          f"(deadline {deadline.isoformat()})")
        elif count > budget:
            errors.append(f"header-size: {header}: {count} lines exceeds budget {budget} "
                          f"(deadline {deadline.isoformat()})")
        elif count < budget:
            errors.append(f"header-size: {header}: {count} lines is below the recorded "
                          f"ceiling {budget}; lower the ceiling in the same change "
                          f"(deadline {deadline.isoformat()})")
        if deadline < today:
            errors.append(f"header-size: expired budget row for {header}: deadline "
                          f"{deadline.isoformat()} has passed")
        if header not in closure_headers:
            errors.append(f"header-size: {header}: no row in header-closure-budget.tsv")
    if errors:
        for message in errors:
            print(message)
        print(f"header-size: {len(errors)} violation(s)")
        return 1
    print(f"header-size: ok ({len(rows)} budget row(s))")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--budget", default=DEFAULT_BUDGET)
    parser.add_argument("--closure-budget", default=DEFAULT_CLOSURE_BUDGET)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--today", default=None)
    arguments = parser.parse_args()
    root = Path(arguments.root)
    budget = Path(arguments.budget)
    if not budget.is_absolute():
        budget = root / budget
    closure_budget = Path(arguments.closure_budget)
    if not closure_budget.is_absolute():
        closure_budget = root / closure_budget
    try:
        today = _dt.date.fromisoformat(arguments.today) if arguments.today else None
    except ValueError:
        print(f"header-size: --today is not YYYY-MM-DD: {arguments.today!r}",
              file=sys.stderr)
        return 2
    return run(root, budget, closure_budget, arguments.report, today)


if __name__ == "__main__":
    sys.exit(main())
