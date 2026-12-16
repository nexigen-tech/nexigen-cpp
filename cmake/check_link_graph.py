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

Ownership (change module-surface): every header under `include/nexigen/` must be
listed by exactly one target, either in a `FILE_SET HEADERS` or as an internal
source of that target. An include in an owned header is resolved against the
owning target's links (propagating for public file sets, any for internal
headers); a sibling target of the same module no longer satisfies it. Includes
from `src/`, `tools/`, `tests/` and `examples/` keep module granularity.

Usage:
  check_link_graph.py [--root DIR] [--cmake PATH] [--targets PATH]
                      [--table PATH] [--baseline PATH] [--today YYYY-MM-DD]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import json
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


FILE_SET_KEYWORDS = frozenset({"FILE_SET", "TYPE", "BASE_DIRS", "FILES", "BEFORE"})
SOURCE_KEYWORDS = frozenset({"PUBLIC", "PRIVATE", "INTERFACE", "SOURCES"})


def _resolve_source_path(token: str, cmake_dir: Path, root: Path) -> Path | None:
    """Resolve a `target_sources` entry; expressions are rejected in FILES."""
    if EXPRESSION.search(token):
        raise ParseError(
            f"FILE_SET FILES entry '{token}' is inside a variable or generator "
            f"expression; list the header literally")
    path = Path(token)
    if not path.is_absolute():
        path = cmake_dir / path
    resolved = path.resolve()
    try:
        resolved.relative_to(root)
    except ValueError:
        return None
    return resolved


def parse_file_sets(text: str, cmake_dir: Path, root: Path
                    ) -> dict[str, list[tuple[str, str, bool]]]:
    """Map repository-relative header -> [(target, file set, public)].

    `FILE_SET HEADERS` entries are collected with the scope of the
    `target_sources` call; a plain header listed outside a file set is an
    internal source of the target. Relative paths resolve against the directory
    that holds the CMake file, matching CMake.
    """
    owners: dict[str, list[tuple[str, str, bool]]] = {}
    for name, body, line in iter_commands(text):
        if name.lower() != "target_sources":
            continue
        tokens = tokenize(body)
        if not tokens:
            continue
        target = tokens[0]
        if not NEXIGEN_TARGET.fullmatch(target):
            continue
        scope = "PUBLIC"
        file_set: str | None = None
        index = 1
        while index < len(tokens):
            token = tokens[index]
            keyword = token.upper()
            if keyword in VISIBILITY_KEYWORDS:
                scope = keyword
                index += 1
                continue
            if keyword == "FILE_SET":
                index += 1
                file_set = tokens[index] if index < len(tokens) else ""
                index += 1
                continue
            if keyword == "FILES":
                index += 1
                while index < len(tokens):
                    entry = tokens[index]
                    if entry.upper() in FILE_SET_KEYWORDS or entry.upper() in SOURCE_KEYWORDS:
                        break
                    if entry.upper() in LINK_KEYWORDS:
                        index += 1
                        continue
                    resolved = _resolve_source_path(entry, cmake_dir, root)
                    if resolved is not None and resolved.suffix in layering.SOURCE_SUFFIXES:
                        try:
                            rel = resolved.relative_to(root).as_posix()
                        except ValueError:
                            rel = ""
                        if rel.startswith("include/nexigen/"):
                            owners.setdefault(rel, []).append(
                                (target, file_set or "HEADERS",
                                 scope != "PRIVATE"))
                    index += 1
                continue
            if keyword in FILE_SET_KEYWORDS or keyword in SOURCE_KEYWORDS:
                index += 1
                continue
            # A plain source entry (no FILE_SET): an internal header is owned
            # by its target but is not installed.
            if file_set is None:
                if EXPRESSION.search(token):
                    index += 1
                    continue
                resolved = _resolve_source_path(token, cmake_dir, root)
                if resolved is not None and resolved.suffix in layering.SOURCE_SUFFIXES:
                    rel = resolved.relative_to(root).as_posix()
                    if rel.startswith("include/nexigen/"):
                        owners.setdefault(rel, []).append((target, "internal", False))
            index += 1
    return owners


