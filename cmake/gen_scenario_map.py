#!/usr/bin/env python3
"""Generate the scenario-to-test map and enforce its ratchet.

Annotations use the form

```
// @scenario core/result#Success is representable
```

in a test source under `tests/` or a tool-local `tools/*/tests/` directory
(C++ `//`, shell or Python `#` comment), or in a CMake-indexed tool-local test
source outside those roots (`tools/` path listed as an `add_executable` source
or resolved through an `add_test` command path to a registered CTest owner;
non-test and unregistered tool sources are never scanned). The capability must
exist as `openspec/specs/<capability>/spec.md` and the scenario must be one of
its `Scenario:` headings. Every annotation source resolves statically to
exactly one registered CTest owner (through a build-free CMake index) or one
validated `ci:<id>` evidence identifier from `quality/ci-evidence.tsv`;
unresolved, ambiguous, duplicate and unlisted bindings fail the gate. The
script writes `quality/scenario-map.tsv` and prints the bound share.

With `--check` it reads the committed map without rewriting it, failing on
drift. It validates `quality/traceability-risk.tsv` (one risk tier and
shrink-only floor per capability), reports global, module, tier and
per-capability shares, enforces per-capability floors, and reads every
`traceability.scenario` row from `quality/ratchet.tsv`: scopes are the global
scope `-`, known modules, or the tier scopes `tier:critical`, `tier:standard`
and `tier:low`. General ratchet rules apply (`target >= floor`; a target above
the floor needs an ISO target date, and an expired date fails when measured is
below target). `tier:critical` must record floor 100 % and target 100 % dated `2027-12-31`,
and every critical capability must be fully bound at floor 100 % immediately
(an unbound critical scenario or critical floor below 100 fails closed without
waiting for the target date; the dated diagnostics are retained).
`tier:standard` may target below 100 % while partial, and may record target
100 % only when the standard tier is genuinely closed (every standard
capability has `bound == total` and risk floor `100.0`, measured share
`100.00 %`, and the ratchet row has floor `100.0`). An incomplete
`tier:standard` and `tier:low` must still target below 100 %. A validated floor
below the truncated measured share (`(bound * 10000 // total) / 100.0`) fails
`--check` naming the scope or capability, floor and truncated share.
`--update-floors` raises every floor to the truncated measured share without
lowering or writing on validation errors (floor-only rows get
`target = floor`, so a closed standard tier records floor/target `100.0` with
date `-`; `tier:critical` keeps its target/date; stale critical floors are
raised to 100 % only when measured is 100 %, and an unbound critical capability
refuses the update; ADR/reason columns are preserved). `--today YYYY-MM-DD`
overrides the clock for deterministic target-expiry checks.

Usage:
  gen_scenario_map.py [--root DIR] [--output PATH] [--check]
                      [--update-floors] [--today YYYY-MM-DD] [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import os
import posixpath
import re
import shlex
import sys
import tempfile
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_evidence  # noqa: E402

DEFAULT_OUTPUT = "quality/scenario-map.tsv"
RATCHET = "quality/ratchet.tsv"
TRACEABILITY = "quality/traceability.tsv"
RISK = "quality/traceability-risk.tsv"
RISK_HEADER = "# capability\ttier\tfloor\treason"
TIERS = ("critical", "standard", "low")
FIXTURE_TODAY = _dt.date(2026, 12, 22)
SPEC_ROOT = "openspec/specs"
SCENARIO = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION = re.compile(r"@scenario\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*)#(.+?)\s*$")
SOURCE_SUFFIXES = (".cpp", ".hpp", ".sh", ".py")
SOURCE_LIKE_SUFFIXES = {
    ".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp",
    ".py", ".sh",
}
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)
MAP_HEADER = "# capability\tscenario\ttest\tsource\tline"
STALE_FLOOR_ERROR = re.compile(
    r"^scenario: (?:scope|capability) \S+ floor \d+(?:\.\d+)?% is stale; "
    r"raise to truncated measured share \d+(?:\.\d+)?% \(\d+/\d+\)$")


def scenarios(root: Path) -> dict[str, list[str]]:
    found: dict[str, list[str]] = {}
    base = root / SPEC_ROOT
    if not base.is_dir():
        return found
    for path in base.rglob("spec.md"):
        capability = path.parent.relative_to(base).as_posix()
        names: list[str] = []
        for line in path.read_text(encoding="utf-8").splitlines():
            match = SCENARIO.match(line.strip())
            if match is not None:
                names.append(match.group(1))
        found[capability] = names
    return found


def active_change_scenarios(root: Path) -> dict[str, set[str]]:
    """Scenario headings declared in active change delta specs.

    Annotations for a scenario that is about to merge with the active change
    are provisionally valid, but they are not counted in the bound share or
    written to quality/scenario-map.tsv until the change is archived and the
    spec delta merges into openspec/specs.
    """
    found: dict[str, set[str]] = {}
    base = root / "openspec" / "changes"
    if not base.is_dir():
        return found
    for path in sorted(base.glob("*/specs/**/spec.md")):
        parts = path.relative_to(base).parts
        if len(parts) < 4 or parts[1] != "specs":
            continue
        capability = "/".join(parts[2:-1])
        names = found.setdefault(capability, set())
        for line in path.read_text(encoding="utf-8").splitlines():
            match = SCENARIO.match(line.strip())
            if match is not None:
                names.add(match.group(1))
    return found


def annotation_roots(root: Path) -> list[Path]:
    roots: list[Path] = []
    tests = root / "tests"
    if tests.is_dir():
        roots.append(tests)
    tools = root / "tools"
    if tools.is_dir():
        roots.extend(sorted(path / "tests" for path in tools.iterdir()
                            if path.is_dir() and (path / "tests").is_dir()))
    return roots


def tool_local_annotation_sources(root: Path, index: "CMakeIndex") -> list[Path]:
    """Tool-local test sources outside the fixed annotation roots.

    Only files referenced from a registered CTest owner through
    `CMakeIndex.source_tests` (`add_executable` sources of a test command) or
    `CMakeIndex.path_tests` (`add_test` command paths) are candidates. Sources
    that resolve to no owner (production-only or unregistered tool files) are
    not scanned; sources with multiple owners are scanned so the ambiguous
    owner error stays fail-closed.
    """
    existing = [base.resolve() for base in annotation_roots(root)]
    candidates = set(index.source_tests) | set(index.path_tests)
    found: list[Path] = []
    for relative in sorted(candidates):
        if not relative.startswith("tools/"):
            continue
        path = (root / relative).resolve()
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        if any(path == base or base in path.parents for base in existing):
            continue
        found.append(path)
    return found


REGISTERED_EXTRA_ROOTS = ("cmake/", "scripts/")


def registered_command_annotation_sources(root: Path,
                                          index: "CMakeIndex") -> list[Path]:
    """Registered gate selftests and benchmark test sources outside the fixed roots.

    CTest commands directly run gate scripts under `cmake/` and `scripts/`
    (`--self-test`), and the benchmark test executables own their test sources
    under `benchmarks/**/tests/`. Those files are scanned only when a
    registered CTest owner references them through `CMakeIndex.path_tests` or
    `CMakeIndex.source_tests`. The scanner itself is skipped because its
    self-test embeds literal annotation-shaped fixture strings.
    """
    existing = [base.resolve() for base in annotation_roots(root)]
    candidates = set(index.source_tests) | set(index.path_tests)
    found: list[Path] = []
    for relative in sorted(candidates):
        if relative == "cmake/gen_scenario_map.py":
            continue
        if not (relative.startswith(REGISTERED_EXTRA_ROOTS) or
                (relative.startswith("benchmarks/") and "/tests/" in relative)):
            continue
        path = (root / relative).resolve()
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        if any(path == base or base in path.parents for base in existing):
            continue
        found.append(path)
    return found


def annotations(root: Path,
                index: "CMakeIndex | None" = None) -> list[tuple[str, str, str, int]]:
    if index is None:
        index = CMakeIndex.build(root)
    root_resolved = root.resolve()
    sources: list[Path] = []
    for test_root in annotation_roots(root):
        for path in sorted(test_root.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            sources.append(path.resolve())
    sources.extend(tool_local_annotation_sources(root, index))
    sources.extend(registered_command_annotation_sources(root, index))
    found: list[tuple[str, str, str, int]] = []
    for path in sources:
        for number, line in enumerate(
                path.read_text(encoding="utf-8", errors="ignore").splitlines(), start=1):
            match = ANNOTATION.search(line)
            if match is not None:
                found.append((match.group(1), match.group(2),
                              path.relative_to(root_resolved).as_posix(), number))
    return found


def _bracket_close(text: str, index: int) -> str | None:
    if index >= len(text) or text[index] != "[":
        return None
    cursor = index + 1
    while cursor < len(text) and text[cursor] == "=":
        cursor += 1
    if cursor < len(text) and text[cursor] == "[":
        return "]" + "=" * (cursor - index - 1) + "]"
    return None


def _skip_until(text: str, index: int, marker: str) -> int:
    found = text.find(marker, index)
    return len(text) if found < 0 else found + len(marker)


def _scan_call(text: str, start: int) -> tuple[str, int]:
    """Read a CMake command argument list starting after its opening paren."""
    buffer: list[str] = []
    depth = 1
    index = start
    while index < len(text) and depth > 0:
        char = text[index]
        if char == "#":
            end_marker = _bracket_close(text, index + 1)
            if end_marker is not None:
                index = _skip_until(text, index + 2, end_marker)
            else:
                newline = text.find("\n", index)
                index = len(text) if newline < 0 else newline
            buffer.append(" ")
            continue
        if char == '"':
            buffer.append(char)
            index += 1
            while index < len(text):
                current = text[index]
                buffer.append(current)
                index += 1
                if current == "\\" and index < len(text):
                    buffer.append(text[index])
                    index += 1
                    continue
                if current == '"':
                    break
            continue
        end_marker = _bracket_close(text, index)
        if end_marker is not None:
            end = _skip_until(text, index + 2, end_marker)
            buffer.append(text[index:end])
            index = end
            continue
        if char == "(":
            depth += 1
            buffer.append(char)
        elif char == ")":
            depth -= 1
            if depth > 0:
                buffer.append(char)
        else:
            buffer.append(char)
        index += 1
    return "".join(buffer), index


def _tokenize_cmake_args(text: str) -> list[str]:
    args: list[str] = []
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        if char in " \t\r\n":
            index += 1
            continue
        if char == "#":
            end_marker = _bracket_close(text, index + 1)
            if end_marker is not None:
                index = _skip_until(text, index + 2, end_marker)
            else:
                newline = text.find("\n", index)
                index = length if newline < 0 else newline + 1
            continue
        end_marker = _bracket_close(text, index)
        if end_marker is not None:
            end = _skip_until(text, index + 2, end_marker)
            args.append(text[index + (len(end_marker) - 2):end - len(end_marker)])
            index = end
            continue
        if char == '"':
            value: list[str] = []
            index += 1
            while index < length:
                current = text[index]
                if current == "\\" and index + 1 < length:
                    following = text[index + 1]
                    if following == '"':
                        value.append('"')
                    elif following == "\\":
                        value.append("\\")
                    elif following == "n":
                        value.append("\n")
                    elif following == "t":
                        value.append("\t")
                    else:
                        value.append(current + following)
                    index += 2
                    continue
                if current == '"':
                    index += 1
                    break
                value.append(current)
                index += 1
            args.append("".join(value))
            continue
        start = index
        while index < length and text[index] not in " \t\r\n()":
            if text[index] == "#":
                break
            index += 1
        if index > start:
            args.append(text[start:index])
        else:
            index += 1
    return args


def iter_cmake_commands(text: str):
    """Yield `(command_name, args, line)` for each CMake command invocation."""
    index = 0
    length = len(text)
    line = 1
    while index < length:
        char = text[index]
        if char == "\n":
            line += 1
            index += 1
            continue
        if char == "#":
            end_marker = _bracket_close(text, index + 1)
            if end_marker is not None:
                end = _skip_until(text, index + 2, end_marker)
                line += text[index:end].count("\n")
                index = end
            else:
                newline = text.find("\n", index)
                index = length if newline < 0 else newline
            continue
        if char.isalpha() or char == "_":
            start = index
            start_line = line
            while index < length and (text[index].isalnum() or text[index] == "_"):
                index += 1
            name = text[start:index]
            probe = index
            while probe < length and text[probe] in " \t\r\n":
                probe += 1
            if probe < length and text[probe] == "(":
                line += text[index:probe].count("\n")
                content, end = _scan_call(text, probe + 1)
                line += text[probe:end].count("\n")
                yield name, _tokenize_cmake_args(content), start_line
                index = end
                continue
            continue
        index += 1


def _expand_vars(value: str, root: Path, current_dir: Path) -> str:
    replacements = {
        "CMAKE_CURRENT_SOURCE_DIR": current_dir.as_posix(),
        "CMAKE_CURRENT_LIST_DIR": current_dir.as_posix(),
        "PROJECT_SOURCE_DIR": root.as_posix(),
        "CMAKE_SOURCE_DIR": root.as_posix(),
    }

    def replace(match: re.Match[str]) -> str:
        return replacements.get(match.group(1), match.group(0))

    return re.sub(r"\$\{([A-Za-z0-9_]+)\}", replace, value)


def _resolve_path(token: str, root: Path, base_dir: Path,
                  require_exists: bool) -> str | None:
    token = token.strip()
    if not token or token.startswith("-") or "${" in token or "$<" in token:
        return None
    if token.startswith("$"):
        return None
    if token.startswith("./"):
        token = token[2:]
    path = Path(token)
    if not path.is_absolute():
        path = base_dir / path
    try:
        resolved = path.resolve()
        relative = resolved.relative_to(root.resolve()).as_posix()
    except (OSError, ValueError):
        return None
    if require_exists and not resolved.is_file():
        return None
    return relative


def _shell_tokens(text: str) -> list[str]:
    try:
        lexer = shlex.shlex(text, posix=True, punctuation_chars=";&|()")
        lexer.whitespace_split = True
        lexer.commenters = "#"
        return list(lexer)
    except ValueError:
        return text.replace('"', " ").replace("'", " ").split()


def cmake_files(root: Path) -> list[Path]:
    files: list[Path] = []
    for relative in ("tests/CMakeLists.txt", "tools/CMakeLists.txt"):
        path = root / relative
        if path.is_file():
            files.append(path)
    tools = root / "tools"
    if tools.is_dir():
        files.extend(sorted(path for path in tools.glob("*/CMakeLists.txt") if path.is_file()))
    benchmarks = root / "benchmarks"
    if benchmarks.is_dir():
        files.extend(sorted(benchmarks.rglob("CMakeLists.txt")))
    unique: list[Path] = []
    seen: set[Path] = set()
    for path in files:
        resolved = path.resolve()
        if resolved not in seen:
            seen.add(resolved)
            unique.append(resolved)
    return unique


class CMakeIndex:
    """Build-free index of `add_executable` sources and `add_test` commands."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.target_sources: dict[str, set[str]] = {}
        self.test_commands: dict[str, list[tuple[list[str], Path]]] = {}
        self.target_tests: dict[str, set[str]] = {}
        self.path_tests: dict[str, set[str]] = {}
        self.source_tests: dict[str, set[str]] = {}
        self._closure_cache: dict[str, set[str]] = {}
        self._header_cache: dict[str, set[str]] = {}

    @classmethod
    def build(cls, root: Path) -> "CMakeIndex":
        index = cls(root)
        for cmake_path in cmake_files(root):
            current_dir = cmake_path.parent.resolve()
            text = cmake_path.read_text(encoding="utf-8")
            for name, args, _line in iter_cmake_commands(text):
                if name == "add_executable":
                    index._add_executable(args, current_dir)
                elif name == "add_test":
                    index._add_test(args, current_dir)
        index._finalize()
        return index

    def _add_executable(self, args: list[str], current_dir: Path) -> None:
        if not args:
            return
        target = _expand_vars(args[0], self.root, current_dir)
        if "${" in target or "$<" in target:
            return
        for raw in args[1:]:
            if raw in ("EXCLUDE_FROM_ALL", "WIN32", "MACOSX_BUNDLE", "IMPORTED", "GLOBAL"):
                continue
            expanded = _expand_vars(raw, self.root, current_dir)
            if any(char in expanded for char in "${$<"):
                continue
            if Path(expanded).suffix.lower() not in SOURCE_LIKE_SUFFIXES:
                continue
            relative = _resolve_path(expanded, self.root, current_dir, require_exists=False)
            if relative is not None:
                self.target_sources.setdefault(target, set()).add(relative)

    def _add_test(self, args: list[str], current_dir: Path) -> None:
        if "NAME" not in args or "COMMAND" not in args:
            return
        name_index = args.index("NAME")
        command_index = args.index("COMMAND")
        if name_index + 1 >= len(args) or command_index < name_index:
            return
        name = _expand_vars(args[name_index + 1], self.root, current_dir)
        if "${" in name or "$<" in name:
            return
        command_args: list[str] = []
        for raw in args[command_index + 1:]:
            if raw in ("WORKING_DIRECTORY", "CONFIGURATIONS", "COMMAND_EXPAND_LISTS"):
                break
            command_args.append(_expand_vars(raw, self.root, current_dir))
        self.test_commands.setdefault(name, []).append((command_args, current_dir))

    def _finalize(self) -> None:
        for test_name, definitions in self.test_commands.items():
            for command, base_dir in definitions:
                if command:
                    first = command[0]
                    if first in self.target_sources:
                        self.target_tests.setdefault(first, set()).add(test_name)
                for argument in command:
                    for token in _shell_tokens(argument):
                        relative = _resolve_path(token, self.root, base_dir, require_exists=True)
                        if relative is None and base_dir != self.root:
                            relative = _resolve_path(token, self.root, self.root, require_exists=True)
                        if relative is not None:
                            self.path_tests.setdefault(relative, set()).add(test_name)
        for target, sources in self.target_sources.items():
            tests = self.target_tests.get(target)
            if not tests:
                continue
            for source in sources:
                self.source_tests.setdefault(source, set()).update(tests)

    def _include_closure(self, source: str) -> set[str]:
        cached = self._closure_cache.get(source)
        if cached is not None:
            return cached
        visited: set[str] = set()
        stack = [source]
        while stack:
            relative = stack.pop()
            if relative in visited:
                continue
            visited.add(relative)
            path = self.root / relative
            if not path.is_file():
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
            for include in INCLUDE.findall(text):
                candidate = posixpath.normpath(
                    posixpath.join(posixpath.dirname(relative), include))
                if candidate == ".." or candidate.startswith("../") or candidate.startswith("/"):
                    continue
                if (self.root / candidate).is_file():
                    stack.append(candidate)
        self._closure_cache[source] = visited
        return visited

    def _header_candidates(self, header: str) -> set[str]:
        cached = self._header_cache.get(header)
        if cached is not None:
            return cached
        owners: set[str] = set()
        for target, sources in self.target_sources.items():
            tests = self.target_tests.get(target)
            if not tests:
                continue
            for source in sources:
                if header in self._include_closure(source):
                    owners.update(tests)
                    break
        self._header_cache[header] = owners
        return owners

    def resolve_owner(self, source: str, ci_map: dict[str, set[str]]) -> set[str]:
        candidates = set(self.source_tests.get(source, set()))
        candidates.update(self.path_tests.get(source, set()))
        if source.endswith(".hpp"):
            candidates.update(self._header_candidates(source))
        for identifier, paths in ci_map.items():
            if source in paths:
                candidates.add(f"ci:{identifier}")
        return candidates


