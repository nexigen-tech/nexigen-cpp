#!/usr/bin/env python3
"""Enforce that a public header does not include its module's detail headers.

A public header under `include/nexigen/<module>/` that is not itself under a
`detail/` directory is installed, and a consumer may include it. Such a header
may not include a header under a `detail/` directory of the same module,
because `detail/` is private to the module and is not installed — the
installed definitions-support headers listed in `cmake/definitions-support.tsv`
(currently twelve rows: three `both`, nine `com_only`) are the only exception
(ADR 0022, ADR 0051, ADR 0053). This gate itself does not load the registry; it
enforces ownership and same-module privacy.

"Public header" is the public `FILE_SET HEADERS` map produced by
`cmake/check_link_graph.py` when the ownership table is readable; otherwise it
falls back to the path rule (anything under `include/nexigen/` that is not under
`detail/`), so the gate works on a tree that predates ownership.

Existing leaks are recorded in `cmake/detail-api-baseline.tsv` with a deadline
and a reason. A new pair fails immediately; a row whose include is gone, a row
past its deadline, and a row beyond the committed `# ceiling` also fail, so the
list only shrinks and a violation cannot be added back.

The include scanner and the ISO-date rules are shared with
`cmake/check_layering.py`, which owns the sibling rule for another module's
`detail/`.

Usage:
  check_detail_privacy.py [--root DIR] [--baseline PATH] [--today YYYY-MM-DD]
                          [--report]

`--report` lists every public-header -> detail-header pair before the verdict.

Exit codes: 0 clean, 1 violation, 2 usage/read error.
"""

from __future__ import annotations

import argparse
import datetime as _dt
import importlib.util
import os
import sys
from pathlib import Path

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))

from check_layering import INCLUDE  # noqa: E402  (shared include scanner)

_LINK_SPEC = importlib.util.spec_from_file_location(
    "nexigen_check_link_graph", _HERE / "check_link_graph.py")
assert _LINK_SPEC is not None and _LINK_SPEC.loader is not None
link_graph = importlib.util.module_from_spec(_LINK_SPEC)
_LINK_SPEC.loader.exec_module(link_graph)

DEFAULT_BASELINE = "cmake/detail-api-baseline.tsv"
BASELINE_HEADER = "# public_header\tdetail_header\tdeadline\treason"
CEILING_PREFIX = "# ceiling"
INCLUDE_ROOT = Path("include") / "nexigen"
HEADER_SUFFIX = ".hpp"


class Violation:
    __slots__ = ("file", "line", "include")

    def __init__(self, file: str, line: int, include: str) -> None:
        self.file = file
        self.line = line
        self.include = include

    def key(self) -> tuple[str, str]:
        return (self.file, self.include)

    def __str__(self) -> str:
        return f"{self.file}:{self.line}: {self.file} -> {self.include}"


def public_header(path: Path, base: Path) -> str | None:
    """Module of a public header, or None for a detail header or a loose file."""
    within = path.relative_to(base)
    parts = within.parts
    if len(parts) < 2 or "detail" in parts[1:-1]:
        return None
    return parts[0]


def normalize_include(rel: Path, target: str) -> str | None:
    """An include spelling resolved to `nexigen/<module>/...`, if it is one."""
    if target.startswith("nexigen/"):
        return target
    resolved = Path(os.path.normpath((rel.parent / target).as_posix()))
    try:
        within = resolved.relative_to(INCLUDE_ROOT)
    except ValueError:
        return None
    return "nexigen/" + within.as_posix()


def public_headers_from_ownership(root: Path) -> set[str] | None:
    """The public headers named by the CMake ownership map, or None."""
    targets_path = root / "cmake" / "link-targets.tsv"
    if not targets_path.is_file():
        return None
    targets, target_errors = link_graph.parse_targets(
        targets_path.read_text(encoding="utf-8"))
    if target_errors:
        return None
    cmake_files: list[Path] = []
    root_cmake = root / "CMakeLists.txt"
    if root_cmake.is_file():
        cmake_files.append(root_cmake)
    src_root = root / "src"
    if src_root.is_dir():
        cmake_files.extend(sorted(src_root.rglob("CMakeLists.txt")))
    if not cmake_files:
        return None
    owner, ownership_errors = link_graph.collect_ownership(root, cmake_files, targets)
    if ownership_errors:
        return None
    public = {header for header, (_target, is_public, _file_set) in owner.items()
              if is_public}
    return public or None


