#!/usr/bin/env python3
"""Enforce the build-mode-wide RTTI policy (ADR 0048).

Two checks share this script:

* Production source scan (default, and always alongside a compile-command
  check): tracked C++ sources under `include/`, `src/`, `tools/`, `examples/`
  and `benchmarks/` must not use `typeid`, `dynamic_cast`, `type_info`,
  `bad_cast`, `bad_typeid` or `#include <typeinfo>`/`"typeinfo"`. Comments and
  string/char/raw literals are ignored. A line may opt out with a
  `// NX_ALLOW_RTTI <non-empty reason>` marker. `tests/` trees are excluded so
  ABI pins and negative probes can use `typeid` under the build-mode flag.
* Compile-command mode check (`--compile-commands PATH --expect-rtti ON|OFF`):
  every project compile command under `include/`, `src/`, `tests/`, `tools/`,
  `examples/` or `benchmarks/` (build/_deps/third-party entries excluded) must
  carry `-frtti` with no `-fno-rtti` for COM ON, or `-fno-rtti` with no
  `-frtti` for COM OFF. At least one project translation unit must be checked.

Usage:
  check_rtti_policy.py [--root DIR]
  check_rtti_policy.py [--root DIR] --compile-commands PATH --expect-rtti ON|OFF
  check_rtti_policy.py --self-test
"""

from __future__ import annotations

import argparse
import json
import re
import shlex
import subprocess
import sys
import tempfile
from pathlib import Path

PRODUCTION_ROOTS = ("include", "src", "tools", "examples", "benchmarks")
COMPILE_ROOTS = ("include", "src", "tests", "tools", "examples", "benchmarks")
SOURCE_SUFFIXES = {".h", ".hh", ".hpp", ".hxx", ".cc", ".cpp", ".cxx"}
SKIP_COMPONENTS = {".git", "_deps", "third_party", "external"}
SOURCE_SKIP_COMPONENTS = SKIP_COMPONENTS | {"tests"}

IDENTIFIER_PATTERN = re.compile(
    r"\b(typeid|dynamic_cast|type_info|bad_cast|bad_typeid)\b")
INCLUDE_ANGLE = re.compile(r"#\s*include\s*<\s*typeinfo\s*>")
INCLUDE_QUOTE_ORIGINAL = re.compile(r'^\s*#\s*include\s*"\s*typeinfo\s*"')
INCLUDE_DIRECTIVE = re.compile(r"^\s*#\s*include\b")
ALLOW_MARKER = re.compile(r"//\s*NX_ALLOW_RTTI\b(.*)")
HEX_DIGITS = "0123456789abcdefABCDEF"


class UsageError(ValueError):
    """Raised for invalid CLI inputs or unreadable compile_commands input."""


def is_digit_separator(text: str, index: int) -> bool:
    """True for a C++14 digit separator (``1'000``, ``0xA'B``)."""
    if index == 0 or index + 1 >= len(text):
        return False
    return text[index - 1] in HEX_DIGITS and text[index + 1] in HEX_DIGITS


def blank_literals_and_comments(text: str) -> str:
    """Replace comments and literals with spaces while preserving newlines."""
    out = list(text)
    index = 0
    length = len(text)
    while index < length:
        char = text[index]
        nxt = text[index + 1] if index + 1 < length else ""

        if char == "/" and nxt == "/":
            end = text.find("\n", index)
            end = length if end == -1 else end
            for position in range(index, end):
                out[position] = " "
            index = end
            continue

        if char == "/" and nxt == "*":
            end = text.find("*/", index + 2)
            end = length if end == -1 else end + 2
            for position in range(index, end):
                if out[position] != "\n":
                    out[position] = " "
            index = end
            continue

        if char == "R" and nxt == '"':
            open_paren = text.find("(", index + 2)
            if open_paren != -1:
                delimiter = text[index + 2 : open_paren]
                closing = ")" + delimiter + '"'
                end = text.find(closing, open_paren + 1)
                end = length if end == -1 else end + len(closing)
                for position in range(index, end):
                    if out[position] != "\n":
                        out[position] = " "
                index = end
                continue

        if char == "'" and is_digit_separator(text, index):
            index += 1
            continue

        if char in {'"', "'"}:
            quote = char
            position = index + 1
            while position < length:
                if text[position] == "\\":
                    position += 2
                    continue
                if text[position] == quote:
                    position += 1
                    break
                position += 1
            for blank in range(index, min(position, length)):
                if out[blank] != "\n":
                    out[blank] = " "
            index = position
            continue

        index += 1
    return "".join(out)