def load_traceability(root: Path) -> dict[str, set[str]]:
    path = root / TRACEABILITY
    rows: dict[str, set[str]] = {}
    if not path.is_file():
        return rows
    for raw in path.read_text(encoding="utf-8").splitlines():
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) < 2:
            continue
        capability = cells[0].strip()
        rows[capability] = {item.strip() for item in cells[1].split(",") if item.strip()}
    return rows


def build(root: Path) -> tuple[list[tuple[str, str, str, str, int]], list[str], float]:
    known = scenarios(root)
    provisional = active_change_scenarios(root)
    valid_names: dict[str, set[str]] = {
        capability: set(names) for capability, names in known.items()
    }
    for capability, names in provisional.items():
        valid_names.setdefault(capability, set()).update(names)
    total = sum(len(names) for names in known.values())
    rows: list[tuple[str, str, str, str, int]] = []
    errors: list[str] = []
    for capability, names in known.items():
        for scenario, count in Counter(names).items():
            if count > 1:
                errors.append(
                    f"scenario: duplicate scenario heading {capability}#{scenario} "
                    f"({count} occurrences)")
    index = CMakeIndex.build(root)
    ci_map, ci_errors = ci_evidence.load_registry(root)
    errors.extend(ci_errors)
    traceability = load_traceability(root)
    seen: dict[tuple[str, str], tuple[str, int]] = {}
    for capability, scenario, source, line in annotations(root, index):
        if capability not in valid_names:
            errors.append(f"scenario:{source}:{line}: unknown capability {capability}")
            continue
        if scenario not in valid_names[capability]:
            errors.append(f"scenario:{source}:{line}: unknown scenario "
                          f"{capability}#{scenario}")
            continue
        key = (capability, scenario)
        if key in seen:
            first_source, first_line = seen[key]
            errors.append(
                f"scenario: duplicate annotation {capability}#{scenario} at "
                f"{first_source}:{first_line} and {source}:{line}")
            continue
        seen[key] = (source, line)
        owners = index.resolve_owner(source, ci_map)
        if not owners:
            errors.append(
                f"scenario:{source}:{line}: unresolved annotation source {source}:{line} for "
                f"{capability}#{scenario}: no registered CTest or validated ci: evidence owns it")
            continue
        if len(owners) > 1:
            candidate_list = ", ".join(sorted(owners))
            errors.append(
                f"scenario:{source}:{line}: ambiguous annotation owner for {capability}#{scenario} "
                f"at {source}: {candidate_list}")
            continue
        owner = next(iter(owners))
        if capability not in known or scenario not in known[capability]:
            # Declared by an active change delta: valid annotation, owner
            # resolved, but not counted or row-checked until archive.
            continue
        if owner not in traceability.get(capability, set()):
            errors.append(
                f"scenario:{source}:{line}: capability {capability} omits owner "
                f"{owner} for scenario {scenario}")
        rows.append((capability, scenario, owner, source, line))
    share = 100.0 * len(rows) / total if total else 0.0
    return rows, errors, share