def collect_ownership(root: Path, cmake_files: list[Path],
                      targets: dict[str, tuple[str, str]]
                      ) -> tuple[dict[str, tuple[str, bool]], list[str]]:
    """Return header -> (owner target, public) and every ownership error."""
    claims: dict[str, list[tuple[str, str, bool]]] = {}
    errors: list[str] = []
    for path in cmake_files:
        text = path.read_text(encoding="utf-8")
        try:
            parsed = parse_file_sets(text, path.parent, root)
        except ParseError as error:
            errors.append(f"{path.name}: {error}")
            continue
        for rel, entries in parsed.items():
            claims.setdefault(rel, []).extend(entries)

    declared = any(entry[1] != "internal"
                   for entries in claims.values() for entry in entries)
    if not declared and not errors:
        # A legacy or synthetic tree without FILE_SET HEADERS: ownership is
        # not declared, so the gate keeps module granularity.
        return {}, []

    owner: dict[str, tuple[str, bool, str]] = {}
    for path in sorted((root / "include" / "nexigen").rglob("*")):
        if not path.is_file() or path.suffix not in layering.SOURCE_SUFFIXES:
            continue
        rel = path.relative_to(root).as_posix()
        entries = claims.get(rel, [])
        targets_for_header = {entry[0] for entry in entries}
        if not entries:
            errors.append(f"ownership: {rel}: not owned by any target")
            continue
        if len(targets_for_header) > 1:
            errors.append(
                f"ownership: {rel}: owned twice by "
                f"{' and '.join(sorted(targets_for_header))}")
            continue
        target, file_set, public = entries[0]
        module = layering.module_of(Path(rel))
        if target not in targets:
            errors.append(
                f"ownership: {rel}: owner '{target}' has no row in "
                f"{DEFAULT_TARGETS}")
            continue
        target_module = targets[target][0]
        if module is not None and target_module != module:
            errors.append(
                f"ownership: {rel}: header module '{module}' is owned by "
                f"target '{target}' of module '{target_module}'")
            continue
        owner[rel] = (target, public, file_set)

    # Any claim for a path that no longer exists is stale and must be removed.
    for rel in sorted(set(claims) - set(owner)):
        if not (root / rel).is_file():
            errors.append(f"ownership: {rel}: claimed by "
                          f"{' and '.join(sorted({e[0] for e in claims[rel]}))} "
                          f"but the header does not exist")
    return owner, errors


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


def scan_includes(root: Path, ranks: dict[str, int],
                  owner_by_header: dict[str, tuple[str, bool]] | None = None):
    """Count cross-module includes per linking module, split by kind.

    Header includes also carry (owner target, public, count) so the gate can
    resolve them against the owning target instead of the whole module.
    Same-module header includes are collected separately with both owning
    targets so a sibling target cannot satisfy an include unless it is linked.
    """
    hdr: dict[str, dict[str, int]] = {}
    src: dict[str, dict[str, int]] = {}
    header_includes: list[tuple[str | None, str, str, bool, int]] = []
    same_module_includes: list[tuple[str, str, str, bool, int]] = []
    ownership = owner_by_header or {}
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
            owner = ownership.get(rel.as_posix()) if directory == "include" else None
            per_dependency: dict[str, int] = {}
            same_module_counts: dict[str, int] = {}
            text = path.read_text(encoding="utf-8", errors="ignore")
            for line in text.splitlines():
                match = layering.INCLUDE.match(line)
                if not match:
                    continue
                module_match = layering.NEXIGEN.match(match.group(1))
                if not module_match:
                    continue
                target_module = module_match.group(1)
                if target_module not in ranks:
                    continue
                if target_module == own:
                    if owner is not None:
                        dep_rel = "include/" + match.group(1)
                        dep_owner = ownership.get(dep_rel)
                        if dep_owner is not None and dep_owner[0] != owner[0]:
                            same_module_counts[dep_owner[0]] = (
                                same_module_counts.get(dep_owner[0], 0) + 1)
                    continue
                counts.setdefault(own, {})
                counts[own][target_module] = counts[own].get(target_module, 0) + 1
                per_dependency[target_module] = per_dependency.get(target_module, 0) + 1
            if directory == "include":
                for target_module, count in sorted(per_dependency.items()):
                    header_includes.append(
                        (owner[0] if owner is not None else None, own,
                         target_module, owner[1] if owner is not None else True,
                         count))
                if owner is not None:
                    for dep_target, count in sorted(same_module_counts.items()):
                        same_module_includes.append(
                            (owner[0], own, dep_target, owner[1], count))
    return hdr, src, header_includes, same_module_includes