def has_allow_marker(line: str) -> bool:
    """True when the line carries `// NX_ALLOW_RTTI` with a non-empty reason."""
    match = ALLOW_MARKER.search(line)
    return match is not None and bool(match.group(1).strip())


def find_in_text(text: str) -> list[tuple[int, str]]:
    """(line, detail) for every forbidden RTTI construct in one source text."""
    stripped = blank_literals_and_comments(text)
    original_lines = text.splitlines()
    stripped_lines = stripped.splitlines()
    found: list[tuple[int, str]] = []
    for index, original in enumerate(original_lines):
        line_number = index + 1
        if has_allow_marker(original):
            continue
        code_line = stripped_lines[index] if index < len(stripped_lines) else ""
        if INCLUDE_ANGLE.search(code_line):
            found.append((line_number, "#include <typeinfo>"))
        elif INCLUDE_QUOTE_ORIGINAL.search(original) and INCLUDE_DIRECTIVE.match(
                code_line):
            found.append((line_number, '#include "typeinfo"'))
        for match in IDENTIFIER_PATTERN.finditer(code_line):
            found.append((line_number, match.group(1)))
    return found


def has_skipped_component(parts: tuple[str, ...], skipped: set[str]) -> bool:
    for part in parts:
        if part.startswith("build") or part in skipped:
            return True
    return False


def is_production_path(relative: str) -> bool:
    parts = Path(relative).parts
    if not parts or parts[0] not in PRODUCTION_ROOTS:
        return False
    if has_skipped_component(parts, SOURCE_SKIP_COMPONENTS):
        return False
    return Path(relative).suffix in SOURCE_SUFFIXES


def tracked_production_sources(root: Path) -> list[Path]:
    try:
        result = subprocess.run(
            ["git", "ls-files", "-z", "--cached", "--others",
             "--exclude-standard"],
            cwd=root,
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
        )
    except (OSError, subprocess.CalledProcessError):
        sources: list[Path] = []
        for production_root in PRODUCTION_ROOTS:
            directory = root / production_root
            if not directory.is_dir():
                continue
            for path in directory.rglob("*"):
                if path.is_file() and is_production_path(
                        path.relative_to(root).as_posix()):
                    sources.append(path)
        return sorted(sources)
    names = [name for name in result.stdout.decode("utf-8").split("\0") if name]
    return [
        root / name
        for name in names
        if is_production_path(name)
    ]


def scan_sources(root: Path) -> list[tuple[str, int, str]]:
    violations: list[tuple[str, int, str]] = []
    for path in tracked_production_sources(root):
        try:
            text = path.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError):
            continue
        try:
            relative = path.relative_to(root).as_posix()
        except ValueError:
            relative = path.as_posix()
        for line_number, detail in find_in_text(text):
            violations.append((relative, line_number, detail))
    return violations


def _entry_tokens(entry: dict) -> list[str]:
    arguments = entry.get("arguments")
    if isinstance(arguments, list) and all(isinstance(item, str)
                                            for item in arguments):
        return arguments
    command = entry.get("command")
    if isinstance(command, str):
        return shlex.split(command)
    raise UsageError("compile_commands entry has neither arguments nor command")