def load_risk(root: Path,
              known: dict[str, list[str]]) -> tuple[dict[str, tuple[str, float]], list[str]]:
    """Load and validate the per-capability risk registry."""
    rows: dict[str, tuple[str, float]] = {}
    errors: list[str] = []
    declared: set[str] = set()
    path = root / RISK
    if not path.is_file():
        return rows, [f"scenario: risk registry missing: {RISK}"]
    lines = path.read_text(encoding="utf-8").splitlines()
    if not lines or lines[0] != RISK_HEADER:
        return rows, [
            f"scenario: risk registry header must be {RISK_HEADER!r} at {RISK}:1"]
    for number, raw in enumerate(lines[1:], start=2):
        if raw.strip() == "" or raw.startswith("#"):
            continue
        if raw != raw.strip():
            errors.append(
                f"scenario: risk row at {RISK}:{number} has surrounding whitespace")
            continue
        cells = raw.split("\t")
        if len(cells) not in (4, 5):
            errors.append(
                f"scenario: risk row at {RISK}:{number} expected 4 or 5 "
                f"tab-separated fields, got {len(cells)}")
            continue
        capability, tier, floor_text, reason = cells[:4]
        adr = cells[4] if len(cells) == 5 else "-"
        if any(cell != cell.strip() for cell in cells):
            errors.append(
                f"scenario: risk row at {RISK}:{number} has surrounding whitespace")
            continue
        if not capability:
            errors.append(f"scenario: risk row at {RISK}:{number} has empty capability")
            continue
        if adr != "-" and not re.fullmatch(r"[0-9]{4}-[a-z0-9][a-z0-9-]*\.md", adr):
            errors.append(
                f"scenario: risk row for capability {capability} at {RISK}:{number}: "
                f"malformed ADR file name {adr!r}")
        declared.add(capability)
        if tier not in TIERS:
            errors.append(
                f"scenario: risk row for capability {capability} at {RISK}:{number}: "
                f"unknown tier {tier!r}")
        if not re.fullmatch(r"\d+(?:\.\d+)?", floor_text):
            errors.append(
                f"scenario: risk row for capability {capability} at {RISK}:{number}: "
                f"malformed floor {floor_text!r}")
            floor: float | None = None
        else:
            parsed = float(floor_text)
            if not (0.0 <= parsed <= 100.0):
                errors.append(
                    f"scenario: risk row for capability {capability} at "
                    f"{RISK}:{number}: floor {parsed:.2f}% is outside [0, 100]")
                floor = None
            else:
                floor = parsed
        if not reason.strip():
            errors.append(
                f"scenario: risk row for capability {capability} at {RISK}:{number}: "
                "missing reason")
            reason = ""
        if capability in rows:
            errors.append(
                f"scenario: duplicate risk row for capability {capability} at "
                f"{RISK}:{number}")
            continue
        if capability not in known:
            errors.append(
                f"scenario: stale risk row for capability {capability} at "
                f"{RISK}:{number}")
            continue
        if tier in TIERS and floor is not None and reason.strip():
            rows[capability] = (tier, floor)
    for capability in sorted(known):
        if capability not in declared:
            errors.append(f"scenario: missing risk tier row for capability {capability}")
    return rows, errors


def capability_shares(known: dict[str, list[str]],
                      rows: list[tuple[str, str, str, str, int]]
                      ) -> dict[str, tuple[int, int, float]]:
    """Return capability -> (bound, total, share)."""
    totals = {capability: len(names) for capability, names in known.items()}
    bounds: Counter[str] = Counter(capability for capability, *_ in rows)
    return {
        capability: (bounds.get(capability, 0), total,
                      100.0 * bounds.get(capability, 0) / total if total else 0.0)
        for capability, total in totals.items()
    }


def tier_shares(known: dict[str, list[str]],
                rows: list[tuple[str, str, str, str, int]],
                risk: dict[str, tuple[str, float]]
                ) -> dict[str, tuple[int, int, float]]:
    """Return tier:<tier> -> (bound, total, share) from the risk tiers."""
    totals = {tier: 0 for tier in TIERS}
    bounds = {tier: 0 for tier in TIERS}
    for capability, names in known.items():
        tier = risk.get(capability, ("standard", 0.0))[0]
        if tier not in totals:
            tier = "standard"
        totals[tier] += len(names)
    for capability, *_ in rows:
        tier = risk.get(capability, ("standard", 0.0))[0]
        if tier not in bounds:
            tier = "standard"
        bounds[tier] += 1
    return {
        f"tier:{tier}": (bounds[tier], totals[tier],
                         100.0 * bounds[tier] / totals[tier] if totals[tier] else 0.0)
        for tier in TIERS
    }


def standard_tier_closed(known: dict[str, list[str]],
                         risk: dict[str, tuple[str, float]],
                         cap_stats: dict[str, tuple[int, int, float]],
                         stats: dict[str, tuple[int, int, float]]) -> bool:
    """Return True only when the whole standard tier is bound at floor 100.0."""
    bound, total, measured = stats.get("tier:standard", (0, 0, 0.0))
    if total <= 0 or bound != total or abs(measured - 100.0) > 1e-9:
        return False
    standard_caps = [
        capability for capability in known
        if risk.get(capability, ("standard", 0.0))[0] == "standard"
    ]
    if not standard_caps:
        return False
    return all(
        capability in risk
        and risk[capability][0] == "standard"
        and abs(risk[capability][1] - 100.0) <= 1e-9
        and cap_stats[capability][1] > 0
        and cap_stats[capability][0] == cap_stats[capability][1]
        for capability in standard_caps
    )


def module_shares(known: dict[str, list[str]],
                  rows: list[tuple[str, str, str, str, int]]) -> dict[str, tuple[int, int, float]]:
    """Return module -> (bound, total, share) from the same parsed specs."""
    totals: dict[str, int] = {}
    bounds: dict[str, int] = {}
    for capability, names in known.items():
        module = capability.split("/", 1)[0]
        totals[module] = totals.get(module, 0) + len(names)
    for capability, _scenario, _test, _source, _line in rows:
        module = capability.split("/", 1)[0]
        bounds[module] = bounds.get(module, 0) + 1
    return {
        module: (bounds.get(module, 0), total,
                 100.0 * bounds.get(module, 0) / total if total else 0.0)
        for module, total in totals.items()
    }


def _parse_iso_date(text: str) -> _dt.date | None:
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", text):
        return None
    try:
        return _dt.date.fromisoformat(text)
    except ValueError:
        return None


def ratchet(text: str) -> tuple[dict[str, tuple[float, float, str]], list[str]]:
    """Parse every traceability.scenario row as scope -> (floor, target, date)."""
    rows: dict[str, tuple[float, float, str]] = {}
    errors: list[str] = []
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.startswith("#") or not raw.strip():
            continue
        cells = raw.split("\t")
        if cells[0] != "traceability.scenario":
            continue
        if len(cells) != 6:
            errors.append(
                f"scenario: malformed traceability.scenario row at quality/ratchet.tsv:{number}")
            continue
        scope = cells[1]
        try:
            floor = float(cells[2])
            target = float(cells[3])
        except ValueError:
            errors.append(
                f"scenario: malformed traceability.scenario row at quality/ratchet.tsv:{number}")
            continue
        if not (0.0 <= floor <= 100.0 and 0.0 <= target <= 100.0):
            errors.append(
                f"scenario: malformed traceability.scenario row at quality/ratchet.tsv:{number}")
            continue
        target_date = cells[4]
        if target_date != "-" and _parse_iso_date(target_date) is None:
            errors.append(
                f"scenario: malformed traceability.scenario target date {target_date!r} "
                f"at quality/ratchet.tsv:{number}")
            continue
        if scope in rows:
            errors.append(
                f"scenario: duplicate traceability.scenario scope {scope!r} at "
                f"quality/ratchet.tsv:{number}")
            continue
        rows[scope] = (floor, target, target_date)
    return rows, errors


