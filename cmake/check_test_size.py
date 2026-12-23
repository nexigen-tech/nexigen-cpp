#!/usr/bin/env python3
"""Enforce the shrink-only test-source size budget (spec quality/code-structure).

`cmake/test-size-budget.tsv` lists C++ test sources (`.cpp`/`.hpp` under
`tests/` and `tools/*/tests/`) that exceed the 1 500-line threshold with an
exact line ceiling, a review deadline and a reason. The registry also carries a
`# ceiling` row-count cap. Any test source above the threshold needs a row, a
listed file may not grow over its ceiling, may not shrink below it without
lowering the ceiling, and becomes stale once it reaches the threshold or below
or once its deadline passes. The check is deterministic and needs no build
tree, compiler or PyYAML.

Usage:
  check_test_size.py [--root DIR] [--budget PATH] [--report]
                     [--today YYYY-MM-DD]

Exit codes: 0 within budget, 1 violation, 2 usage/read error.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from pathlib import Path, PurePosixPath

DEFAULT_BUDGET = "cmake/test-size-budget.tsv"
THRESHOLD = 1500
BUDGET_HEADER = ["file", "budget", "deadline", "reason"]
CEILING = re.compile(r"^#\s*ceiling\s+(\d+)\s*$")
CEILING_PREFIX = re.compile(r"^#\s*ceiling\b")
ISO_DATE = re.compile(r"^\d{4}-\d{2}-\d{2}$")


def is_scope_path(relative: str) -> bool:
    path = PurePosixPath(relative)
    if (path.is_absolute() or ".." in path.parts or path.as_posix() != relative
            or path.suffix not in {".cpp", ".hpp"}):
        return False
    parts = path.parts
    if parts and parts[0] == "tests":
        return len(parts) >= 2
    return (len(parts) >= 4 and parts[0] == "tools" and parts[2] == "tests")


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
                    errors.append(f"test-size:{number}: duplicate # ceiling row")
                ceiling = int(match.group(1))
                continue
            if CEILING_PREFIX.match(raw.strip()):
                errors.append(f"test-size:{number}: malformed # ceiling row")
                continue
            cells = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")]
            if cells == BUDGET_HEADER:
                header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"test-size:{number}: expected file<TAB>budget<TAB>deadline"
                          f"<TAB>reason")
            continue
        path_text, budget_text, deadline_text, reason = (cell.strip() for cell in cells)
        if not path_text:
            errors.append(f"test-size:{number}: empty file path")
            continue
        if not is_scope_path(path_text):
            errors.append(f"test-size:{number}: file path must be a relative .cpp/.hpp path "
                          f"under tests/ or tools/*/tests/: {path_text!r}")
            continue
        try:
            budget = int(budget_text)
        except ValueError:
            errors.append(f"test-size:{number}: budget is not an integer: {budget_text!r}")
            continue
        if budget <= 0:
            errors.append(f"test-size:{number}: budget must be positive: {budget_text!r}")
            continue
        if not ISO_DATE.match(deadline_text):
            errors.append(f"test-size:{number}: deadline '{deadline_text}' is not YYYY-MM-DD")
            continue
        try:
            deadline = _dt.date.fromisoformat(deadline_text)
        except ValueError:
            errors.append(f"test-size:{number}: deadline '{deadline_text}' is not YYYY-MM-DD")
            continue
        if not reason:
            errors.append(f"test-size:{number}: missing reason for {path_text}")
            continue
        if path_text in seen:
            errors.append(f"test-size:{number}: duplicate file {path_text}")
            continue
        seen.add(path_text)
        rows.append((path_text, budget, deadline, reason))
    if not header_seen:
        errors.append("test-size: missing the file/budget/deadline/reason header")
    if ceiling is None:
        errors.append("test-size: missing the # ceiling row")
    return rows, ceiling, errors


def line_count(path: Path) -> int:
    return len(path.read_text(encoding="utf-8", errors="ignore").splitlines())


def scan_sources(root: Path) -> dict[str, int]:
    measured: dict[str, int] = {}
    bases: list[Path] = []
    tests_root = root / "tests"
    if tests_root.is_dir():
        bases.append(tests_root)
    tools_root = root / "tools"
    if tools_root.is_dir():
        for tool_dir in sorted(tools_root.iterdir()):
            tests_dir = tool_dir / "tests"
            if tool_dir.is_dir() and tests_dir.is_dir():
                bases.append(tests_dir)
    for base in bases:
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in {".cpp", ".hpp"}:
                continue
            relative = path.relative_to(root).as_posix()
            if is_scope_path(relative):
                measured[relative] = line_count(path)
    return measured


def run(root: Path, budget_path: Path, report: bool = False,
        today: _dt.date | None = None) -> int:
    today = today or _dt.date.today()
    if not budget_path.is_file():
        print(f"test-size: budget not found: {budget_path}")
        return 2
    try:
        budget_text = budget_path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"test-size: cannot read budget {budget_path}: {error}")
        return 2
    rows, ceiling, errors = parse_budget(budget_text)
    if ceiling is not None and len(rows) > ceiling:
        errors.append(f"test-size: {len(rows)} row(s) exceed the # ceiling of {ceiling}")
    measured = scan_sources(root)
    listed = {file for file, _budget, _deadline, _reason in rows}
    for file in sorted(measured):
        count = measured[file]
        if count > THRESHOLD and file not in listed:
            errors.append(f"test-size: {file}: {count} lines exceeds {THRESHOLD} with "
                          f"no budget row")
    for file, budget, deadline, _reason in rows:
        if file not in measured:
            errors.append(f"test-size: stale budget row for {file}: test source not found "
                          f"(deadline {deadline.isoformat()})")
            continue
        count = measured[file]
        if report:
            print(f"{file}\t{count}\t{budget}\t{deadline.isoformat()}")
        if count <= THRESHOLD:
            errors.append(f"test-size: stale budget row for {file}: {count} lines is at "
                          f"or below {THRESHOLD}; remove the row and lower # ceiling "
                          f"(deadline {deadline.isoformat()})")
        elif count > budget:
            errors.append(f"test-size: {file}: {count} lines exceeds budget {budget} "
                          f"(deadline {deadline.isoformat()})")
        elif count < budget:
            errors.append(f"test-size: {file}: {count} lines is below the recorded "
                          f"ceiling {budget}; lower the ceiling in the same change "
                          f"(deadline {deadline.isoformat()})")
        if deadline < today:
            errors.append(f"test-size: expired budget row for {file}: deadline "
                          f"{deadline.isoformat()} has passed")
    if errors:
        for message in errors:
            print(message)
        print(f"test-size: {len(errors)} violation(s)")
        return 1
    print(f"test-size: ok ({len(rows)} budget row(s))")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--budget", default=DEFAULT_BUDGET)
    parser.add_argument("--report", action="store_true")
    parser.add_argument("--today", default=None)
    arguments = parser.parse_args()
    root = Path(arguments.root)
    budget = Path(arguments.budget)
    if not budget.is_absolute():
        budget = root / budget
    try:
        today = _dt.date.fromisoformat(arguments.today) if arguments.today else None
    except ValueError:
        print(f"test-size: --today is not YYYY-MM-DD: {arguments.today!r}",
              file=sys.stderr)
        return 2
    return run(root, budget, arguments.report, today)


if __name__ == "__main__":
    sys.exit(main())