def check_compile_commands(path: Path, root: Path,
                           expect: str) -> tuple[int, list[str]]:
    """Return (checked project TU count, violation lines) for the mode check."""
    mode = expect.upper()
    if mode not in {"ON", "OFF"}:
        raise UsageError(f"invalid --expect-rtti value {expect!r}; expected ON or OFF")
    try:
        raw = path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read compile_commands file {path}: {error}") from error
    try:
        entries = json.loads(raw)
    except json.JSONDecodeError as error:
        raise UsageError(f"invalid JSON in {path}: {error}") from error
    if not isinstance(entries, list):
        raise UsageError(f"{path}: expected a JSON array of compile commands")

    expected_flag = "-frtti" if mode == "ON" else "-fno-rtti"
    opposite_flag = "-fno-rtti" if mode == "ON" else "-frtti"
    root = root.resolve()
    checked = 0
    violations: list[str] = []
    for entry in entries:
        if not isinstance(entry, dict):
            raise UsageError(f"{path}: compile command entry is not an object")
        file_value = entry.get("file")
        if not isinstance(file_value, str) or not file_value:
            raise UsageError(f"{path}: compile command entry has no file")
        tokens = _entry_tokens(entry)
        directory = Path(entry.get("directory", root))
        if not directory.is_absolute():
            directory = root / directory
        file_path = Path(file_value)
        if not file_path.is_absolute():
            file_path = directory / file_path
        resolved = file_path.resolve()
        try:
            relative = resolved.relative_to(root)
        except ValueError:
            continue
        parts = relative.parts
        if not parts or parts[0] not in COMPILE_ROOTS:
            continue
        if has_skipped_component(parts, SKIP_COMPONENTS):
            continue
        checked += 1
        has_expected = expected_flag in tokens
        has_opposite = opposite_flag in tokens
        if has_expected and not has_opposite:
            continue
        present = [flag for flag in ("-frtti", "-fno-rtti") if flag in tokens]
        got = " ".join(present) if present else "no RTTI flag"
        detail = f"expected {expected_flag}, got {got}"
        if has_expected and has_opposite:
            detail += " (both -frtti and -fno-rtti present)"
        elif has_opposite:
            detail += (
                f" (missing {expected_flag}; opposite {opposite_flag} present)")
        elif not has_expected:
            detail += f" (missing {expected_flag})"
        violations.append(f"{relative.as_posix()}: {detail}")
    return checked, violations


def _self_test_source_cases() -> list[str]:
    failures: list[str] = []
    token_cases = {
        "typeid": "void f() { (void)typeid(int); }\n",
        "dynamic_cast": "void f(void* p) { (void)dynamic_cast<int*>(p); }\n",
        "type_info": "std::type_info* p = nullptr;\n",
        "bad_cast": "/* */ void f() { std::bad_cast* p = nullptr; }\n",
        "bad_typeid": "void f() { std::bad_typeid* p = nullptr; }\n",
        '#include <typeinfo>': "#include <typeinfo>\n",
        '#include "typeinfo"': '#include "typeinfo"\n',
    }
    for expected, source in token_cases.items():
        found = find_in_text(source)
        if [detail for _, detail in found] != [expected]:
            failures.append(
                f"token {expected!r}: expected one finding, got {found}")

    invisible_cases = [
        "// typeid dynamic_cast type_info bad_cast bad_typeid\n",
        '// #include <typeinfo>\n',
        '// #include "typeinfo"\n',
        'const char* s = "typeid dynamic_cast type_info";\n',
        'const char* s = "#include <typeinfo>";\n',
        'const char* s = "#include \\"typeinfo\\"";\n',
        'int c = \'x\';\n',
        'auto s = R"(typeid dynamic_cast #include <typeinfo> #include "typeinfo")";\n',
    ]
    for source in invisible_cases:
        found = find_in_text(source)
        if found:
            failures.append(f"literals/comments should be invisible: {found}")

    # A multi-line raw literal that looks like a quoted include stays hidden.
    raw_include = 'auto s = R"(\n#include "typeinfo"\ntypeid\n)";\n'
    if find_in_text(raw_include):
        failures.append(
            f"raw literal include should be invisible: {find_in_text(raw_include)}")

    allow_cases = [
        ("void f() { (void)typeid(int); } // NX_ALLOW_RTTI reviewed ABI pin\n", False),
        ("#include <typeinfo> // NX_ALLOW_RTTI\n", True),
        ("void f() { (void)typeid(int); }\n", True),
    ]
    for source, should_fail in allow_cases:
        found = find_in_text(source)
        if bool(found) != should_fail:
            failures.append(
                f"allow marker case expected fail={should_fail}, got {found}")

    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        (root / "include").mkdir()
        (root / "src").mkdir()
        (root / "tests").mkdir()
        (root / "examples").mkdir()
        (root / "build").mkdir()
        (root / "include" / "bad.hpp").write_text(
            "void f() { (void)typeid(int); }\n", encoding="utf-8")
        (root / "src" / "ok.cpp").write_text(
            "// typeid\n", encoding="utf-8")
        (root / "tests" / "test.cpp").write_text(
            "void f() { (void)typeid(int); }\n", encoding="utf-8")
        (root / "build" / "gen.cpp").write_text(
            "void f() { (void)typeid(int); }\n", encoding="utf-8")
        violations = scan_sources(root)
        if [entry[0] for entry in violations] != ["include/bad.hpp"]:
            failures.append(
                f"source root filtering failed: got {violations}")
    return failures