def truncated_share(bound: int, total: int) -> float:
    """Truncated two-decimal measured share from exact integer arithmetic."""
    return (bound * 10000 // total) / 100.0 if total else 0.0


def percent_text(value: float) -> str:
    """Format a two-decimal share the way the registries store floors."""
    text = f"{value:.2f}".rstrip("0")
    return text + "0" if text.endswith(".") else text


def evaluate(root: Path, check: bool, today: _dt.date | None = None,
             allow_critical_closeout: bool = False) -> tuple[
        list[tuple[str, str, str, str, int]], list[str], float,
        dict[str, tuple[int, int, float]], dict[str, tuple[float, float, str]]]:
    today = today or _dt.date.today()
    known = scenarios(root)
    rows, errors, share = build(root)
    stats = module_shares(known, rows)
    risk, risk_errors = load_risk(root, known)
    errors.extend(risk_errors)
    cap_stats = capability_shares(known, rows)
    stats.update(tier_shares(known, rows, risk))
    standard_closed = standard_tier_closed(known, risk, cap_stats, stats)
    bound_names: dict[str, set[str]] = {}
    for capability, scenario_name, *_rest in rows:
        bound_names.setdefault(capability, set()).add(scenario_name)
    for capability, (tier, floor) in sorted(risk.items()):
        bound, total, measured = cap_stats[capability]
        if tier == "critical":
            fully_bound = total > 0 and bound == total
            if abs(floor - 100.0) > 1e-9 and not (
                    allow_critical_closeout and fully_bound):
                errors.append(
                    f"scenario: capability {capability} critical floor must be "
                    f"100.00%, got {floor:.2f}%")
            unbound = total - bound
            if unbound > 0:
                missing = [name for name in known[capability]
                           if name not in bound_names.get(capability, set())]
                errors.append(
                    f"scenario: critical capability {capability} bound share "
                    f"{measured:.2f}% has {unbound} unbound scenario(s); "
                    f"missing: {', '.join(missing)}; "
                    "critical scenarios must be fully bound")
        if measured + 1e-9 < floor:
            errors.append(
                f"scenario: capability {capability} bound share {measured:.2f}% is "
                f"below floor {floor:.2f}%")
        elif check:
            truncated = truncated_share(bound, total)
            if floor + 1e-9 < truncated:
                errors.append(
                    f"scenario: capability {capability} floor {floor:.2f}% is stale; "
                    f"raise to truncated measured share {truncated:.2f}% "
                    f"({bound}/{total})")
    ratchet_rows: dict[str, tuple[float, float, str]] = {}
    if check:
        path = root / RATCHET
        if not path.is_file():
            errors.append("scenario: no traceability.scenario row in quality/ratchet.tsv")
        else:
            ratchet_rows, parse_errors = ratchet(path.read_text(encoding="utf-8"))
            errors.extend(parse_errors)
            if not ratchet_rows:
                errors.append("scenario: no traceability.scenario row in quality/ratchet.tsv")
            else:
                if "-" not in ratchet_rows:
                    errors.append(
                        "scenario: no global traceability.scenario row (scope '-') in "
                        "quality/ratchet.tsv")
                total_scenarios = sum(len(names) for names in known.values())
                for scope, (floor, target, target_date) in ratchet_rows.items():
                    if scope == "-":
                        bound, total = len(rows), total_scenarios
                        measured = share
                    elif scope.startswith("tier:"):
                        if scope not in stats:
                            errors.append(
                                f"scenario: unknown tier scope {scope!r} in "
                                "quality/ratchet.tsv")
                            continue
                        bound, total, measured = stats[scope]
                    else:
                        if scope not in stats or stats[scope][1] == 0:
                            errors.append(
                                f"scenario: unknown module scope {scope!r} in "
                                "quality/ratchet.tsv")
                            continue
                        bound, total, measured = stats[scope]
                    if target < floor:
                        errors.append(
                            f"scenario: scope {scope}: target {target:.2f}% is below floor "
                            f"{floor:.2f}%")
                    if measured + 1e-9 < floor:
                        if scope == "-":
                            errors.append(
                                f"scenario: bound share {measured:.2f}% is below the floor "
                                f"{floor:.2f}%")
                        elif scope.startswith("tier:"):
                            errors.append(
                                f"scenario: tier {scope} bound share {measured:.2f}% is below "
                                f"the floor {floor:.2f}%")
                        else:
                            errors.append(
                                f"scenario: bound share {measured:.2f}% is below the floor "
                                f"{floor:.2f}% for module {scope}")
                    else:
                        truncated = truncated_share(bound, total)
                        if floor + 1e-9 < truncated:
                            errors.append(
                                f"scenario: scope {scope} floor {floor:.2f}% is stale; "
                                f"raise to truncated measured share {truncated:.2f}% "
                                f"({bound}/{total})")
                    if scope == "tier:critical":
                        if abs(target - 100.0) > 1e-9:
                            errors.append(
                                f"scenario: tier:critical target must be 100.00%, got "
                                f"{target:.2f}%")
                        if abs(floor - 100.0) > 1e-9 and not (
                                allow_critical_closeout and total > 0 and bound == total):
                            errors.append(
                                f"scenario: tier:critical floor must be 100.00%, got "
                                f"{floor:.2f}%")
                    elif scope == "tier:standard":
                        if target >= 100.0 - 1e-9:
                            if not standard_closed:
                                errors.append(
                                    f"scenario: tier:standard target must be below "
                                    f"100.00%, got {target:.2f}%: standard tier is "
                                    "not closed (every standard capability must be "
                                    "fully bound at floor 100.00% with measured share "
                                    "100.00%)")
                            elif abs(floor - 100.0) > 1e-9:
                                errors.append(
                                    f"scenario: tier:standard target {target:.2f}% "
                                    "requires floor 100.00% in the closed standard "
                                    f"tier, got {floor:.2f}%")
                    elif scope == "tier:low":
                        if target >= 100.0 - 1e-9:
                            errors.append(
                                f"scenario: {scope} target must be below 100.00%, got "
                                f"{target:.2f}%")
                    if target > floor:
                        if target_date == "-":
                            errors.append(
                                f"scenario: scope {scope}: target above floor needs a "
                                "target date")
                        else:
                            target_day = _parse_iso_date(target_date)
                            if target_day is not None and today >= target_day and \
                                    measured + 1e-9 < target:
                                errors.append(
                                    f"scenario: scope {scope}: target {target:.2f}% dated "
                                    f"{target_date} missed (measured {measured:.2f}%)")
                critical_row = ratchet_rows.get("tier:critical")
                if critical_row is not None:
                    _cfloor, ctarget, cdate = critical_row
                    cday = _parse_iso_date(cdate) if cdate != "-" else None
                    if abs(ctarget - 100.0) <= 1e-9 and cday is not None and today >= cday:
                        for capability, (tier, _floor) in sorted(risk.items()):
                            if tier != "critical" or capability not in known:
                                continue
                            bound, total, measured = cap_stats[capability]
                            unbound = total - bound
                            if unbound > 0:
                                errors.append(
                                    f"scenario: critical capability {capability} bound "
                                    f"share {measured:.2f}% misses 100.00% target dated "
                                    f"{cdate} ({unbound} unbound)")
    return rows, errors, share, stats, ratchet_rows


def serialize(rows: list[tuple[str, str, str, str, int]]) -> str:
    lines = [MAP_HEADER]
    lines.extend(f"{cap}\t{scenario}\t{test}\t{source}\t{line}"
                 for cap, scenario, test, source, line in rows)
    return "\n".join(lines) + "\n"


def write(output: Path, rows: list[tuple[str, str, str, str, int]]) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(serialize(rows), encoding="utf-8")


def _atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(
        prefix=f"{path.name}.", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8") as handle:
            handle.write(text)
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def _join_lines(original: str, lines: list[str]) -> str:
    text = "\n".join(lines)
    return text + "\n" if original.endswith("\n") else text


def update_floors(root: Path, today: _dt.date | None = None) -> tuple[int, int, list[str]]:
    """Raise every ratchet/risk floor to its truncated measured share.

    Returns `(changed_ratchet_rows, changed_risk_rows, errors)`. Only
    stale-floor diagnostics are ignored for the write gate; any other
    validation error, or a floor above the truncated measured share, refuses
    the update without writing either registry.
    """
    _rows, errors, _share, stats, _ratchet_rows = evaluate(
        root, check=True, today=today, allow_critical_closeout=True)
    blocking = [message for message in errors
                if not STALE_FLOOR_ERROR.match(message)]
    if blocking:
        return 0, 0, blocking
    known = scenarios(root)
    rows, build_errors, _share = build(root)
    if build_errors:
        return 0, 0, build_errors
    total_scenarios = sum(len(names) for names in known.values())
    cap_stats = capability_shares(known, rows)

    ratchet_path = root / RATCHET
    ratchet_original = ratchet_path.read_text(encoding="utf-8")
    ratchet_lines: list[str] = []
    changed_ratchet = 0
    for raw in ratchet_original.splitlines():
        if raw.startswith("#") or not raw.strip():
            ratchet_lines.append(raw)
            continue
        cells = raw.split("\t")
        if cells[0] != "traceability.scenario":
            ratchet_lines.append(raw)
            continue
        scope = cells[1]
        floor = float(cells[2])
        if scope == "-":
            bound, total = len(rows), total_scenarios
        else:
            bound, total = stats[scope][0], stats[scope][1]
        truncated = truncated_share(bound, total)
        if floor > truncated + 1e-9:
            return 0, 0, [
                f"scenario: scope {scope} floor {floor:.2f}% is above truncated "
                f"measured share {truncated:.2f}% ({bound}/{total}); refusing to lower"]
        floor_text = percent_text(truncated)
        if scope == "tier:critical":
            updated = [cells[0], scope, floor_text, cells[3], cells[4], cells[5]]
        else:
            updated = [cells[0], scope, floor_text, floor_text, "-", cells[5]]
        if updated != cells:
            changed_ratchet += 1
            raw = "\t".join(updated)
        ratchet_lines.append(raw)

    risk_path = root / RISK
    risk_original = risk_path.read_text(encoding="utf-8")
    risk_lines: list[str] = []
    changed_risk = 0
    for raw in risk_original.splitlines():
        if raw.startswith("#") or not raw.strip():
            risk_lines.append(raw)
            continue
        cells = raw.split("\t")
        capability = cells[0]
        bound, total, _measured = cap_stats[capability]
        truncated = truncated_share(bound, total)
        floor = float(cells[2])
        if floor > truncated + 1e-9:
            return 0, 0, [
                f"scenario: capability {capability} floor {floor:.2f}% is above "
                f"truncated measured share {truncated:.2f}% ({bound}/{total}); "
                "refusing to lower"]
        floor_text = percent_text(truncated)
        updated = [capability, cells[1], floor_text, *cells[3:]]
        if updated != cells:
            changed_risk += 1
            raw = "\t".join(updated)
        risk_lines.append(raw)

    if changed_ratchet:
        _atomic_write(ratchet_path, _join_lines(ratchet_original, ratchet_lines))
    if changed_risk:
        _atomic_write(risk_path, _join_lines(risk_original, risk_lines))
    return changed_ratchet, changed_risk, []


def _changed_row_count(expected: str, actual: str) -> int:
    def parse_rows(text: str) -> tuple[dict[tuple[str, str], str], int, bool]:
        lines = text.splitlines()
        header_ok = bool(lines) and lines[0] == MAP_HEADER
        rows: dict[tuple[str, str], str] = {}
        invalid = 0
        for raw in lines[1:]:
            if not raw.strip():
                continue
            cells = raw.split("\t")
            if len(cells) != 5:
                invalid += 1
                continue
            key = (cells[0], cells[1])
            if key in rows:
                invalid += 1
            rows[key] = raw
        return rows, invalid, header_ok

    expected_rows, _expected_invalid, _expected_header = parse_rows(expected)
    actual_rows, actual_invalid, actual_header = parse_rows(actual)
    changed = sum(
        1 for key in set(expected_rows) | set(actual_rows)
        if expected_rows.get(key) != actual_rows.get(key))
    total = changed + actual_invalid + (0 if actual_header else 1)
    if total == 0 and expected != actual:
        total = 1
    return total


def compare_output(output: Path, rows: list[tuple[str, str, str, str, int]],
                   root: Path) -> list[str]:
    try:
        display = output.resolve().relative_to(root.resolve()).as_posix()
    except ValueError:
        display = output.as_posix()
    if not output.is_file():
        return [f"scenario: {display} is missing; run gen_scenario_map.py "
                "without --check to generate it"]
    actual = output.read_text(encoding="utf-8")
    expected = serialize(rows)
    if actual == expected:
        return []
    changed = _changed_row_count(expected, actual)
    return [f"scenario: {display} is stale: {changed} changed row(s); run "
            "gen_scenario_map.py without --check to regenerate"]


def run_gate(root: Path, output: Path, check: bool,
             today: _dt.date | None = None) -> tuple[
        list[tuple[str, str, str, str, int]], list[str], float,
        dict[str, tuple[int, int, float]], dict[str, tuple[float, float, str]]]:
    rows, errors, share, stats, ratchet_rows = evaluate(root, check, today)
    if check:
        errors.extend(compare_output(output, rows, root))
    elif not errors:
        write(output, rows)
    return rows, errors, share, stats, ratchet_rows


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for capability, scenario_names in (
            ("core/result", ["Success is representable", "Conflict has stable value and naming"]),
            ("canopen/decoders", ["Fixture frames decode identically", "Decode tests run without a viewer"]),
            ("hw/can/transport", ["Services are derived from the channel name"]),
        ):
            spec = root / SPEC_ROOT / capability
            spec.mkdir(parents=True)
            headings = "".join(f"#### Scenario: {name}\n" for name in scenario_names)
            (spec / "spec.md").write_text(f"# spec\n{headings}", encoding="utf-8")
        for test_dir in ("core", "canopen", "hw"):
            (root / "tests" / test_dir).mkdir(parents=True)
        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Success is representable\nvoid test() {}\n",
            encoding="utf-8")
        (root / "tests/canopen/decode_test.cpp").write_text(
            "// @scenario canopen/decoders#Fixture frames decode identically\nvoid test() {}\n",
            encoding="utf-8")
        (root / "tests/hw/transport_test.cpp").write_text(
            "// @scenario hw/can/transport#Services are derived from the channel name\nvoid test() {}\n",
            encoding="utf-8")
        (root / "tests/CMakeLists.txt").write_text(
            "add_executable(nexigen_core_tests core/core_test.cpp)\n"
            "add_test(NAME nexigen_core_tests COMMAND nexigen_core_tests)\n"
            "add_test(NAME nexigen_core_py_test COMMAND python3 "
            "${CMAKE_CURRENT_SOURCE_DIR}/core/core_py_test.py)\n"
            "add_executable(nexigen_canopen_decode_tests canopen/decode_test.cpp)\n"
            "add_test(NAME nexigen_canopen_decode_tests COMMAND nexigen_canopen_decode_tests)\n"
            "add_executable(nexigen_hw_tests hw/transport_test.cpp)\n"
            "add_test(NAME nexigen_hw_tests COMMAND nexigen_hw_tests)\n"
            "add_test(NAME nexigen_packaging_tests COMMAND python3 "
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/contract_test.py)\n",
            encoding="utf-8")
        demo_cmake = root / "tools/nexigen-demo/CMakeLists.txt"
        demo_cmake.parent.mkdir(parents=True)
        demo_cmake.write_text(
            "add_executable(nexigen_demo_tests tests/demo_test.cpp)\n"
            "add_test(NAME nexigen_demo_tests COMMAND nexigen_demo_tests)\n",
            encoding="utf-8")
        traceability = root / TRACEABILITY
        traceability.parent.mkdir(parents=True)
        traceability.write_text(
            "# capability\ttests\tnote\n"
            "core/result\tnexigen_core_tests,nexigen_core_py_test\t\n"
            "canopen/decoders\tnexigen_canopen_decode_tests,nexigen_demo_tests\t\n"
            "hw/can/transport\tnexigen_hw_tests\t\n"
            "packaging\tnexigen_packaging_tests\t\n",
            encoding="utf-8")
        risk_path = root / RISK

        def write_risk(rows: dict[str, tuple[str, float]]) -> None:
            lines = [RISK_HEADER]
            for capability in sorted(rows):
                tier, floor = rows[capability]
                floor_text = f"{floor:.2f}".rstrip("0")
                if floor_text.endswith("."):
                    floor_text += "0"
                lines.append(
                    f"{capability}\t{tier}\t{floor_text}\tfixture risk reason")
            risk_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

        base_risk: dict[str, tuple[str, float]] = {
            "core/result": ("standard", 50.0),
            "canopen/decoders": ("standard", 50.0),
            "hw/can/transport": ("critical", 100.0),
        }
        write_risk(base_risk)
        ratchet_path = root / RATCHET
        ratchet_path.parent.mkdir(parents=True, exist_ok=True)
        header = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"

        def run_check(extra_rows: list[str], today: _dt.date = FIXTURE_TODAY) -> tuple[list[str], float, dict[str, tuple[int, int, float]], dict[str, tuple[float, float, str]]]:
            ratchet_path.write_text(header + "".join(row + "\n" for row in extra_rows),
                                    encoding="utf-8")
            _rows, errors, share, stats, ratchet_rows = evaluate(
                root, check=True, today=today)
            return errors, share, stats, ratchet_rows

        valid_rows = [
            "traceability.scenario\t-\t60.0\t60.0\t-\t-",
            "traceability.scenario\tcore\t50.0\t50.0\t-\t-",
            "traceability.scenario\tcanopen\t50.0\t50.0\t-\t-",
            "traceability.scenario\thw\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
            "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ]
        errors, share, stats, ratchet_rows = run_check(valid_rows)
        if errors or abs(share - 60.0) > 1e-9 or stats["core"][2] != 50.0 or \
                stats["canopen"][2] != 50.0 or stats["hw"][2] != 100.0 or \
                stats["tier:critical"][2] != 100.0 or \
                stats["tier:standard"][2] != 50.0 or \
                stats["tier:low"][2] != 0.0 or len(ratchet_rows) != 7:
            print(f"self-test FAILED: valid staged fixture errors={errors} share={share} "
                  f"stats={stats} ratchet={ratchet_rows}")
            return 1

        # Per-capability risk registry failure cases.
        saved_risk = risk_path.read_text(encoding="utf-8")
        write_risk({k: v for k, v in base_risk.items() if k != "hw/can/transport"})
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("missing risk tier row for capability hw/can/transport" in error for error in errors):
            print(f"self-test FAILED: missing risk row not rejected: {errors}")
            return 1
        write_risk({**base_risk, "hw/can/transport": ("urgent", 100.0)})
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("capability hw/can/transport" in error and "unknown tier 'urgent'" in error
                   for error in errors):
            print(f"self-test FAILED: unknown risk tier not rejected: {errors}")
            return 1
        risk_path.write_text(saved_risk + "ghost/old\tlow\t0.0\tstale row\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("stale risk row for capability ghost/old" in error for error in errors):
            print(f"self-test FAILED: stale risk row not rejected: {errors}")
            return 1
        risk_path.write_text(saved_risk + "core/result\tstandard\t0.0\tduplicate row\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("duplicate risk row for capability core/result" in error for error in errors):
            print(f"self-test FAILED: duplicate risk row not rejected: {errors}")
            return 1
        risk_path.write_text(
            saved_risk.replace("core/result\tstandard\t50.0\tfixture risk reason",
                               "core/result\tstandard\t50.0\tfixture risk reason\t0091-risk-based-traceability.md"),
            encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if errors:
            print(f"self-test FAILED: optional fifth risk ADR column rejected: {errors}")
            return 1
        risk_path.write_text(
            saved_risk.replace("core/result\tstandard\t50.0\tfixture risk reason",
                               "core/result\tstandard\t50.0\tfixture risk reason\tbad-adr"),
            encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("malformed ADR file name 'bad-adr'" in error for error in errors):
            print(f"self-test FAILED: malformed risk ADR file name not rejected: {errors}")
            return 1
        write_risk({**base_risk, "core/result": ("standard", 50.0)})
        risk_path.write_text(saved_risk.replace("core/result\tstandard\t50.0", "core/result\tstandard\tnope"),
                             encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("capability core/result" in error and "malformed floor" in error
                   for error in errors):
            print(f"self-test FAILED: malformed risk floor not rejected: {errors}")
            return 1
        write_risk({**base_risk, "core/result": ("standard", 50.01)})
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("capability core/result bound share 50.00% is below floor 50.01%" in error
                   for error in errors):
            print(f"self-test FAILED: per-capability floor failure missing: {errors}")
            return 1
        write_risk(base_risk)

        # Critical tier is locked at floor 100.0 immediately.
        for critical_floor in ("99.99", "50.0"):
            write_risk({**base_risk, "hw/can/transport": ("critical", float(critical_floor))})
            _rows, errors, _share, _stats, _ratchet = evaluate(
                root, check=False, today=FIXTURE_TODAY)
            needle = (f"capability hw/can/transport critical floor must be "
                      f"100.00%, got {float(critical_floor):.2f}%")
            if not any(needle in error for error in errors):
                print(f"self-test FAILED: critical floor {critical_floor} not rejected: "
                      f"{errors}")
                return 1
        write_risk(base_risk)

        hw_test = root / "tests/hw/transport_test.cpp"
        saved_hw_test = hw_test.read_text(encoding="utf-8")
        hw_test.write_text("", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(
            root, check=False, today=FIXTURE_TODAY)
        if not any("critical capability hw/can/transport bound share 0.00% has "
                   "1 unbound scenario(s)" in error for error in errors):
            print(f"self-test FAILED: unbound critical scenario not rejected immediately: "
                  f"{errors}")
            return 1
        hw_test.write_text(saved_hw_test, encoding="utf-8")
        write_risk(base_risk)

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.01\t100.0\t2027-03-31\t-"])
        if not any("bound share 60.00% is below the floor 60.01%" in error for error in errors):
            print(f"self-test FAILED: global floor failure missing: {errors}")
            return 1

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t100.0\t2027-03-31\t-",
             "traceability.scenario\tcore\t50.01\t100.0\t2027-03-31\t-",
             "traceability.scenario\tcanopen\t50.0\t100.0\t2027-03-31\t-",
             "traceability.scenario\thw\t100.0\t100.0\t-\t-"])
        if not any("bound share 50.00% is below the floor 50.01% for module core" in error
                   for error in errors):
            print(f"self-test FAILED: module floor failure missing: {errors}")
            return 1

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t100.0\t2027-03-31\t-",
             "traceability.scenario\tbogus\t0.0\t100.0\t2027-03-31\t-"])
        if not any("unknown module scope 'bogus'" in error for error in errors):
            print(f"self-test FAILED: unknown module scope not rejected: {errors}")
            return 1

        critical_bad = [
            row if not row.startswith("traceability.scenario\ttier:critical\t")
            else "traceability.scenario\ttier:critical\t50.0\t99.0\t2027-12-31\t-"
            for row in valid_rows
        ]
        errors, _share, _stats, _ratchet = run_check(critical_bad)
        if not any("tier:critical target must be 100.00%" in error for error in errors):
            print(f"self-test FAILED: critical target requirement missing: {errors}")
            return 1

        standard_bad = [
            row if not row.startswith("traceability.scenario\ttier:standard\t")
            else "traceability.scenario\ttier:standard\t50.0\t100.0\t2027-12-31\t-"
            for row in valid_rows
        ]
        errors, _share, _stats, _ratchet = run_check(standard_bad)
        if not any("tier:standard target must be below 100.00%" in error for error in errors):
            print(f"self-test FAILED: standard target-100 rejection missing: {errors}")
            return 1

        low_bad = [
            row if not row.startswith("traceability.scenario\ttier:low\t")
            else "traceability.scenario\ttier:low\t0.0\t100.0\t2027-12-31\t-"
            for row in valid_rows
        ]
        errors, _share, _stats, _ratchet = run_check(low_bad)
        if not any("tier:low target must be below 100.00%" in error for error in errors):
            print(f"self-test FAILED: low target-100 rejection missing: {errors}")
            return 1

        # Closed standard tier: all standard scenarios bound and risk floors
        # 100.0 accept target 100.0; update-floors records 100/100 with date -.
        core_test = root / "tests/core/core_test.cpp"
        saved_core_test = core_test.read_text(encoding="utf-8")
        decode_test = root / "tests/canopen/decode_test.cpp"
        saved_decode_test = decode_test.read_text(encoding="utf-8")
        core_test.write_text(
            "// @scenario core/result#Success is representable\n"
            "// @scenario core/result#Conflict has stable value and naming\n"
            "void test() {}\n", encoding="utf-8")
        decode_test.write_text(
            "// @scenario canopen/decoders#Fixture frames decode identically\n"
            "// @scenario canopen/decoders#Decode tests run without a viewer\n"
            "void test() {}\n", encoding="utf-8")
        write_risk({**base_risk,
                    "core/result": ("standard", 100.0),
                    "canopen/decoders": ("standard", 100.0)})
        closed_rows = [
            "traceability.scenario\t-\t100.0\t100.0\t-\t-",
            "traceability.scenario\tcore\t100.0\t100.0\t-\t-",
            "traceability.scenario\tcanopen\t100.0\t100.0\t-\t-",
            "traceability.scenario\thw\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
            "traceability.scenario\ttier:standard\t100.0\t100.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ]
        errors, _share, stats, _ratchet = run_check(closed_rows)
        if errors or stats["tier:standard"][2] != 100.0:
            print(f"self-test FAILED: closed standard target-100 rejected: {errors}")
            return 1
        closed_stale_rows = [
            "traceability.scenario\t-\t60.0\t60.0\t-\t-",
            "traceability.scenario\tcore\t50.0\t50.0\t-\t-",
            "traceability.scenario\tcanopen\t50.0\t50.0\t-\t-",
            "traceability.scenario\thw\t80.0\t80.0\t-\t-",
            "traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t-",
            "traceability.scenario\ttier:standard\t50.0\t50.0\t-\t-",
            "traceability.scenario\ttier:low\t0.0\t0.0\t-\t-",
        ]
        ratchet_path.write_text(
            header + "".join(row + "\n" for row in closed_stale_rows),
            encoding="utf-8")
        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        closed_after = {
            line.split("\t")[1]: line.split("\t")
            for line in ratchet_path.read_text(encoding="utf-8").splitlines()[1:]
        }
        if update_errors or changed_risk != 0 or changed_ratchet != 5 or \
                closed_after["tier:standard"][2:5] != ["100.0", "100.0", "-"] or \
                closed_after["tier:critical"][2:5] != ["100.0", "100.0", "2027-12-31"]:
            print(f"self-test FAILED: closed standard update-floors: "
                  f"{changed_ratchet}/{changed_risk} {update_errors} {closed_after}")
            return 1
        _rows, errors, _share, _stats, _ratchet = evaluate(
            root, check=True, today=FIXTURE_TODAY)
        if errors:
            print(f"self-test FAILED: updated closed standard rejected: {errors}")
            return 1
        ratchet_text = ratchet_path.read_text(encoding="utf-8")
        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        if update_errors or (changed_ratchet, changed_risk) != (0, 0) or \
                ratchet_path.read_text(encoding="utf-8") != ratchet_text:
            print(f"self-test FAILED: closed standard update-floors not idempotent: "
                  f"{changed_ratchet}/{changed_risk} {update_errors}")
            return 1
        core_test.write_text(saved_core_test, encoding="utf-8")
        decode_test.write_text(saved_decode_test, encoding="utf-8")
        write_risk(base_risk)
        ratchet_path.write_text(header, encoding="utf-8")

        expired = [
            row if not row.startswith("traceability.scenario\ttier:standard\t")
            else "traceability.scenario\ttier:standard\t50.0\t80.0\t2026-12-21\t-"
            for row in valid_rows
        ]
        errors, _share, _stats, _ratchet = run_check(expired, today=_dt.date(2026, 12, 22))
        if not any("scope tier:standard: target 80.00% dated 2026-12-21 missed "
                   "(measured 50.00%)" in error for error in errors):
            print(f"self-test FAILED: expired dated target not rejected: {errors}")
            return 1

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t100.0\t-\t-"])
        if not any("target above floor needs a target date" in error for error in errors):
            print(f"self-test FAILED: dated target rule missing: {errors}")
            return 1

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t60.0\t-\t-",
             "traceability.scenario\ttier:standard\t66.66\t40.0\t-\t-"])
        if not any("target 40.00% is below floor 66.66%" in error for error in errors):
            print(f"self-test FAILED: target below floor not rejected: {errors}")
            return 1

        # Stale-floor rejection and deterministic --update-floors.
        adr_ref = "0093-traceability-floor-ratchet.md"
        stale_ratchet = [
            f"traceability.scenario\t-\t50.0\t50.0\t-\t{adr_ref}",
            f"traceability.scenario\tcore\t40.0\t40.0\t-\t{adr_ref}",
            f"traceability.scenario\tcanopen\t40.0\t40.0\t-\t{adr_ref}",
            f"traceability.scenario\thw\t80.0\t80.0\t-\t{adr_ref}",
            f"traceability.scenario\ttier:critical\t40.0\t100.0\t2027-12-31\t{adr_ref}",
            f"traceability.scenario\ttier:standard\t40.0\t40.0\t-\t{adr_ref}",
            f"traceability.scenario\ttier:low\t0.0\t0.0\t-\t{adr_ref}",
        ]
        ratchet_path.write_text(
            header + "".join(row + "\n" for row in stale_ratchet), encoding="utf-8")
        risk_path.write_text(
            RISK_HEADER + "\n" +
            "core/result\tstandard\t40.0\tcore reason\t0091-risk-based-traceability.md\n"
            "canopen/decoders\tstandard\t40.0\tcanopen reason\n"
            "hw/can/transport\tcritical\t80.0\thw reason\n",
            encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(
            root, check=True, today=FIXTURE_TODAY, allow_critical_closeout=True)
        expected_stale = (
            "scenario: scope - floor 50.00% is stale; raise to truncated measured "
            "share 60.00% (3/5)",
            "scenario: scope core floor 40.00% is stale; raise to truncated measured "
            "share 50.00% (1/2)",
            "scenario: scope tier:standard floor 40.00% is stale; raise to truncated "
            "measured share 50.00% (2/4)",
            "scenario: capability core/result floor 40.00% is stale; raise to "
            "truncated measured share 50.00% (1/2)",
            "scenario: capability hw/can/transport floor 80.00% is stale; raise to "
            "truncated measured share 100.00% (1/1)",
        )
        if any(message not in errors for message in expected_stale) or any(
                not STALE_FLOOR_ERROR.match(message) for message in errors):
            print(f"self-test FAILED: stale-floor diagnostics missing: {errors}")
            return 1

        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        if update_errors or (changed_ratchet, changed_risk) != (6, 3):
            print(f"self-test FAILED: update-floors counts/errors: "
                  f"ratchet={changed_ratchet} risk={changed_risk} errors={update_errors}")
            return 1
        ratchet_cells = {
            line.split("\t")[1]: line.split("\t")
            for line in ratchet_path.read_text(encoding="utf-8").splitlines()[1:]
        }
        expected_ratchet = {
            "-": ["60.0", "60.0", "-", adr_ref],
            "core": ["50.0", "50.0", "-", adr_ref],
            "canopen": ["50.0", "50.0", "-", adr_ref],
            "hw": ["100.0", "100.0", "-", adr_ref],
            "tier:critical": ["100.0", "100.0", "2027-12-31", adr_ref],
            "tier:standard": ["50.0", "50.0", "-", adr_ref],
            "tier:low": ["0.0", "0.0", "-", adr_ref],
        }
        if any(ratchet_cells[scope][2:] != cells
               for scope, cells in expected_ratchet.items()):
            print(f"self-test FAILED: update-floors ratchet rows wrong: {ratchet_cells}")
            return 1
        expected_risk = {
            "core/result": ["standard", "50.0", "core reason",
                            "0091-risk-based-traceability.md"],
            "canopen/decoders": ["standard", "50.0", "canopen reason"],
            "hw/can/transport": ["critical", "100.0", "hw reason"],
        }
        risk_cells = {
            line.split("\t")[0]: line.split("\t")[1:]
            for line in risk_path.read_text(encoding="utf-8").splitlines()[1:]
        }
        if risk_cells != expected_risk:
            print(f"self-test FAILED: update-floors risk rows wrong: {risk_cells}")
            return 1
        _rows, errors, _share, _stats, _ratchet = evaluate(
            root, check=True, today=FIXTURE_TODAY)
        if errors:
            print(f"self-test FAILED: updated floors still rejected: {errors}")
            return 1
        ratchet_text = ratchet_path.read_text(encoding="utf-8")
        risk_text = risk_path.read_text(encoding="utf-8")
        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        if update_errors or (changed_ratchet, changed_risk) != (0, 0) or \
                ratchet_path.read_text(encoding="utf-8") != ratchet_text or \
                risk_path.read_text(encoding="utf-8") != risk_text:
            print(f"self-test FAILED: update-floors not idempotent: "
                  f"{changed_ratchet}/{changed_risk} {update_errors}")
            return 1

        # No-lower refusal and no-write on any non-stale validation error.
        hw_spec = root / SPEC_ROOT / "hw/can/transport/spec.md"
        saved_hw_spec = hw_spec.read_text(encoding="utf-8")
        hw_spec.write_text(
            saved_hw_spec + "#### Scenario: Temporary fractional share\n",
            encoding="utf-8")
        hw_test.write_text(
            saved_hw_test + "// @scenario hw/can/transport#Temporary fractional share\n",
            encoding="utf-8")
        no_lower_rows = [
            f"traceability.scenario\t-\t66.665\t66.665\t-\t{adr_ref}",
            f"traceability.scenario\tcore\t50.0\t50.0\t-\t{adr_ref}",
            f"traceability.scenario\tcanopen\t50.0\t50.0\t-\t{adr_ref}",
            f"traceability.scenario\thw\t100.0\t100.0\t-\t{adr_ref}",
            f"traceability.scenario\ttier:critical\t100.0\t100.0\t2027-12-31\t{adr_ref}",
            f"traceability.scenario\ttier:standard\t50.0\t50.0\t-\t{adr_ref}",
            f"traceability.scenario\ttier:low\t0.0\t0.0\t-\t{adr_ref}",
        ]
        ratchet_path.write_text(
            header + "".join(row + "\n" for row in no_lower_rows), encoding="utf-8")
        snapshot_ratchet = ratchet_path.read_text(encoding="utf-8")
        snapshot_risk = risk_path.read_text(encoding="utf-8")
        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        if (changed_ratchet, changed_risk) != (0, 0) or not any(
                "refusing to lower" in message for message in update_errors):
            print(f"self-test FAILED: no-lower refusal missing: {update_errors}")
            return 1
        if ratchet_path.read_text(encoding="utf-8") != snapshot_ratchet or \
                risk_path.read_text(encoding="utf-8") != snapshot_risk:
            print("self-test FAILED: no-lower refusal wrote a registry")
            return 1
        hw_spec.write_text(saved_hw_spec, encoding="utf-8")
        hw_test.write_text(saved_hw_test, encoding="utf-8")

        ratchet_path.write_text(ratchet_text, encoding="utf-8")
        risk_path.write_text(snapshot_risk + "ghost/old\tstandard\t0.0\tstale row\n",
                             encoding="utf-8")
        bad_ratchet = ratchet_path.read_text(encoding="utf-8")
        bad_risk = risk_path.read_text(encoding="utf-8")
        changed_ratchet, changed_risk, update_errors = update_floors(
            root, today=FIXTURE_TODAY)
        if not update_errors or (changed_ratchet, changed_risk) != (0, 0) or \
                ratchet_path.read_text(encoding="utf-8") != bad_ratchet or \
                risk_path.read_text(encoding="utf-8") != bad_risk:
            print(f"self-test FAILED: invalid input not refused without writes: "
                  f"{update_errors}")
            return 1
        write_risk(base_risk)

        result_spec = root / SPEC_ROOT / "core/result/spec.md"
        saved_spec = result_spec.read_text(encoding="utf-8")
        result_spec.write_text(
            saved_spec + "#### Scenario: Success is representable\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        duplicate = (
            "scenario: duplicate scenario heading "
            "core/result#Success is representable (2 occurrences)")
        if duplicate not in errors:
            print(f"self-test FAILED: duplicate heading not rejected: {errors}")
            return 1
        result_spec.write_text(saved_spec, encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if any("duplicate scenario heading" in error for error in errors):
            print(f"self-test FAILED: restored fixture still reports duplicate: {errors}")
            return 1

        py_test = root / "tests/core/core_py_test.py"
        py_test.write_text(
            "# @scenario core/result#Conflict has stable value and naming\n",
            encoding="utf-8")
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if errors or abs(share - 80.0) > 1e-9 or not any(
                row[3] == "tests/core/core_py_test.py" and
                row[2] == "nexigen_core_py_test" for row in rows):
            print(f"self-test FAILED: Python test annotation not accepted: "
                  f"errors={errors} share={share}")
            return 1
        py_test.unlink()

        demo_dir = root / "tools" / "nexigen-demo" / "tests"
        demo_dir.mkdir(parents=True)
        demo_test = demo_dir / "demo_test.cpp"
        demo_test.write_text(
            "// @scenario canopen/decoders#Decode tests run without a viewer\n"
            "void test() {}\n",
            encoding="utf-8")
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if errors or abs(share - 80.0) > 1e-9 or not any(
                row[3] == "tools/nexigen-demo/tests/demo_test.cpp" and
                row[2] == "nexigen_demo_tests" for row in rows):
            print(f"self-test FAILED: tool-local test annotation not accepted: "
                  f"errors={errors} share={share}")
            return 1
        demo_test.unlink()

        top_spec = root / SPEC_ROOT / "packaging"
        top_spec.mkdir(parents=True)
        (top_spec / "spec.md").write_text(
            "# spec\n#### Scenario: Tools are installed\n", encoding="utf-8")
        packaging_tests = root / "tests" / "packaging"
        packaging_tests.mkdir(parents=True)
        packaging_test = packaging_tests / "contract_test.py"
        packaging_test.write_text(
            "# @scenario packaging#Tools are installed\n", encoding="utf-8")
        write_risk({**base_risk, "packaging": ("standard", 100.0)})
        rows, errors, _share, _stats, _ratchet = evaluate(
            root, check=False, today=FIXTURE_TODAY)
        if errors or not any(row[0] == "packaging" and
                             row[1] == "Tools are installed" and
                             row[2] == "nexigen_packaging_tests" for row in rows):
            print(f"self-test FAILED: top-level capability annotation not accepted: "
                  f"errors={errors} rows={rows}")
            return 1
        packaging_test.unlink()
        packaging_tests.rmdir()
        (top_spec / "spec.md").unlink()
        top_spec.rmdir()
        write_risk(base_risk)

        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Missing scenario\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("unknown scenario" in error for error in errors):
            print(f"self-test FAILED: unknown scenario was accepted: {errors}")
            return 1

        # A scenario declared in an active change delta validates annotations
        # provisionally but is not counted/written until the spec merges.
        write_risk({**base_risk,
                    "core/result": ("standard", 0.0),
                    "canopen/decoders": ("standard", 0.0)})
        active_delta = root / "openspec" / "changes" / "demo-change" / "specs" / "core" / "result" / "spec.md"
        active_delta.parent.mkdir(parents=True)
        active_delta.write_text(
            "# Spec Delta\n\n## ADDED Requirements\n\n### Requirement: Demo\n\n"
            "#### Scenario: Provisional result\n", encoding="utf-8")
        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Provisional result\n", encoding="utf-8")
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if errors or abs(share - 40.0) > 1e-9 or any(
                row[1] == "Provisional result" for row in rows):
            print(f"self-test FAILED: active-change scenario was counted or rejected: "
                  f"errors={errors} share={share}")
            return 1
        active_delta.unlink()
        (root / "openspec" / "changes" / "demo-change" / "specs" / "core" / "result").rmdir()
        (root / "openspec" / "changes" / "demo-change" / "specs" / "core").rmdir()
        (root / "openspec" / "changes" / "demo-change" / "specs").rmdir()
        (root / "openspec" / "changes" / "demo-change").rmdir()
        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario ghost/capability#Some scenario\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
        if not any("unknown capability ghost/capability" in error for error in errors):
            print(f"self-test FAILED: unknown capability was accepted: {errors}")
            return 1
        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Success is representable\nvoid test() {}\n",
            encoding="utf-8")
        write_risk(base_risk)

        _test_static_resolution(root)
        _test_gate_failures(root, ratchet_path, valid_rows)
        _test_ci_evidence(root, traceability)
        _test_tool_local_scanning(root, risk_path, traceability)
        _test_registered_command_scanning(root, risk_path, traceability)
        print("scenario map self-test: resolution, locks, evidence and ratchet checked")
        return 0


def _test_static_resolution(root: Path) -> None:
    scenario_names = [
        "Executable owner", "Script owner", "Nested owner", "Negative owner",
        "Union first", "Union second", "Header owner",
    ]
    capability = "mod/cap"
    spec_dir = root / SPEC_ROOT / capability
    spec_dir.mkdir(parents=True)
    headings = "".join(f"#### Scenario: {name}\n" for name in scenario_names)
    (spec_dir / "spec.md").write_text(f"# spec\n{headings}", encoding="utf-8")
    (root / "tests/mod").mkdir(parents=True)
    (root / "tests/scripts").mkdir(parents=True)
    (root / "tests/neg").mkdir(parents=True)
    (root / "tests/mod/exec.cpp").write_text(
        "// @scenario mod/cap#Executable owner\nvoid test() {}\n", encoding="utf-8")
    (root / "tests/mod/header_test.cpp").write_text(
        '#include "support.hpp"\nvoid test() {}\n', encoding="utf-8")
    (root / "tests/mod/support.hpp").write_text(
        "// @scenario mod/cap#Header owner\n#pragma once\n", encoding="utf-8")
    (root / "tests/scripts/run.sh").write_text(
        "# @scenario mod/cap#Script owner\n", encoding="utf-8")
    (root / "tests/scripts/nested.sh").write_text(
        "# @scenario mod/cap#Nested owner\n", encoding="utf-8")
    (root / "tests/scripts/branch_a.sh").write_text(
        "# @scenario mod/cap#Union first\n", encoding="utf-8")
    (root / "tests/scripts/branch_b.sh").write_text(
        "# @scenario mod/cap#Union second\n", encoding="utf-8")
    (root / "tests/neg/bad.cpp").write_text(
        "// @scenario mod/cap#Negative owner\nint main() { broken }\n", encoding="utf-8")
    (root / "tests/CMakeLists.txt").write_text(
        (root / "tests/CMakeLists.txt").read_text(encoding="utf-8") +
        "add_executable(nexigen_mod_tests mod/exec.cpp)\n"
        "add_test(NAME nexigen_mod_tests COMMAND nexigen_mod_tests)\n"
        "add_test(NAME nexigen_mod_script COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/run.sh)\n"
        "add_test(NAME nexigen_mod_nested COMMAND bash -c "
        "\"${CMAKE_CURRENT_SOURCE_DIR}/scripts/nested.sh --flag\")\n"
        "add_test(NAME nexigen_mod_negative COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/core/negative_compile.sh "
        "${CMAKE_CXX_COMPILER} ${CMAKE_CURRENT_SOURCE_DIR}/neg/bad.cpp)\n"
        "if(MOD_BRANCH)\n"
        "  add_test(NAME nexigen_mod_union COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/branch_a.sh)\n"
        "else()\n"
        "  add_test(NAME nexigen_mod_union COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/branch_b.sh)\n"
        "endif()\n"
        "add_executable(nexigen_mod_header_tests mod/header_test.cpp)\n"
        "add_test(NAME nexigen_mod_header_tests COMMAND nexigen_mod_header_tests)\n",
        encoding="utf-8")
    traceability = root / TRACEABILITY
    traceability.write_text(
        traceability.read_text(encoding="utf-8") +
        "mod/cap\tnexigen_mod_tests,nexigen_mod_script,nexigen_mod_nested,"
        "nexigen_mod_negative,nexigen_mod_union,nexigen_mod_header_tests\t\n",
        encoding="utf-8")
    risk = root / RISK
    risk.write_text(risk.read_text(encoding="utf-8") +
                    "mod/cap\tstandard\t100.0\tfixture risk reason\n",
                    encoding="utf-8")
    rows, errors, share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    owners = {(row[0], row[1]): row[2] for row in rows}
    expected = {
        ("mod/cap", "Executable owner"): "nexigen_mod_tests",
        ("mod/cap", "Script owner"): "nexigen_mod_script",
        ("mod/cap", "Nested owner"): "nexigen_mod_nested",
        ("mod/cap", "Negative owner"): "nexigen_mod_negative",
        ("mod/cap", "Union first"): "nexigen_mod_union",
        ("mod/cap", "Union second"): "nexigen_mod_union",
        ("mod/cap", "Header owner"): "nexigen_mod_header_tests",
    }
    if errors or any(owners.get(key) != value for key, value in expected.items()):
        print(f"self-test FAILED: static resolution mismatch: errors={errors} owners={owners}")
        raise SystemExit(1)

    # Unlisted owner: remove mod_script from the traceability row.
    saved_trace = traceability.read_text(encoding="utf-8")
    traceability.write_text(saved_trace.replace(",nexigen_mod_script", ""), encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if not any("omits owner nexigen_mod_script" in error for error in errors):
        print(f"self-test FAILED: unlisted owner not rejected: {errors}")
        raise SystemExit(1)
    traceability.write_text(saved_trace, encoding="utf-8")

    # Duplicate annotation naming both sources.
    script = root / "tests/scripts/run.sh"
    saved_script = script.read_text(encoding="utf-8")
    script.write_text("# @scenario mod/cap#Executable owner\n", encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if not any("duplicate annotation mod/cap#Executable owner" in error and
               "tests/mod/exec.cpp" in error and "tests/scripts/run.sh" in error
               for error in errors):
        print(f"self-test FAILED: duplicate annotation not rejected: {errors}")
        raise SystemExit(1)
    script.write_text(saved_script, encoding="utf-8")

    # Ambiguous owner: two tests claim the same annotated source.
    cmake = root / "tests/CMakeLists.txt"
    saved_cmake = cmake.read_text(encoding="utf-8")
    cmake.write_text(
        saved_cmake +
        "add_test(NAME nexigen_mod_script_two COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/scripts/run.sh)\n",
        encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if not any("ambiguous annotation owner" in error and
               "mod/cap#Script owner" in error and
               "nexigen_mod_script" in error and "nexigen_mod_script_two" in error
               for error in errors):
        print(f"self-test FAILED: ambiguous owner not rejected: {errors}")
        raise SystemExit(1)
    cmake.write_text(saved_cmake, encoding="utf-8")

    # Unresolved source naming source and line.
    (spec_dir / "spec.md").write_text(
        f"# spec\n{headings}#### Scenario: Orphan scenario\n", encoding="utf-8")
    orphan = root / "tests/orphan.sh"
    orphan.write_text("# @scenario mod/cap#Orphan scenario\n", encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if not any("unresolved annotation source tests/orphan.sh:1" in error and
               "mod/cap#Orphan scenario" in error
               for error in errors):
        print(f"self-test FAILED: unresolved source not rejected: {errors}")
        raise SystemExit(1)
    orphan.unlink()
    (spec_dir / "spec.md").write_text(f"# spec\n{headings}", encoding="utf-8")
    cmake.write_text(saved_cmake, encoding="utf-8")
    traceability.write_text(saved_trace, encoding="utf-8")


def _test_tool_local_scanning(root: Path, risk_path: Path,
                              traceability: Path) -> None:
    capability = "demo/tool"
    names = [
        "Tool source binds uniquely",
        "Tool source ambiguity fails",
        "Tool production source ignored",
        "Unregistered tool source ignored",
    ]
    spec_dir = root / SPEC_ROOT / capability
    spec_dir.mkdir(parents=True)
    headings = "".join(f"#### Scenario: {name}\n" for name in names)
    (spec_dir / "spec.md").write_text(f"# spec\n{headings}", encoding="utf-8")

    demo_dir = root / "tools" / "nexigen-demo"
    demo_cmake = demo_dir / "CMakeLists.txt"
    saved_cmake = demo_cmake.read_text(encoding="utf-8")
    demo_cmake.write_text(
        saved_cmake +
        "add_executable(nexigen_demo_cli_tests demo_cli_test.cpp)\n"
        "add_test(NAME nexigen_demo_cli COMMAND nexigen_demo_cli_tests)\n"
        "add_test(NAME nexigen_demo_shared_a COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n"
        "add_test(NAME nexigen_demo_shared_b COMMAND bash "
        "${CMAKE_CURRENT_SOURCE_DIR}/shared.sh)\n"
        "add_executable(nexigen_demo main.cpp)\n",
        encoding="utf-8")
    unique = demo_dir / "demo_cli_test.cpp"
    unique.write_text(
        "// @scenario demo/tool#Tool source binds uniquely\nvoid test() {}\n",
        encoding="utf-8")
    shared = demo_dir / "shared.sh"
    shared.write_text(
        "# @scenario demo/tool#Tool source ambiguity fails\n", encoding="utf-8")
    production = demo_dir / "main.cpp"
    production.write_text(
        "// @scenario demo/tool#Tool production source ignored\nint main() {}\n",
        encoding="utf-8")
    unregistered = demo_dir / "unregistered.cpp"
    unregistered.write_text(
        "// @scenario demo/tool#Unregistered tool source ignored\n", encoding="utf-8")

    saved_risk = risk_path.read_text(encoding="utf-8")
    risk_path.write_text(
        saved_risk + f"{capability}\tstandard\t0.0\tfixture risk reason\n",
        encoding="utf-8")
    saved_traceability = traceability.read_text(encoding="utf-8")
    traceability.write_text(
        saved_traceability +
        f"{capability}\tnexigen_demo_cli,nexigen_demo_shared_a,"
        "nexigen_demo_shared_b\t\n",
        encoding="utf-8")

    rows, errors, _share, _stats, _ratchet = evaluate(
        root, check=False, today=FIXTURE_TODAY)
    owners = {(row[0], row[1]): (row[2], row[3]) for row in rows}
    if owners.get((capability, "Tool source binds uniquely")) != (
            "nexigen_demo_cli", "tools/nexigen-demo/demo_cli_test.cpp"):
        print(f"self-test FAILED: unique tool-local owner not bound: {owners}")
        raise SystemExit(1)
    if (capability, "Tool production source ignored") in owners or \
            (capability, "Unregistered tool source ignored") in owners:
        print(f"self-test FAILED: non-test tool source counted: {owners}")
        raise SystemExit(1)
    if not any("ambiguous annotation owner" in error and
               "demo/tool#Tool source ambiguity fails" in error and
               "tools/nexigen-demo/shared.sh" in error and
               "nexigen_demo_shared_a" in error and
               "nexigen_demo_shared_b" in error
               for error in errors):
        print(f"self-test FAILED: ambiguous tool-local owner not rejected: {errors}")
        raise SystemExit(1)
    if any("Tool production source ignored" in error or
           "Unregistered tool source ignored" in error for error in errors):
        print(f"self-test FAILED: non-test tool source raised an error: {errors}")
        raise SystemExit(1)

    for path in (unique, shared, production, unregistered):
        path.unlink()
    demo_cmake.write_text(saved_cmake, encoding="utf-8")
    (spec_dir / "spec.md").unlink()
    spec_dir.rmdir()
    risk_path.write_text(saved_risk, encoding="utf-8")
    traceability.write_text(saved_traceability, encoding="utf-8")


def _test_registered_command_scanning(root: Path, risk_path: Path,
                                      traceability: Path) -> None:
    capability = "demo/gate"
    names = ["Gate selftest binds", "Scanner source ignored"]
    spec_dir = root / SPEC_ROOT / capability
    spec_dir.mkdir(parents=True)
    headings = "".join(f"#### Scenario: {name}\n" for name in names)
    (spec_dir / "spec.md").write_text(f"# spec\n{headings}", encoding="utf-8")
    (root / "cmake").mkdir(parents=True, exist_ok=True)
    gate = root / "cmake" / "check_demo.py"
    gate.write_text(
        "# @scenario demo/gate#Gate selftest binds\n"
        "print('ok')\n", encoding="utf-8")
    scanner = root / "cmake" / "gen_scenario_map.py"
    scanner.write_text(
        "# @scenario demo/gate#Scanner source ignored\n", encoding="utf-8")
    tests_cmake = root / "tests" / "CMakeLists.txt"
    saved_cmake = tests_cmake.read_text(encoding="utf-8")
    tests_cmake.write_text(
        saved_cmake +
        "add_test(NAME nexigen_demo_gate_selftest COMMAND python3 "
        "${CMAKE_SOURCE_DIR}/cmake/check_demo.py --self-test)\n"
        "add_test(NAME nexigen_demo_scanner_selftest COMMAND python3 "
        "${CMAKE_SOURCE_DIR}/cmake/gen_scenario_map.py --self-test)\n",
        encoding="utf-8")
    saved_risk = risk_path.read_text(encoding="utf-8")
    risk_path.write_text(
        saved_risk + f"{capability}\tstandard\t0.0\tfixture risk reason\n",
        encoding="utf-8")
    saved_traceability = traceability.read_text(encoding="utf-8")
    traceability.write_text(
        saved_traceability +
        f"{capability}\tnexigen_demo_gate_selftest,nexigen_demo_scanner_selftest\t\n",
        encoding="utf-8")
    rows, errors, _share, _stats, _ratchet = evaluate(
        root, check=False, today=FIXTURE_TODAY)
    owners = {(row[0], row[1]): (row[2], row[3]) for row in rows}
    if owners.get((capability, "Gate selftest binds")) != (
            "nexigen_demo_gate_selftest", "cmake/check_demo.py"):
        print(f"self-test FAILED: registered gate selftest not bound: {owners}")
        raise SystemExit(1)
    if (capability, "Scanner source ignored") in owners:
        print(f"self-test FAILED: scanner source fixture was scanned: {owners}")
        raise SystemExit(1)
    gate.unlink()
    scanner.unlink()
    tests_cmake.write_text(saved_cmake, encoding="utf-8")
    (spec_dir / "spec.md").unlink()
    spec_dir.rmdir()
    risk_path.write_text(saved_risk, encoding="utf-8")
    traceability.write_text(saved_traceability, encoding="utf-8")


def _test_gate_failures(root: Path, ratchet_path: Path, valid_rows: list[str]) -> None:
    output = root / DEFAULT_OUTPUT
    ratchet_path.write_text(
        "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n" +
        "".join(row + "\n" for row in valid_rows), encoding="utf-8")
    rows, errors, _share, _stats, _ratchet = run_gate(root, output, check=False, today=FIXTURE_TODAY)
    if errors or not output.is_file():
        print(f"self-test FAILED: write mode did not generate map: {errors}")
        raise SystemExit(1)
    original = output.read_text(encoding="utf-8")
    lines = original.splitlines()
    if len(lines) < 3:
        print("self-test FAILED: fixture map unexpectedly short")
        raise SystemExit(1)
    cells = lines[1].split("\t")
    cells[2] = "nexigen_wrong_tests"
    stale = "\n".join([lines[0], "\t".join(cells), *lines[2:]]) + "\n"
    output.write_text(stale, encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = run_gate(root, output, check=True, today=FIXTURE_TODAY)
    if not any("changed row" in error and "1" in error for error in errors):
        print(f"self-test FAILED: stale map drift not reported with count: {errors}")
        raise SystemExit(1)
    if output.read_text(encoding="utf-8") != stale:
        print("self-test FAILED: --check rewrote the scenario map")
        raise SystemExit(1)
    output.unlink()
    _rows, errors, _share, _stats, _ratchet = run_gate(root, output, check=True, today=FIXTURE_TODAY)
    if not any("missing" in error for error in errors) or output.exists():
        print(f"self-test FAILED: missing map not handled read-only: {errors}")
        raise SystemExit(1)

    output.write_text("sentinel\n", encoding="utf-8")
    core_test = root / "tests/core/core_test.cpp"
    saved = core_test.read_text(encoding="utf-8")
    core_test.write_text("// @scenario core/result#Missing scenario\n", encoding="utf-8")
    rows, errors, _share, _stats, _ratchet = run_gate(root, output, check=False, today=FIXTURE_TODAY)
    if not errors or output.read_text(encoding="utf-8") != "sentinel\n":
        print(f"self-test FAILED: write mode mutated map despite errors: {errors}")
        raise SystemExit(1)
    core_test.write_text(saved, encoding="utf-8")
    output.unlink()


def _test_ci_evidence(root: Path, traceability: Path) -> None:
    workflows = root / ".github/workflows"
    workflows.mkdir(parents=True)
    (workflows / "ci.yml").write_text(
        "name: CI\njobs:\n"
        "  clang:\n"
        "    steps:\n"
        "      - run: ./tests/packaging/smoke_test.sh build/clang\n"
        "  com:\n"
        "    steps:\n"
        "      - run: |\n"
        "          ./tests/packaging/smoke_test.sh build/com\n",
        encoding="utf-8")
    registry = root / ci_evidence.DEFAULT_REGISTRY
    registry.write_text(
        "# id\tworkflow\tjob\tpath\n"
        "packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh\n"
        "packaging-smoke\tci.yml\tcom\ttests/packaging/smoke_test.sh\n",
        encoding="utf-8")
    spec = root / SPEC_ROOT / "packaging"
    spec.mkdir(parents=True)
    (spec / "spec.md").write_text(
        "# spec\n#### Scenario: Smoke is run in CI\n", encoding="utf-8")
    risk = root / RISK
    saved_risk = risk.read_text(encoding="utf-8")
    risk.write_text(saved_risk + "packaging\tstandard\t100.0\tfixture risk reason\n",
                    encoding="utf-8")
    packaging = root / "tests/packaging"
    packaging.mkdir(parents=True)
    smoke = packaging / "smoke_test.sh"
    smoke.write_text("# @scenario packaging#Smoke is run in CI\n", encoding="utf-8")
    saved_trace = traceability.read_text(encoding="utf-8")
    traceability.write_text(
        saved_trace.replace("packaging\tnexigen_packaging_tests\t",
                            "packaging\tnexigen_packaging_tests,ci:packaging-smoke\t"),
        encoding="utf-8")
    rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if errors or not any(row[1] == "Smoke is run in CI" and
                         row[2] == "ci:packaging-smoke" for row in rows):
        print(f"self-test FAILED: valid ci evidence not accepted: errors={errors} rows={rows}")
        raise SystemExit(1)
    registry.write_text(
        "# id\tworkflow\tjob\tpath\n"
        "packaging-smoke\tci.yml\tmissing\ttests/packaging/smoke_test.sh\n",
        encoding="utf-8")
    _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False, today=FIXTURE_TODAY)
    if not any("ci-evidence" in error and "packaging-smoke" in error and
               "ci.yml" in error and "missing" in error for error in errors):
        print(f"self-test FAILED: invalid ci evidence row not rejected: {errors}")
        raise SystemExit(1)
    smoke.unlink()
    registry.unlink()
    (spec / "spec.md").unlink()
    spec.rmdir()
    packaging.rmdir()
    risk.write_text(saved_risk, encoding="utf-8")
    traceability.write_text(saved_trace, encoding="utf-8")


def _cli_today(text: str) -> _dt.date:
    day = _parse_iso_date(text)
    if day is None:
        raise argparse.ArgumentTypeError("--today must be YYYY-MM-DD")
    return day


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--update-floors", action="store_true",
                        help="raise stale floors in quality/ratchet.tsv and "
                             "quality/traceability-risk.tsv to truncated measured shares")
    parser.add_argument("--today", type=_cli_today, default=_dt.date.today(),
                        metavar="YYYY-MM-DD",
                        help="override the target-date clock for deterministic checks")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if args.check and args.update_floors:
        parser.error("--check and --update-floors cannot be combined")
    root = Path(args.root).resolve()
    if args.update_floors:
        changed_ratchet, changed_risk, errors = update_floors(root, args.today)
        if errors:
            for message in errors:
                print(message)
            print(f"scenario: {len(errors)} violation(s)")
            return 1
        print(f"scenario: update-floors updated {changed_ratchet} "
              f"traceability.scenario row(s) and {changed_risk} risk floor row(s)")
        return 0
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    rows, errors, share, stats, ratchet_rows = run_gate(
        root, output, args.check, args.today)
    if args.check and ratchet_rows:
        for scope, (floor, target, _date) in ratchet_rows.items():
            if scope == "-":
                measured = share
            elif scope in stats:
                measured = stats[scope][2]
            else:
                continue
            print(f"scenario: scope {scope} share {measured:.2f}% floor {floor:.2f}% "
                  f"target {target:.2f}%")
    if errors:
        for message in errors:
            print(message)
        print(f"scenario: {len(errors)} violation(s)")
        return 1
    below_floor = sum(
        1 for message in errors
        if re.match(r"scenario: capability .+ bound share .+ is below floor ", message))
    tier_critical = stats.get("tier:critical", (0, 0, 0.0))[2]
    tier_standard = stats.get("tier:standard", (0, 0, 0.0))[2]
    tier_low = stats.get("tier:low", (0, 0, 0.0))[2]
    print(f"scenario: {len(rows)} bound scenario(s), share {share:.2f}%, "
          f"tier:critical {tier_critical:.2f}%, tier:standard {tier_standard:.2f}%, "
          f"tier:low {tier_low:.2f}%, capabilities_below_floor {below_floor} -> {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
