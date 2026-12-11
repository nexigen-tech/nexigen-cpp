#!/usr/bin/env python3
"""Enforce the module link graph against the include graph.

The module layering gate (`cmake/check_layering.py`) proves which modules the
files include. This gate proves that the declared CMake link graph makes the
same dependencies available, and that no link points up or sideways.

Rules, driven by `cmake/link-targets.tsv`, `cmake/layering.tsv` and recorded in
`cmake/link-graph-baseline.tsv`:

* include-without-link -- a module that includes a header of another module must
  reach that module through a declared link. An include from `include/` needs a
  propagating (`PUBLIC`/`INTERFACE`) edge; an include from `src/` accepts any
  edge. Reachability starts from every target of the module (secondaries
  included) and continues only through the primary target of another module.
* link-against-rank -- a declared edge between two modules must point strictly
  downward in the rank table.
* link-without-include -- a direct module-to-module link that no include of the
  linking module justifies is reported.

Usage:
  check_link_graph.py [--root DIR] [--cmake PATH] [--targets PATH]
                      [--table PATH] [--baseline PATH] [--today YYYY-MM-DD]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import re
import sys
from pathlib import Path

import importlib.util

_HERE = Path(__file__).resolve().parent
_LAYERING_SPEC = importlib.util.spec_from_file_location(
    "nexigen_check_layering", _HERE / "check_layering.py")
layering = importlib.util.module_from_spec(_LAYERING_SPEC)
assert _LAYERING_SPEC.loader is not None
_LAYERING_SPEC.loader.exec_module(layering)

DEFAULT_TARGETS = "cmake/link-targets.tsv"
DEFAULT_TABLE = "cmake/layering.tsv"
DEFAULT_BASELINE = "cmake/link-graph-baseline.tsv"
TARGETS_HEADER = "# target\tmodule\trole"
BASELINE_HEADER = "# module\tdependency\trule\tkind\tcount\tdeadline\treason"

INCLUDE_WITHOUT_LINK = "include-without-link"
LINK_AGAINST_RANK = "link-against-rank"
LINK_WITHOUT_INCLUDE = "link-without-include"
BASELINE_RULES = (INCLUDE_WITHOUT_LINK, LINK_AGAINST_RANK, LINK_WITHOUT_INCLUDE)
KINDS = ("hdr", "src", "-")

PROPAGATING = frozenset({"PUBLIC", "INTERFACE"})
VISIBILITY_KEYWORDS = frozenset({"PUBLIC", "PRIVATE", "INTERFACE"})
LINK_KEYWORDS = frozenset({"debug", "optimized", "general"})
ROLES = {"primary", "secondary", "ignore"}

# `nexigen_` tokens inside a variable or generator expression are unreadable:
# the parser cannot tell whether the link exists in every configuration. The
# build-tree infrastructure target is the one explicit exception, because it is
# not a module link and is mapped to no module.
IGNORED_IN_EXPRESSIONS = frozenset({"nexigen_options"})

COMMAND = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
NEXIGEN_TARGET = re.compile(r"nexigen_[A-Za-z0-9_]+")
EXPRESSION = re.compile(r"\$\{[^}]*\}|\$<[^>]*>")
NEXIGEN_IN_EXPRESSION = re.compile(r"nexigen_[A-Za-z0-9_]+")


class ParseError(Exception):
    """A CMake construct the gate cannot read safely."""


def _skip_comment(text: str, index: int) -> int:
    """Return the index after the comment that starts at `index`."""
    if text.startswith("#[[", index):
        end = text.find("]]", index + 3)
        return len(text) if end < 0 else end + 2
    match = re.match(r"#\[(=*)\[", text[index:])
    if match:
        close = "]" + match.group(1) + "]"
        end = text.find(close, index + len(match.group(0)))
        return len(text) if end < 0 else end + len(close)
    newline = text.find("\n", index)
    return len(text) if newline < 0 else newline + 1


def _skip_quoted(text: str, index: int) -> int:
    index += 1
    while index < len(text):
        if text[index] == "\\":
            index += 2
            continue
        if text[index] == '"':
            return index + 1
        index += 1
    raise ParseError("unterminated quoted argument")


def _skip_bracket(text: str, index: int) -> int | None:
    """Skip a CMake bracket argument `[=[ ... ]=]`, if one starts here."""
    match = re.match(r"\[(=*)\[", text[index:])
    if not match:
        return None
    close = "]" + match.group(1) + "]"
    end = text.find(close, index + len(match.group(0)))
    if end < 0:
        raise ParseError("unterminated bracket argument")
    return end + len(close)


def _scan_parens(text: str, start: int) -> tuple[str, int]:
    """Return (body, index after the closing paren) for the call at `start`."""
    depth = 0
    index = start
    while index < len(text):
        char = text[index]
        if char == "#":
            index = _skip_comment(text, index)
            continue
        if char == '"':
            index = _skip_quoted(text, index)
            continue
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return text[start + 1:index], index + 1
        index += 1
    raise ParseError("unterminated command call")


def iter_commands(text: str):
    """Yield (name, body, line) for every command call in a CMake file."""
    index = 0
    line = 1
    while index < len(text):
        char = text[index]
        if char == "#":
            new_index = _skip_comment(text, index)
            line += text.count("\n", index, new_index)
            index = new_index
            continue
        if char == '"':
            new_index = _skip_quoted(text, index)
            line += text.count("\n", index, new_index)
            index = new_index
            continue
        bracket_end = _skip_bracket(text, index) if char == "[" else None
        if bracket_end is not None:
            line += text.count("\n", index, bracket_end)
            index = bracket_end
            continue
        match = COMMAND.match(text, index)
        if not match:
            line += text.count("\n", index, index + 1)
            index += 1
            continue
        name = match.group(0)
        after = match.end()
        while after < len(text) and text[after] in " \t\r\n":
            after += 1
        if after < len(text) and text[after] == "(":
            body, end = _scan_parens(text, after)
            yield name, body, line
            line += text.count("\n", index, end)
            index = end
        else:
            line += text.count("\n", index, match.end())
            index = match.end()


def tokenize(body: str) -> list[str]:
    """Split a command body into CMake arguments, dropping comments."""
    tokens: list[str] = []
    index = 0
    while index < len(body):
        char = body[index]
        if char in " \t\r\n":
            index += 1
            continue
        if char == "#":
            index = _skip_comment(body, index)
            continue
        if char == '"':
            end = _skip_quoted(body, index)
            tokens.append(body[index + 1:end - 1])
            index = end
            continue
        bracket_end = _skip_bracket(body, index) if char == "[" else None
        if bracket_end is not None:
            tokens.append(body[index:bracket_end])
            index = bracket_end
            continue
        start = index
        while index < len(body) and body[index] not in " \t\r\n":
            index += 1
        tokens.append(body[start:index])
    return tokens


def _contains_unreadable_expression(token: str) -> bool:
    for expression in EXPRESSION.findall(token):
        for target in NEXIGEN_IN_EXPRESSION.findall(expression):
            if target not in IGNORED_IN_EXPRESSIONS:
                return True
    return False


def parse_links(text: str) -> dict[str, dict[str, set[str]]]:
    """Map target -> dependency target -> visibility keywords.

    Every `target_link_libraries` call contributes to the union, so branches of
    an `if()` are merged. Calls whose target is not a literal name (for example
    a loop variable) are skipped; unreadable `nexigen_` arguments raise.
    """
    links: dict[str, dict[str, set[str]]] = {}
    for name, body, line in iter_commands(text):
        if name.lower() != "target_link_libraries":
            continue
        tokens = tokenize(body)
        if not tokens:
            continue
        target = tokens[0]
        if not NEXIGEN_TARGET.fullmatch(target):
            if NEXIGEN_TARGET.search(target):
                raise ParseError(
                    f"CMakeLists.txt:{line}: target '{target}' is not a "
                    f"literal nexigen_ target")
            continue
        visibility = "PUBLIC"
        for token in tokens[1:]:
            keyword = token.upper()
            if keyword in VISIBILITY_KEYWORDS:
                visibility = keyword
                continue
            if keyword in LINK_KEYWORDS:
                continue
            if _contains_unreadable_expression(token):
                raise ParseError(
                    f"CMakeLists.txt:{line}: nexigen_ link '{token}' is inside "
                    f"a variable or generator expression; declare it as a "
                    f"plain target")
            if NEXIGEN_TARGET.fullmatch(token):
                links.setdefault(target, {}).setdefault(token, set()).add(visibility)
    return links


def declared_targets(text: str) -> list[str]:
    """Every `nexigen_*` library target declared with `add_library`."""
    targets: list[str] = []
    for name, body, _line in iter_commands(text):
        if name.lower() != "add_library":
            continue
        tokens = tokenize(body)
        if tokens and NEXIGEN_TARGET.fullmatch(tokens[0]):
            targets.append(tokens[0])
    return targets


def parse_targets(text: str) -> tuple[dict[str, tuple[str, str]], list[str]]:
    """Parse the target table into target -> (module, role)."""
    targets: dict[str, tuple[str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == TARGETS_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"targets:{number}: expected 3 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        target, module, role = (cell.strip() for cell in cells)
        if not target or not module or not role:
            errors.append(f"targets:{number}: target, module and role are required")
            continue
        if role not in ROLES:
            errors.append(f"targets:{number}: unknown role '{role}'")
            continue
        if target in targets:
            errors.append(f"targets:{number}: target '{target}' is declared twice")
            continue
        targets[target] = (module, role)
    if not header_seen:
        errors.append("targets: missing the '# target<TAB>module<TAB>role' header")
    return targets, errors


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
        if len(cells) != 7:
            errors.append(f"baseline:{number}: expected 7 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        module, dependency, rule, kind, count, deadline, reason = (
            cell.strip() for cell in cells)
        if not all((module, dependency, rule, kind, count, deadline, reason)):
            errors.append(f"baseline:{number}: every field is required")
            continue
        if rule not in BASELINE_RULES:
            errors.append(f"baseline:{number}: unknown rule '{rule}'")
            continue
        if kind not in KINDS:
            errors.append(f"baseline:{number}: unknown kind '{kind}'")
            continue
        try:
            count_value = int(count)
        except ValueError:
            errors.append(f"baseline:{number}: count '{count}' is not an integer")
            continue
        if count_value < 0:
            errors.append(f"baseline:{number}: count '{count}' is negative")
            continue
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"baseline:{number}: deadline '{deadline}' is not an ISO date")
            continue
        rows.append({"number": str(number), "module": module,
                     "dependency": dependency, "rule": rule, "kind": kind,
                     "count": count, "deadline": deadline, "reason": reason})
    if not header_seen:
        errors.append("baseline: missing the '# module<TAB>dependency<TAB>rule"
                      "<TAB>kind<TAB>count<TAB>deadline<TAB>reason' header")
    return rows, errors


def scan_includes(root: Path, ranks: dict[str, int]):
    """Count cross-module includes per linking module, split by kind."""
    hdr: dict[str, dict[str, int]] = {}
    src: dict[str, dict[str, int]] = {}
    for directory in ("include", "src"):
        base = root / directory
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in layering.SOURCE_SUFFIXES:
                continue
            rel = path.relative_to(root)
            own = layering.module_of(rel)
            if own is None or own not in ranks:
                continue
            counts = hdr if directory == "include" else src
            text = path.read_text(encoding="utf-8", errors="ignore")
            for line in text.splitlines():
                match = layering.INCLUDE.match(line)
                if not match:
                    continue
                module_match = layering.NEXIGEN.match(match.group(1))
                if not module_match:
                    continue
                target_module = module_match.group(1)
                if target_module == own or target_module not in ranks:
                    continue
                counts.setdefault(own, {})
                counts[own][target_module] = counts[own].get(target_module, 0) + 1
    return hdr, src


def reachable_modules(module: str, edges: dict[str, dict[str, set[str]]],
                      targets_by_module: dict[str, list[str]],
                      primary_of: dict[str, str],
                      target_module: dict[str, str],
                      propagate_only: bool) -> set[str]:
    """Modules reachable from every target of `module` under the D3 rule."""
    own_targets = set(targets_by_module.get(module, ()))
    allowed = set(own_targets)
    allowed.update(primary_of.values())
    seen = set(own_targets)
    stack = sorted(seen)
    reached: set[str] = set()
    while stack:
        target = stack.pop()
        for dependency, visibilities in edges.get(target, {}).items():
            if propagate_only and not (visibilities & PROPAGATING):
                continue
            dependency_module = target_module.get(dependency)
            if dependency_module is None:
                continue
            if dependency_module != module:
                reached.add(dependency_module)
            if dependency in allowed and dependency not in seen:
                seen.add(dependency)
                stack.append(dependency)
    return reached


def collect_violations(ranks: dict[str, int],
                       targets: dict[str, tuple[str, str]],
                       edges: dict[str, dict[str, set[str]]],
                       hdr: dict[str, dict[str, int]],
                       src: dict[str, dict[str, int]]):
    """Return key -> {count, message} for every rule violation."""
    violations: dict[tuple[str, str, str, str], dict[str, object]] = {}

    target_module = {target: module for target, (module, role) in targets.items()
                     if role != "ignore"}
    targets_by_module: dict[str, list[str]] = {}
    primary_of: dict[str, str] = {}
    for target, (module, role) in targets.items():
        if role == "ignore":
            continue
        targets_by_module.setdefault(module, []).append(target)
        if role == "primary":
            primary_of[module] = target

    for module in sorted(ranks):
        propagating = reachable_modules(module, edges, targets_by_module,
                                        primary_of, target_module, True)
        any_link = reachable_modules(module, edges, targets_by_module,
                                     primary_of, target_module, False)
        for dependency, count in sorted(hdr.get(module, {}).items()):
            if dependency in propagating:
                continue
            key = (module, dependency, INCLUDE_WITHOUT_LINK, "hdr")
            violations[key] = {
                "count": count,
                "message": (f"{module} -> {dependency}: include without link "
                            f"(hdr, {count} line(s))")}
        for dependency, count in sorted(src.get(module, {}).items()):
            # A header include of the same pair already demands a propagating
            # link, which satisfies the source include as well, so the pair is
            # reported once, with kind `hdr`.
            if dependency in hdr.get(module, {}):
                continue
            if dependency in any_link:
                continue
            key = (module, dependency, INCLUDE_WITHOUT_LINK, "src")
            violations[key] = {
                "count": count,
                "message": (f"{module} -> {dependency}: include without link "
                            f"(src, {count} line(s))")}

    included: dict[str, set[str]] = {}
    for counts in (hdr, src):
        for module, dependencies in counts.items():
            included.setdefault(module, set()).update(dependencies)

    direct: set[tuple[str, str]] = set()
    for target, dependencies in edges.items():
        module = target_module.get(target)
        if module is None:
            continue
        for dependency in dependencies:
            dependency_module = target_module.get(dependency)
            if dependency_module is None or dependency_module == module:
                continue
            direct.add((module, dependency_module))
            if ranks[dependency_module] >= ranks[module]:
                key = (module, dependency_module, LINK_AGAINST_RANK, "-")
                violations.setdefault(key, {
                    "count": 1,
                    "message": (f"{target} -> {dependency}: link against rank")})

    for module, dependency in sorted(direct):
        if dependency in included.get(module, set()):
            continue
        key = (module, dependency, LINK_WITHOUT_INCLUDE, "-")
        violations[key] = {
            "count": 1,
            "message": f"{module} -> {dependency}: link without include"}
    return violations


def _check_tables(ranks: dict[str, int],
                  targets: dict[str, tuple[str, str]],
                  declared: list[str]) -> list[str]:
    errors: list[str] = []
    for target, (module, role) in sorted(targets.items()):
        if role != "ignore" and module not in ranks:
            errors.append(f"targets: '{target}' names unknown module '{module}'")
    declared_set = set(declared)
    for target in declared:
        if target not in targets:
            errors.append(f"targets: '{target}' has no row in {DEFAULT_TARGETS}")
    for target in sorted(set(targets) - declared_set):
        errors.append(f"targets: stale row '{target}' names a target CMake "
                      f"does not declare")
    primary_modules: set[str] = set()
    for target, (module, role) in targets.items():
        if role != "primary":
            continue
        if module in primary_modules:
            errors.append(f"targets: module '{module}' has more than one "
                          f"primary target")
        primary_modules.add(module)
    for module in sorted(ranks):
        if module not in primary_modules:
            errors.append(f"targets: module '{module}' has no primary target")
    return errors


def run(root: Path, cmake_path: Path, targets_path: Path, table_path: Path,
        baseline_path: Path, today: _dt.date) -> int:
    errors: list[str] = []
    ranks, rank_errors = (layering.parse_table(table_path.read_text(encoding="utf-8"))
                          if table_path.is_file()
                          else ({}, [f"link-graph: rank table not found: {table_path}"]))
    errors.extend(rank_errors)

    targets, target_errors = (parse_targets(targets_path.read_text(encoding="utf-8"))
                              if targets_path.is_file()
                              else ({}, [f"link-graph: target table not found: {targets_path}"]))
    errors.extend(target_errors)
    baseline_rows, baseline_errors = (parse_baseline(baseline_path.read_text(encoding="utf-8"))
                                      if baseline_path.is_file()
                                      else ([], [f"link-graph: baseline not found: {baseline_path}"]))
    errors.extend(baseline_errors)

    cmake_text = (cmake_path.read_text(encoding="utf-8") if cmake_path.is_file()
                  else "")
    if not cmake_text:
        errors.append(f"link-graph: {cmake_path} not found")
    try:
        edges = parse_links(cmake_text)
        declared = declared_targets(cmake_text)
    except ParseError as error:
        print(str(error))
        print("link-graph: 1 parse error(s)")
        return 1

    errors.extend(_check_tables(ranks, targets, declared))
    hdr, src = scan_includes(root, ranks)
    violations = collect_violations(ranks, targets, edges, hdr, src)

    baselined: dict[tuple[str, str, str, str], dict[str, str]] = {}
    for row in baseline_rows:
        if _dt.date.fromisoformat(row["deadline"]) < today:
            errors.append(f"baseline:{row['number']}: row expired on "
                          f"{row['deadline']}: {row['module']} -> "
                          f"{row['dependency']} ({row['rule']})")
        key = (row["module"], row["dependency"], row["rule"], row["kind"])
        if key in baselined:
            errors.append(f"baseline:{row['number']}: duplicate row for "
                          f"{row['module']} -> {row['dependency']} {row['rule']}")
            continue
        baselined[key] = row

    for key, violation in sorted(violations.items()):
        row = baselined.get(key)
        if row is None:
            errors.append(f"{violation['message']} (not in the baseline)")
            continue
        count = int(row["count"])
        actual = int(violation["count"])
        if actual > count:
            errors.append(f"{violation['message']}: grew from {count} to {actual}")
        elif actual < count:
            errors.append(f"{violation['message']}: dropped from {count} to "
                          f"{actual}; lower or delete the baseline row")

    for key, row in sorted(baselined.items()):
        if key not in violations:
            errors.append(f"baseline:{row['number']}: stale row, the mismatch no "
                          f"longer exists: {key[0]} -> {key[1]} {key[2]} "
                          f"(delete the row)")

    if errors:
        for message in errors:
            print(message)
        print(f"link-graph: {len(errors)} violation(s)")
        return 1
    module_count = len({module for module, role in targets.values()
                        if role != "ignore"})
    print(f"link-graph: ok ({len(targets)} target(s) in {module_count} module(s), "
          f"{len(baselined)} baseline row(s))")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--cmake", default="CMakeLists.txt")
    parser.add_argument("--targets", default=DEFAULT_TARGETS)
    parser.add_argument("--table", default=DEFAULT_TABLE)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE)
    parser.add_argument("--today", default=None)
    args = parser.parse_args()
    root = Path(args.root).resolve()

    def resolve(value: str) -> Path:
        path = Path(value)
        return path if path.is_absolute() else root / path

    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, resolve(args.cmake), resolve(args.targets),
               resolve(args.table), resolve(args.baseline), today)


if __name__ == "__main__":
    sys.exit(main())