def _write_compile_commands(path: Path, entries: list[dict]) -> None:
    path.write_text(json.dumps(entries), encoding="utf-8")


def _self_test_compile_cases() -> list[str]:
    failures: list[str] = []
    with tempfile.TemporaryDirectory() as temporary:
        workspace = Path(temporary)
        root = workspace / "project"
        for directory in ("include", "src", "tests", "tools", "examples",
                          "benchmarks"):
            (root / directory).mkdir(parents=True)
        db = workspace / "compile_commands.json"

        def entry(relative: str, flags: list[str]) -> dict:
            return {
                "directory": str(root),
                "file": str(root / relative),
                "arguments": ["c++", *flags, "-c", str(root / relative)],
            }

        ok_on = [entry("src/a.cpp", ["-frtti"]),
                 entry("tests/t.cpp", ["-frtti"])]
        _write_compile_commands(db, ok_on)
        checked, violations = check_compile_commands(db, root, "ON")
        if checked != 2 or violations:
            failures.append(f"ON success case failed: {checked}, {violations}")

        ok_off = [entry("include/h.hpp", ["-fno-rtti"]),
                  entry("src/a.cpp", ["-fno-rtti"]),
                  entry("tools/t.cpp", ["-fno-rtti"])]
        _write_compile_commands(db, ok_off)
        checked, violations = check_compile_commands(db, root, "OFF")
        if checked != 3 or violations:
            failures.append(f"OFF success case failed: {checked}, {violations}")

        command_entry = {
            "directory": str(root),
            "file": str(root / "src" / "a.cpp"),
            "command": "c++ -O2 -frtti -c src/a.cpp",
        }
        _write_compile_commands(db, [command_entry])
        checked, violations = check_compile_commands(db, root, "ON")
        if checked != 1 or violations:
            failures.append(f"command-form success failed: {checked}, {violations}")

        failure_cases = [
            ("wrong flag", ["-Wall"], "ON", {"missing -frtti"}, 1),
            ("opposite flag", ["-fno-rtti"], "ON", {"missing -frtti", "-fno-rtti"}, 1),
            ("wrong OFF flag", ["-frtti"], "OFF", {"missing -fno-rtti", "-frtti"}, 1),
            ("both flags", ["-frtti", "-fno-rtti"], "ON",
             {"both -frtti and -fno-rtti present"}, 1),
        ]
        for label, flags, mode, expected_parts, count in failure_cases:
            _write_compile_commands(db, [entry("src/a.cpp", flags)])
            checked, violations = check_compile_commands(db, root, mode)
            if checked != count or len(violations) != 1:
                failures.append(f"{label}: expected one violation, got {violations}")
                continue
            line = violations[0]
            if not line.startswith("src/a.cpp: expected -f"):
                failures.append(f"{label}: violation does not name file/flag: {line}")
            for part in expected_parts:
                if part not in line:
                    failures.append(f"{label}: expected {part!r} in {line!r}")

        # Missing flag with no opposite flag present reports "no RTTI flag".
        _write_compile_commands(db, [entry("src/a.cpp", ["-Wall"])])
        _, violations = check_compile_commands(db, root, "OFF")
        if len(violations) != 1 or "no RTTI flag" not in violations[0]:
            failures.append(f"missing flag wording failed: {violations}")

        # Empty project set: zero entries checked and no violations, caller fails.
        _write_compile_commands(db, [])
        checked, violations = check_compile_commands(db, root, "ON")
        if checked != 0 or violations:
            failures.append(f"empty project set case failed: {checked}, {violations}")

        # Non-project paths are ignored: system, _deps, build trees, outside root.
        ignored_entries = [
            entry("build/_deps/third.cpp", []),
            {
                "directory": str(root),
                "file": str(root / "build-matrix" / "gen.cpp"),
                "arguments": ["c++", "-c", "gen.cpp"],
            },
            entry("src/../build/x.cpp", []),
            {
                "directory": str(workspace),
                "file": str(workspace / "outside.cpp"),
                "arguments": ["c++", "-c", "outside.cpp"],
            },
            entry("src/a.cpp", ["-fno-rtti"]),
        ]
        _write_compile_commands(db, ignored_entries)
        checked, violations = check_compile_commands(db, root, "OFF")
        if checked != 1 or violations:
            failures.append(
                f"path filtering case failed: checked={checked}, {violations}")

        # Malformed JSON is a usage error.
        db.write_text("{not json", encoding="utf-8")
        try:
            check_compile_commands(db, root, "ON")
        except UsageError:
            pass
        else:
            failures.append("malformed JSON did not raise UsageError")
    return failures