def _target_allowed(dep: str, module: str, current: str,
                    targets_by_module: dict[str, list[str]],
                    primary_of: dict[str, str],
                    target_module: dict[str, str]) -> bool:
    """Whether traversal may enter `dep` from `current`.

    Traversal follows declared links from the module's own targets, from any
    foreign primary target, and across same-module target edges (the umbrella
    -> sub-area chain). A foreign secondary target is never entered through
    its own links unless it is part of the starting module.
    """
    if dep in targets_by_module.get(module, ()) or dep in primary_of.values():
        return True
    return target_module.get(dep) == target_module.get(current)


def reachable_from_target(target: str, module: str,
                          edges: dict[str, dict[str, set[str]]],
                          target_module: dict[str, str],
                          propagate_only: bool,
                          targets_by_module: dict[str, list[str]] | None = None,
                          primary_of: dict[str, str] | None = None
                          ) -> tuple[set[str], set[str]]:
    """Return (reachable modules, reachable targets) from one owning target."""
    targets_by_module = targets_by_module or {}
    primary_of = primary_of or {}
    seen = {target}
    stack = [target]
    reached_modules: set[str] = set()
    while stack:
        current = stack.pop()
        for dependency, visibilities in edges.get(current, {}).items():
            if propagate_only and not (visibilities & PROPAGATING):
                continue
            dependency_module = target_module.get(dependency)
            if dependency_module is None:
                continue
            if dependency_module != module:
                reached_modules.add(dependency_module)
            if _target_allowed(dependency, module, current, targets_by_module,
                               primary_of, target_module) and dependency not in seen:
                seen.add(dependency)
                stack.append(dependency)
    return reached_modules, seen


def reachable_modules(module: str, edges: dict[str, dict[str, set[str]]],
                      targets_by_module: dict[str, list[str]],
                      primary_of: dict[str, str],
                      target_module: dict[str, str],
                      propagate_only: bool) -> set[str]:
    """Modules reachable from every target of `module` under the D3 rule."""
    own_targets = set(targets_by_module.get(module, ()))
    seen = set(own_targets)
    stack = sorted(seen)
    reached: set[str] = set()
    while stack:
        current = stack.pop()
        for dependency, visibilities in edges.get(current, {}).items():
            if propagate_only and not (visibilities & PROPAGATING):
                continue
            dependency_module = target_module.get(dependency)
            if dependency_module is None:
                continue
            if dependency_module != module:
                reached.add(dependency_module)
            if (_target_allowed(dependency, module, current, targets_by_module,
                                primary_of, target_module)
                    and dependency not in seen):
                seen.add(dependency)
                stack.append(dependency)
    return reached


def collect_violations(ranks: dict[str, int],
                       targets: dict[str, tuple[str, str]],
                       edges: dict[str, dict[str, set[str]]],
                       hdr: dict[str, dict[str, int]],
                       src: dict[str, dict[str, int]],
                       header_includes: list[tuple[str | None, str, str, bool, int]]
                       | None = None,
                       same_module_includes: list[tuple[str, str, str, bool, int]]
                       | None = None):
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

    if header_includes is None:
        header_includes = []
    # Header includes are resolved against their owning target when ownership
    # is declared; only a legacy tree without file sets falls back to module
    # granularity.
    for owner, module, dependency, public, count in header_includes:
        if owner is None:
            propagating = reachable_modules(module, edges, targets_by_module,
                                            primary_of, target_module, True)
            if dependency in propagating:
                continue
            key = (module, dependency, INCLUDE_WITHOUT_LINK, "hdr")
            violations.setdefault(key, {"count": 0, "message": (
                f"{module} -> {dependency}: include without link "
                f"(hdr, {count} line(s))")})
            violations[key]["count"] += count
            continue
        propagating, _targets = reachable_from_target(
            owner, module, edges, target_module, True,
            targets_by_module, primary_of) \
            if public else reachable_from_target(
                owner, module, edges, target_module, False,
                targets_by_module, primary_of)
        if dependency in propagating:
            continue
        key = (module, dependency, INCLUDE_WITHOUT_LINK, "hdr")
        violations.setdefault(key, {"count": 0, "message": (
            f"{module} -> {dependency}: include without link "
            f"(hdr, {count} line(s); owner {owner})")})
        violations[key]["count"] += count

    for owner, module, dependency_owner, public, count in (same_module_includes or []):
        _modules, targets_reached = reachable_from_target(
            owner, module, edges, target_module, public,
            targets_by_module, primary_of)
        if dependency_owner in targets_reached:
            continue
        key = (module, dependency_owner, INCLUDE_WITHOUT_LINK, "hdr")
        violations.setdefault(key, {"count": 0, "message": (
            f"{owner} -> {dependency_owner} (same module {module}): "
            f"include without link (hdr, {count} line(s); owner {owner})")})
        violations[key]["count"] += count

    # Same-module target links must be acyclic (sub-area ownership chain).
    same_edges: dict[str, list[str]] = {}
    for target, dependencies in edges.items():
        module = target_module.get(target)
        if module is None:
            continue
        for dependency in dependencies:
            if target_module.get(dependency) == module:
                same_edges.setdefault(target, []).append(dependency)
    visiting: set[str] = set()
    visited: set[str] = set()
    cycle: list[str] = []

    def _visit(node: str, path: list[str]) -> bool:
        if node in visiting:
            cycle[:] = path[path.index(node):] + [node]
            return True
        if node in visited:
            return False
        visiting.add(node)
        path.append(node)
        for nxt in sorted(same_edges.get(node, ())):
            if _visit(nxt, path):
                return True
        path.pop()
        visiting.remove(node)
        visited.add(node)
        return False

    for node in sorted(same_edges):
        if _visit(node, []):
            key = (target_module.get(cycle[0], ""), cycle[0], "target-cycle", "-")
            violations[key] = {
                "count": 1,
                "message": (f"same-module target cycle: {' -> '.join(cycle)}"),
            }
            break

    for module in sorted(ranks):
        any_link = reachable_modules(module, edges, targets_by_module,
                                     primary_of, target_module, False)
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


