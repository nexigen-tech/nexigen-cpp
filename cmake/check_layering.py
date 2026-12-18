#!/usr/bin/env python3
"""Enforce the module layering contract of the include graph.

Two rules, both driven by `cmake/layering.tsv` and recorded in
`cmake/layering-baseline.tsv`:

* rank -- a file in module M under `include/` or `src/` may include headers of
  M itself or of modules with a strictly lower rank;
* detail -- no file under `include/`, `src/` or `tools/` may include another
  module's `detail/` header (a tool may include the `detail/` of the module it
  wraps; `core/detail` is counted and baselined instead of forbidden; the
  installed definitions-support rows in `cmake/definitions-support.tsv` are the
  only allowed cross-module detail includes, ADR 0051);
* core-runtime-type -- a header of `core` may not declare a thread, worker,
  pool, ring or affinity type/operation; those live in `runtime` (ADR 0024).

A header carrying `// nexigen-shim: forwards to <header>` is exempt from the
rank rule for that forward and may only contain the forward, namespace aliases
and comments; repository code other than the shim compatibility test must not
include a shim.

`quality/shim-budget.tsv` records how many marked shims each module may keep
(`module<TAB>count<TAB>deadline<TAB>reason`). A module above its count fails, a
row above the measured count fails as stale, and a non-zero row past its
deadline fails, so the count only shrinks and a shim is always a recorded,
dated measure.

A `core-detail-count` row is valid only while its module still includes a
`nexigen/core/detail/` header: the row is a per-module ceiling, there is at most
one row per module, and a duplicate row fails. A row whose module has no such
include fails as stale, so an include without a row and a row without an include
both fail.

Usage:
  check_layering.py [--root DIR] [--table PATH] [--baseline PATH]
                    [--shim-budget PATH] [--definitions-support PATH]
                    [--today YYYY-MM-DD]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from pathlib import Path

_HERE = Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))

from check_definitions_support import allowed_for_com, load_manifest  # noqa: E402

DEFAULT_TABLE = "cmake/layering.tsv"
DEFAULT_BASELINE = "cmake/layering-baseline.tsv"
DEFAULT_SHIM_BUDGET = "quality/shim-budget.tsv"
DEFAULT_DEFINITIONS_SUPPORT = "cmake/definitions-support.tsv"
TABLE_HEADER = "# module\trank\tnote"
BASELINE_HEADER = "# file\tline\trule\tinclude\tdeadline\treason"
SHIM_BUDGET_HEADER = "# module\tcount\tdeadline\treason"

RANK_RULE = "rank"
DETAIL_RULE = "detail"
SHIM_USE_RULE = "shim-use"
CORE_DETAIL_RULE = "core-detail-count"
CORE_RUNTIME_RULE = "core-runtime-type"
BASELINE_RULES = (RANK_RULE, DETAIL_RULE, SHIM_USE_RULE, CORE_DETAIL_RULE)

# Declarations that belong to the runtime module (change split-core-runtime).
# Comments are stripped before matching, so a doc mention is not a violation.
CORE_RUNTIME_DECL = re.compile(
    r"^\s*(?:template\s*<[^>]*>\s*)?(?:class|struct)\s+"
    r"(?:alignas\s*\([^)]*\)\s+)?"
    r"(CpuSet|ThreadSpec|ThreadApplyReport|WorkerThread|SpscRingBuffer|ShardPool)\b")
CORE_RUNTIME_FUNC = re.compile(r"\b(pin_self|self_affinity)\s*\(")

RANK_DIRS = ("include", "src")
DETAIL_DIRS = ("include", "src", "tools")
SCAN_DIRS = ("include", "src", "tools", "tests", "examples")
SOURCE_SUFFIXES = (".hpp", ".cpp", ".cc", ".h")

# Files that may include a marked shim: only the compatibility test that
# asserts the aliases of a released path.
SHIM_ALLOWED = ("tests/contracts/shim_compat_test.cpp",)

# The module a daemon under `tools/` wraps; it may include that module's
# `detail/` headers. Tools not listed here may not include any foreign detail.
TOOL_MODULES = {
    "nexigen-canmon": "hw",
    "nexigen-chronod": "chrono",
    "nexigen-em": "exec",
    "nexigen-exec": "exec",
    "nexigen-hub": "hub",
    "nexigen-logd": "logging",
    "nexigen-metricsd": "metrics",
    "nexigen-phmd": "phm",
    "nexigen-recd": "recorder",
    "nexigen-sm": "sm",
    "nexigen-traced": "tracing",
}

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
NEXIGEN = re.compile(r"^nexigen/([A-Za-z0-9_]+)/")
SHIM_MARKER = re.compile(r"^\s*//\s*nexigen-shim:\s*forwards to\s+(\S+)\s*$")
# Lines a shim may contain once comments and blank lines are removed.
NAME = r"(?:::)?[A-Za-z_][A-Za-z0-9_]*(?:::[A-Za-z_][A-Za-z0-9_]*)*"
ALIAS = rf"using\s+{NAME}(?:\s*=\s*{NAME})?\s*;"
SHIM_LINE = re.compile(
    r"^(?:#\s*pragma\s+once"
    r"|#\s*include\s*[<\"][^>\"]+[>\"]"
    rf"|namespace\s+{NAME}\s*\{{"
    rf"|namespace\s+{NAME}\s*=\s*{NAME}\s*;"
    rf"|{ALIAS}"
    rf"|namespace\s+{NAME}\s*\{{\s*{ALIAS}\s*\}}"
    r"|\}|\{)$")


class Violation:
    __slots__ = ("file", "line", "rule", "include", "message")

    def __init__(self, file: str, line: int, rule: str, include: str,
                 message: str) -> None:
        self.file = file
        self.line = line
        self.rule = rule
        self.include = include
        self.message = message

    def key(self) -> tuple[str, str, str]:
        return (self.file, self.rule, self.include)

    def __str__(self) -> str:
        return f"{self.file}:{self.line}: {self.message}"


def parse_table(text: str) -> tuple[dict[str, int], list[str]]:
    ranks: dict[str, int] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == TABLE_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"layering:{number}: expected 3 tab-separated fields, got {len(cells)}")
            continue
        module, rank_text, note = (cell.strip() for cell in cells)
        if not module or not rank_text or not note:
            errors.append(f"layering:{number}: module, rank and note are required")
            continue
        try:
            rank = int(rank_text)
        except ValueError:
            errors.append(f"layering:{number}: rank '{rank_text}' is not an integer")
            continue
        if rank < 0:
            errors.append(f"layering:{number}: rank '{rank}' is negative")
            continue
        if module in ranks:
            errors.append(f"layering:{number}: module '{module}' is declared twice")
            continue
        ranks[module] = rank
    if not header_seen:
        errors.append("layering: missing the '# module<TAB>rank<TAB>note' header")
    return ranks, errors


def parse_baseline(text: str) -> tuple[list[dict[str, str]], list[str]]:
    rows: list[dict[str, str]] = []
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == BASELINE_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 6:
            errors.append(f"baseline:{number}: expected 6 tab-separated fields, got {len(cells)}")
            continue
        file, line_text, rule, include, deadline, reason = (cell.strip() for cell in cells)
        if not file or not line_text or not rule or not include or not deadline or not reason:
            errors.append(f"baseline:{number}: every field is required")
            continue
        if rule not in BASELINE_RULES:
            errors.append(f"baseline:{number}: unknown rule '{rule}'")
            continue
        try:
            int(line_text)
        except ValueError:
            errors.append(f"baseline:{number}: line '{line_text}' is not an integer")
            continue
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"baseline:{number}: deadline '{deadline}' is not an ISO date")
            continue
        rows.append({"number": str(number), "file": file, "line": line_text,
                     "rule": rule, "include": include, "deadline": deadline,
                     "reason": reason})
    if not header_seen:
        errors.append("baseline: missing the '# file<TAB>line<TAB>rule<TAB>include"
                      "<TAB>deadline<TAB>reason' header")
    return rows, errors


def parse_shim_budget(text: str) -> tuple[dict[str, dict[str, str]], list[str]]:
    rows: dict[str, dict[str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == SHIM_BUDGET_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"shim-budget:{number}: expected 4 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        module, count_text, deadline, reason = (cell.strip() for cell in cells)
        if not module or not count_text or not deadline or not reason:
            errors.append(f"shim-budget:{number}: module, count, deadline and reason "
                          f"are required")
            continue
        try:
            count = int(count_text)
        except ValueError:
            errors.append(f"shim-budget:{number}: count '{count_text}' is not an integer")
            continue
        if count < 0:
            errors.append(f"shim-budget:{number}: count '{count}' is negative")
            continue
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"shim-budget:{number}: deadline '{deadline}' is not an ISO date")
            continue
        if module in rows:
            errors.append(f"shim-budget:{number}: module '{module}' is declared twice")
            continue
        rows[module] = {"number": str(number), "count": str(count),
                        "deadline": deadline, "reason": reason}
    if not header_seen:
        errors.append("shim-budget: missing the '# module<TAB>count<TAB>deadline"
                      "<TAB>reason' header")
    return rows, errors


def shim_modules(shims: dict[str, str]) -> dict[str, list[str]]:
    """Group marked shims by owning module, keeping the include paths."""
    modules: dict[str, list[str]] = {}
    for include_path in shims:
        parts = include_path.split("/")
        module = parts[1] if len(parts) > 1 else "?"
        modules.setdefault(module, []).append(include_path)
    for paths in modules.values():
        paths.sort()
    return modules


def check_shim_budget(path: Path, shims: dict[str, str], today: _dt.date) -> list[str]:
    if not path.is_file():
        return [f"shim-budget: budget file not found: {path}"]
    rows, errors = parse_shim_budget(path.read_text(encoding="utf-8"))
    modules = shim_modules(shims)
    for module, paths in sorted(modules.items()):
        row = rows.get(module)
        if row is None:
            errors.append(f"shim-budget: {module} has {len(paths)} shim(s) but no row: "
                          f"{', '.join(paths)}")
            continue
        budget = int(row["count"])
        if len(paths) > budget:
            errors.append(f"shim-budget:{row['number']}: {module} has {len(paths)} shim(s), "
                          f"budget {budget}: {', '.join(paths)}")
    for module, row in sorted(rows.items()):
        measured = len(modules.get(module, []))
        budget = int(row["count"])
        if measured < budget:
            errors.append(f"shim-budget:{row['number']}: row for {module} is stale at "
                          f"{budget}, measured {measured} (lower the row)")
        if budget > 0 and _dt.date.fromisoformat(row["deadline"]) < today:
            errors.append(f"shim-budget:{row['number']}: row for {module} expired on "
                          f"{row['deadline']}")
    return errors


def module_of(rel: Path) -> str | None:
    """Owning module of a repository-relative source path, if it has one."""
    parts = rel.parts
    if len(parts) < 3:
        return None
    if parts[0] == "include" and parts[1] == "nexigen":
        return parts[2]
    if parts[0] == "src":
        return parts[1]
    return None


def tool_modules(rel: Path) -> tuple[str, ...]:
    parts = rel.parts
    if parts[0] != "tools" or len(parts) < 3:
        return ()
    return (TOOL_MODULES[parts[1]],) if parts[1] in TOOL_MODULES else ()


def relative_include(rel: Path, lineno: int, target: str) -> str:
    """Resolve an include to a repository-relative path for comparison."""
    if target.startswith("nexigen/"):
        return "include/" + target
    parent = rel.parent
    base = (parent / target).as_posix()
    # Keep the value stable for the baseline even if the path contains '..'.
    return str(Path(base))


def read_shims(root: Path) -> tuple[dict[str, str], list[str], list[Violation]]:
    """Map include path -> forward target for every marked shim, and lint them."""
    shims: dict[str, str] = {}
    errors: list[str] = []
    violations: list[Violation] = []
    for path in sorted((root / "include" / "nexigen").rglob("*.hpp")):
        rel = path.relative_to(root)
        text = path.read_text(encoding="utf-8", errors="ignore")
        target: str | None = None
        for line in text.splitlines():
            match = SHIM_MARKER.match(line)
            if match:
                target = match.group(1).strip("<>\"").strip()
                break
        if target is None:
            continue
        include_path = rel.relative_to("include").as_posix()
        shims[include_path] = target
        resolved = relative_include(rel, 1, target)
        if not (root / resolved).is_file():
            violations.append(Violation(
                rel.as_posix(), 1, "shim-content", include_path,
                f"shim marker forwards to {target} but the target does not exist"))
            continue
        includes = [match.group(1) for match in
                    (INCLUDE.match(line) for line in text.splitlines()) if match]
        if includes != [target]:
            violations.append(Violation(
                rel.as_posix(), 1, "shim-content", include_path,
                f"shim marker forwards to {target} but the header includes "
                f"{includes or 'nothing'}"))
            continue
        for number, raw in enumerate(text.splitlines(), start=1):
            code = raw.split("//", 1)[0].strip()
            if code == "" or SHIM_LINE.match(code):
                continue
            violations.append(Violation(
                rel.as_posix(), number, "shim-content", include_path,
                f"marked shim contains content of its own: {code!r}"))
    return shims, errors, violations


def code_lines(text: str) -> list[str]:
    """Return the text with comments removed, keeping one entry per line."""
    without_block = re.sub(r"/\*.*?\*/",
                           lambda match: "\n" * match.group(0).count("\n"),
                           text, flags=re.S)
    return [line.split("//", 1)[0] for line in without_block.splitlines()]


def scan_core_runtime_types(root: Path) -> list[Violation]:
    """Reject a runtime type or affinity operation declared under `core`."""
    violations: list[Violation] = []
    base = root / "include" / "nexigen" / "core"
    if not base.is_dir():
        return violations
    for path in sorted(base.rglob("*.hpp")):
        rel = path.relative_to(root)
        for number, code in enumerate(
                code_lines(path.read_text(encoding="utf-8", errors="ignore")), start=1):
            match = CORE_RUNTIME_DECL.search(code) or CORE_RUNTIME_FUNC.search(code)
            if match is None:
                continue
            violations.append(Violation(
                rel.as_posix(), number, CORE_RUNTIME_RULE, match.group(1),
                f"core declares a runtime type or operation: {match.group(1)}"))
    return violations


def scan(root: Path, ranks: dict[str, int],
         definitions_support: set[str] | None = None
         ) -> tuple[list[Violation], dict[str, int], list[str], dict[str, str]]:
    violations: list[Violation] = []
    errors: list[str] = []
    core_detail: dict[str, int] = {}
    allowed_support = definitions_support if definitions_support is not None else set()
    shims, shim_errors, shim_violations = read_shims(root)
    errors.extend(shim_errors)
    violations.extend(shim_violations)
    violations.extend(scan_core_runtime_types(root))

    unranked = sorted(path.name for path in (root / "include" / "nexigen").iterdir()
                      if path.is_dir() and path.name not in ranks)
    for module in unranked:
        errors.append(f"include/nexigen/{module}: unranked module "
                      f"(add a row to {DEFAULT_TABLE})")

    for directory in SCAN_DIRS:
        base = root / directory
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            rel = path.relative_to(root)
            rel_posix = rel.as_posix()
            own = module_of(rel)
            if own is not None and own not in ranks:
                own = None
            wrapped = tool_modules(rel)
            text = path.read_text(encoding="utf-8", errors="ignore")
            for number, line in enumerate(text.splitlines(), start=1):
                match = INCLUDE.match(line)
                if not match:
                    continue
                target = match.group(1)
                if target in shims:
                    if rel_posix in SHIM_ALLOWED:
                        continue
                    violations.append(Violation(
                        rel_posix, number, SHIM_USE_RULE, target,
                        f"{own or rel.parts[1]} -> shim ({target})"))
                    continue
                module_match = NEXIGEN.match(target)
                if not module_match:
                    continue
                target_module = module_match.group(1)
                if target_module == own:
                    if directory in ("include", "src") and "/core/detail/" in target:
                        core_detail[own] = core_detail.get(own, 0) + 1
                    continue
                if "/core/detail/" in target and directory in ("include", "src"):
                    core_detail[own or "?"] = core_detail.get(own or "?", 0) + 1
                    continue
                if target_module not in ranks:
                    continue
                if directory in RANK_DIRS and own is not None and \
                        ranks[target_module] >= ranks[own]:
                    violations.append(Violation(
                        rel_posix, number, RANK_RULE, target,
                        f"{own} -> {target_module} ({target})"))
                is_detail = f"/{target_module}/detail/" in "/" + target
                if is_detail and directory in DETAIL_DIRS and target_module != "core":
                    allowed = (directory == "tools" and target_module in wrapped) or \
                        target in allowed_support
                    if not allowed:
                        violations.append(Violation(
                            rel_posix, number, DETAIL_RULE, target,
                            f"{own or rel.parts[1]} -> {target_module} ({target})"))
    return violations, core_detail, errors, shims


def run(root: Path, table_path: Path, baseline_path: Path, today: _dt.date,
        shim_budget_path: Path | None = None,
        definitions_support_path: Path | None = None) -> int:
    ranks, errors = parse_table(table_path.read_text(encoding="utf-8")) \
        if table_path.is_file() else ({}, [f"layering: rank table not found: {table_path}"])
    if not baseline_path.is_file():
        errors.append(f"layering: baseline not found: {baseline_path}")
        baseline_rows: list[dict[str, str]] = []
    else:
        baseline_rows, baseline_errors = parse_baseline(
            baseline_path.read_text(encoding="utf-8"))
        errors.extend(baseline_errors)

    manifest_path = definitions_support_path or (root / DEFAULT_DEFINITIONS_SUPPORT)
    definitions_rows, definitions_errors = load_manifest(root, manifest_path)
    if definitions_errors:
        errors.extend(definitions_errors)
        allowed_support: set[str] = set()
    else:
        allowed_support = allowed_for_com(definitions_rows, True)

    violations, core_detail, scan_errors, shims = scan(root, ranks, allowed_support)
    errors.extend(scan_errors)
    if shim_budget_path is not None:
        errors.extend(check_shim_budget(shim_budget_path, shims, today))

    baselined: dict[tuple[str, str, str], dict[str, str]] = {}
    count_rows: dict[str, dict[str, str]] = {}
    for row in baseline_rows:
        expired = _dt.date.fromisoformat(row["deadline"]) < today
        if expired:
            errors.append(f"baseline:{row['number']}: row expired on {row['deadline']}: "
                          f"{row['file']} ({row['rule']})")
        if row["rule"] == CORE_DETAIL_RULE:
            if row["file"] in count_rows:
                errors.append(f"baseline:{row['number']}: duplicate "
                              f"{CORE_DETAIL_RULE} row for {row['file']}")
                continue
            count_rows[row["file"]] = row
            continue
        key = (row["file"], row["rule"], row["include"])
        if key in baselined:
            errors.append(f"baseline:{row['number']}: duplicate row for "
                          f"{row['file']} {row['rule']} {row['include']}")
            continue
        baselined[key] = row

    seen: set[tuple[str, str, str]] = set()
    for violation in violations:
        if violation.rule not in BASELINE_RULES:
            errors.append(str(violation))
            continue
        key = violation.key()
        if key not in baselined:
            errors.append(f"{violation} (not in the baseline)")
            continue
        seen.add(key)
        if violation.line != int(baselined[key]["line"]):
            print(f"layering: note: {key[0]} moved to line {violation.line}; "
                  f"baseline lists {baselined[key]['line']}")

    for key, row in sorted(baselined.items()):
        if key not in seen:
            errors.append(f"baseline:{row['number']}: stale row, the violation no longer "
                          f"exists: {row['file']} {row['rule']} {row['include']} "
                          f"(delete the row)")

    for module, count in sorted(core_detail.items()):
        row = count_rows.get(module)
        if row is None:
            errors.append(f"{module}: {count} core/detail include(s) with no "
                          f"{CORE_DETAIL_RULE} baseline row")
        elif count > int(row["line"]):
            errors.append(f"{module}: core/detail includes grew from {row['line']} "
                          f"to {count}")

    for module, row in sorted(count_rows.items()):
        if core_detail.get(module, 0) == 0:
            errors.append(f"baseline:{row['number']}: stale row, the violation no "
                          f"longer exists: {module} {CORE_DETAIL_RULE} "
                          f"nexigen/core/detail (delete the row)")

    if errors:
        for message in errors:
            print(message)
        print(f"layering: {len(errors)} violation(s)")
        return 1
    rank_rows = sum(1 for row in baseline_rows if row["rule"] != CORE_DETAIL_RULE)
    total_core_detail = sum(core_detail.values())
    print(f"layering: ok ({rank_rows} baseline row(s), {total_core_detail} "
          f"core/detail include(s) in {len(core_detail)} module(s), "
          f"{len(shims)} shim(s) within budget)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--table", default=DEFAULT_TABLE)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--shim-budget", default=DEFAULT_SHIM_BUDGET)
    parser.add_argument("--definitions-support", "--manifest",
                        dest="definitions_support",
                        default=DEFAULT_DEFINITIONS_SUPPORT)
    parser.add_argument("--today", default=None)
    args = parser.parse_args()
    root = Path(args.root).resolve()
    table = Path(args.table)
    if not table.is_absolute():
        table = root / table
    baseline = Path(args.baseline)
    if not baseline.is_absolute():
        baseline = root / baseline
    shim_budget = Path(args.shim_budget)
    if not shim_budget.is_absolute():
        shim_budget = root / shim_budget
    definitions_support = Path(args.definitions_support)
    if not definitions_support.is_absolute():
        definitions_support = root / definitions_support
    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, table, baseline, today, shim_budget, definitions_support)


if __name__ == "__main__":
    sys.exit(main())