def self_test() -> int:
    failures = _self_test_source_cases() + _self_test_compile_cases()
    if failures:
        for failure in failures:
            print(f"self-test FAIL: {failure}")
        return 1
    print(
        "rtti-policy self-test: ok (tokens, includes, literals, allow marker, "
        "roots, compile modes, path filtering, malformed JSON)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root",
        default=".",
        help="repository root to scan (default: current directory)",
    )
    parser.add_argument(
        "--compile-commands",
        default="",
        help="path to compile_commands.json for the build-mode check",
    )
    parser.add_argument(
        "--expect-rtti",
        default="",
        help="expected RTTI mode for --compile-commands: ON or OFF",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="run the embedded fixtures instead of scanning a tree",
    )
    args = parser.parse_args()
    if args.self_test:
        return self_test()

    try:
        if args.expect_rtti and not args.compile_commands:
            raise UsageError("--expect-rtti requires --compile-commands")
        if args.compile_commands and not args.expect_rtti:
            raise UsageError("--compile-commands requires --expect-rtti ON|OFF")
        expect_mode = args.expect_rtti.upper()
        if args.expect_rtti and expect_mode not in {"ON", "OFF"}:
            raise UsageError(
                f"invalid --expect-rtti value {args.expect_rtti!r}; expected ON or OFF")

        root = Path(args.root).resolve()
        violations = scan_sources(root)
        if violations:
            for path, line, detail in violations:
                print(f"{path}:{line}: forbidden RTTI construct: {detail}")
            print(
                f"rtti-policy: {len(violations)} forbidden RTTI construct(s) "
                "in production sources (ADR 0048)")
            return 1
        source_count = len(tracked_production_sources(root))
        print(
            f"rtti-policy: production sources are RTTI-free "
            f"({source_count} file(s))")

        if args.compile_commands:
            database = Path(args.compile_commands)
            checked, violations = check_compile_commands(
                database, root, expect_mode)
            if not checked:
                print(
                    f"rtti-policy: no project translation units found in "
                    f"{database} (--expect-rtti {expect_mode})")
                return 1
            if violations:
                for violation in violations:
                    print(violation)
                print(
                    f"rtti-policy: {len(violations)} compile command(s) do not "
                    f"match expected RTTI mode {expect_mode}")
                return 1
            flag = "-frtti" if expect_mode == "ON" else "-fno-rtti"
            print(
                f"rtti-policy: checked {checked} project translation unit(s) "
                f"with expected mode {expect_mode} ({flag})")
    except UsageError as error:
        print(f"rtti-policy: error: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