def scan(root: Path, public_headers: set[str] | None = None
         ) -> tuple[list[Violation], list[str]]:
    base = root / INCLUDE_ROOT
    if not base.is_dir():
        return [], [f"detail-privacy: header tree not found: {base}"]
    if public_headers is None:
        paths = sorted(base.rglob("*" + HEADER_SUFFIX))
    else:
        paths = sorted(root / header for header in public_headers
                       if header.endswith(HEADER_SUFFIX) and (root / header).is_file())
    violations: list[Violation] = []
    for path in paths:
        module = public_header(path, base)
        if module is None:
            continue
        rel = path.relative_to(root)
        rel_posix = rel.as_posix()
        prefix = f"nexigen/{module}/"
        text = path.read_text(encoding="utf-8", errors="ignore")
        for number, line in enumerate(text.splitlines(), start=1):
            match = INCLUDE.match(line)
            if not match:
                continue
            target = normalize_include(rel, match.group(1))
            if target is None or not target.startswith(prefix):
                continue
            rest = target[len(prefix):]
            if "detail/" not in rest:
                continue
            violations.append(Violation(rel_posix, number, target))
    return violations, []


def parse_baseline(text: str) -> tuple[list[dict[str, str]], int | None, list[str]]:
    rows: list[dict[str, str]] = []
    errors: list[str] = []
    header_seen = False
    ceiling: int | None = None
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == BASELINE_HEADER
                continue
            if not raw.startswith(CEILING_PREFIX):
                continue
            cells = raw.split("\t")
            if len(cells) != 2 or cells[0].strip() != CEILING_PREFIX:
                errors.append(f"baseline:{number}: ceiling must be "
                              f"'# ceiling<TAB>N'")
                continue
            try:
                ceiling = int(cells[1].strip())
            except ValueError:
                errors.append(f"baseline:{number}: ceiling '{cells[1].strip()}' "
                              f"is not an integer")
                continue
            if ceiling < 0:
                errors.append(f"baseline:{number}: ceiling '{ceiling}' is negative")
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"baseline:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        public, detail, deadline, reason = (cell.strip() for cell in cells)
        if not public or not detail or not deadline or not reason:
            errors.append(f"baseline:{number}: every field is required")
            continue
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"baseline:{number}: deadline '{deadline}' is not an ISO date")
            continue
        rows.append({"number": str(number), "public_header": public,
                     "detail_header": detail, "deadline": deadline,
                     "reason": reason})
    if not header_seen:
        errors.append("baseline: missing the '# public_header<TAB>detail_header"
                      "<TAB>deadline<TAB>reason' header")
    if ceiling is None:
        errors.append("baseline: missing the '# ceiling<TAB>N' comment")
    return rows, ceiling, errors


def run(root: Path, baseline_path: Path, today: _dt.date, report: bool,
        public_headers: set[str] | None = None) -> int:
    if not baseline_path.is_file():
        print(f"detail-privacy: baseline not found: {baseline_path}", file=sys.stderr)
        return 2
    baseline_rows, ceiling, errors = parse_baseline(
        baseline_path.read_text(encoding="utf-8"))
    if ceiling is not None and len(baseline_rows) > ceiling:
        errors.append(f"baseline: {len(baseline_rows)} row(s) exceed the committed "
                      f"ceiling {ceiling}; the baseline only shrinks (delete rows, "
                      f"do not add them)")
    if public_headers is None:
        public_headers = public_headers_from_ownership(root)
    violations, scan_errors = scan(root, public_headers)
    errors.extend(scan_errors)

    baselined: dict[tuple[str, str], dict[str, str]] = {}
    for row in baseline_rows:
        if _dt.date.fromisoformat(row["deadline"]) < today:
            errors.append(f"baseline:{row['number']}: row expired on {row['deadline']}: "
                          f"{row['public_header']} -> {row['detail_header']}")
        key = (row["public_header"], row["detail_header"])
        if key in baselined:
            errors.append(f"baseline:{row['number']}: duplicate row for "
                          f"{row['public_header']} -> {row['detail_header']}")
            continue
        baselined[key] = row

    if report:
        for violation in violations:
            print(f"{violation.file} -> {violation.include}")

    seen: set[tuple[str, str]] = set()
    for violation in violations:
        key = violation.key()
        if key not in baselined:
            errors.append(f"{violation} (not in the baseline)")
            continue
        seen.add(key)

    for key, row in sorted(baselined.items()):
        if key not in seen:
            errors.append(f"baseline:{row['number']}: stale row, the include no longer "
                          f"exists: {row['public_header']} -> {row['detail_header']} "
                          f"(delete the row)")

    if errors:
        for message in errors:
            print(message)
        print(f"detail-privacy: {len(errors)} violation(s)")
        return 1
    print(f"detail-privacy: ok ({len(baselined)} of {ceiling} baseline row(s), "
          f"{len({key[0] for key in baselined})} public header(s))")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--today", default=None)
    parser.add_argument("--report", action="store_true",
                        help="list every public-header -> detail-header pair")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    baseline = Path(args.baseline)
    if not baseline.is_absolute():
        baseline = root / baseline
    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, baseline, today, args.report)


if __name__ == "__main__":
    sys.exit(main())