def write_ownership_json(path: Path, owner: dict[str, tuple[str, bool, str]],
                        targets: dict[str, tuple[str, str]]) -> None:
    """Emit the ownership map consumed by install-public-surface and readers."""
    records = []
    for header in sorted(owner):
        target, public, file_set = owner[header]
        module = layering.module_of(Path(header))
        records.append({
            "header": header,
            "target": target,
            "file_set": file_set,
            "module": module,
            "owner_module": targets.get(target, ("", ""))[0],
            "public": public,
        })
    document = {"headers": records,
                "count": len(records),
                "public": sum(1 for record in records if record["public"]),
                "internal": sum(1 for record in records if not record["public"])}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(document, indent=2, sort_keys=True) + "\n",
                    encoding="utf-8")


def run(root: Path, cmake_path: Path, targets_path: Path, table_path: Path,
        baseline_path: Path, today: _dt.date,
        ownership_json: Path | None = None) -> int:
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

    cmake_files: list[Path] = []
    if cmake_path.is_file():
        cmake_files.append(cmake_path)
    src_root = root / "src"
    if src_root.is_dir():
        cmake_files.extend(sorted(src_root.rglob("CMakeLists.txt")))
    ownership_file = root / "header-ownership.cmake"
    if ownership_file.is_file():
        cmake_files.append(ownership_file)
    cmake_files = list(dict.fromkeys(cmake_files))
    if not cmake_files:
        errors.append(f"link-graph: {cmake_path} not found")

    edges: dict[str, dict[str, set[str]]] = {}
    declared: list[str] = []
    try:
        for path in cmake_files:
            text = path.read_text(encoding="utf-8")
            for target, dependencies in parse_links(text).items():
                merged = edges.setdefault(target, {})
                for dependency, visibilities in dependencies.items():
                    merged.setdefault(dependency, set()).update(visibilities)
            declared.extend(declared_targets(text))
    except ParseError as error:
        print(str(error))
        print("link-graph: 1 parse error(s)")
        return 1

    errors.extend(_check_tables(ranks, targets, declared))
    owner, ownership_errors = collect_ownership(root, cmake_files, targets)
    errors.extend(ownership_errors)
    if ownership_json is not None and not ownership_errors:
        write_ownership_json(ownership_json, owner, targets)
    hdr, src, header_includes, same_module_includes = scan_includes(root, ranks, owner)
    violations = collect_violations(ranks, targets, edges, hdr, src,
                                    header_includes, same_module_includes)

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
    parser.add_argument("--json", default=None,
                        help="write the header ownership map to this file")
    args = parser.parse_args()
    root = Path(args.root).resolve()

    def resolve(value: str) -> Path:
        path = Path(value)
        return path if path.is_absolute() else root / path

    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, resolve(args.cmake), resolve(args.targets),
               resolve(args.table), resolve(args.baseline), today,
               resolve(args.json) if args.json else None)


if __name__ == "__main__":
    sys.exit(main())
