#!/usr/bin/env python3
"""Compiler-free CTest scheduling policy gate (ADR 0080).

`RUN_SERIAL TRUE` gives a test exclusive access to the whole machine, so it is
reserved for tests whose contract asserts wall-clock/latency/affinity isolation.
Those tests are declared through `nexigen_test_exclusive(...)` and listed with
a reason in `quality/run-serial-allowlist.tsv`. Every other scheduling property
uses `nexigen_test_mutual_exclusion(...)` (RESOURCE_LOCK only).

Usage:
    check_test_scheduling.py [--root DIR] [--self-test]

Exit codes:
    0  policy satisfied (or self-test passed)
    1  policy violation
    2  malformed input / missing repository files
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

ALLOWLIST = "quality/run-serial-allowlist.tsv"
HELPER = "cmake/TestScheduling.cmake"
HEADER = "# test\treason"
SKIP_DIRS = {
    ".git", ".venv-tidy", ".opencode", ".pytest_cache", ".nexigen-run",
    "graphify-out", "html", "openspec", "docs", "logs", "_deps",
    "third_party", "external",
}
ADD_TEST = re.compile(r"add_test\s*\(\s*NAME\s+([A-Za-z0-9_.+-]+)")
EXCLUSIVE_CALL = re.compile(r"nexigen_test_exclusive\s*\(([^)]*)\)")
MUTUAL_CALL = re.compile(r"nexigen_test_mutual_exclusion\s*\(([^)]*)\)")
RUN_SERIAL = re.compile(r"\bRUN_SERIAL\s+TRUE\b")
SET_PROPS = re.compile(r"set_tests_properties\s*\(\s*([^\s)]+)")


class PolicyError(ValueError):
    """Malformed scheduling policy input."""


def _cmake_files(root: Path) -> list[Path]:
    files: list[Path] = []
    for path in sorted(root.rglob("CMakeLists.txt")):
        if any(part in SKIP_DIRS or part.startswith("build")
               for part in path.relative_to(root).parts[:-1]):
            continue
        files.append(path)
    cmake_dir = root / "cmake"
    if cmake_dir.is_dir():
        for path in sorted(cmake_dir.glob("*.cmake")):
            files.append(path)
    return files


def _strip_cmake_comments(text: str) -> str:
    lines: list[str] = []
    for line in text.splitlines():
        in_quote = False
        escaped = False
        cut = len(line)
        for index, char in enumerate(line):
            if escaped:
                escaped = False
                continue
            if char == "\\":
                escaped = True
                continue
            if char == '"':
                in_quote = not in_quote
                continue
            if char == "#" and not in_quote:
                cut = index
                break
        lines.append(line[:cut])
    return "\n".join(lines)


def parse_allowlist(path: Path) -> dict[str, str]:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise PolicyError(f"{path}: cannot read allowlist: {error}") from error
    rows: dict[str, str] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if not header_seen:
            if raw != HEADER:
                raise PolicyError(
                    f"{path}:{number}: expected header {HEADER!r}, got {raw!r}")
            header_seen = True
            continue
        if raw.startswith("#"):
            raise PolicyError(f"{path}:{number}: unexpected comment after header")
        cells = raw.split("\t")
        if len(cells) != 2:
            raise PolicyError(
                f"{path}:{number}: expected 2 tab-separated fields, got {len(cells)}")
        test, reason = cells
        if not test or not reason.strip():
            raise PolicyError(
                f"{path}:{number}: test and non-empty reason are required")
        if test in rows:
            raise PolicyError(f"{path}:{number}: duplicate test {test}")
        rows[test] = reason
    if not header_seen:
        raise PolicyError(f"{path}: missing header {HEADER!r}")
    return rows


def _tokens(call_args: str) -> list[str]:
    return [token for token in call_args.split() if token]


def check(root: Path) -> list[str]:
    errors: list[str] = []
    allowlist_path = root / ALLOWLIST
    helper_path = root / HELPER
    if not helper_path.is_file():
        return [f"{HELPER}: scheduling helper file is missing"]
    try:
        allowlist = parse_allowlist(allowlist_path)
    except PolicyError as error:
        return [str(error)]

    helper_text = helper_path.read_text(encoding="utf-8")
    helper_code = _strip_cmake_comments(helper_text)
    if not re.search(r"function\s*\(\s*nexigen_test_mutual_exclusion\b", helper_code):
        errors.append(f"{HELPER}: missing nexigen_test_mutual_exclusion function")
    if not re.search(r"function\s*\(\s*nexigen_test_exclusive\b", helper_code):
        errors.append(f"{HELPER}: missing nexigen_test_exclusive function")
    mutual_match = re.search(
        r"function\s*\(\s*nexigen_test_mutual_exclusion\b(.*?)endfunction",
        helper_code, re.DOTALL)
    if mutual_match:
        body = mutual_match.group(1)
        if "RESOURCE_LOCK" not in body or "nexigen-heavy-com" not in body:
            errors.append(
                f"{HELPER}: mutual-exclusion helper must set RESOURCE_LOCK nexigen-heavy-com")
        if RUN_SERIAL.search(body):
            errors.append(
                f"{HELPER}: mutual-exclusion helper must not set RUN_SERIAL")
    exclusive_match = re.search(
        r"function\s*\(\s*nexigen_test_exclusive\b(.*?)endfunction",
        helper_code, re.DOTALL)
    if exclusive_match:
        body = exclusive_match.group(1)
        if "RESOURCE_LOCK" not in body or "nexigen-heavy-com" not in body:
            errors.append(
                f"{HELPER}: exclusive helper must set RESOURCE_LOCK nexigen-heavy-com")
        if not RUN_SERIAL.search(body):
            errors.append(
                f"{HELPER}: exclusive helper must set RUN_SERIAL TRUE")

    registered: set[str] = set()
    exclusive_calls: dict[str, str] = {}
    mutual_calls: dict[str, str] = {}
    for path in _cmake_files(root):
        rel = path.relative_to(root).as_posix()
        text = path.read_text(encoding="utf-8")
        code = _strip_cmake_comments(text)
        for match in ADD_TEST.finditer(code):
            registered.add(match.group(1))
        for match in EXCLUSIVE_CALL.finditer(code):
            for name in _tokens(match.group(1)):
                if name in exclusive_calls:
                    errors.append(
                        f"{rel}: duplicate exclusive scheduling for {name} "
                        f"(also in {exclusive_calls[name]})")
                exclusive_calls[name] = rel
        for match in MUTUAL_CALL.finditer(code):
            for name in _tokens(match.group(1)):
                mutual_calls[name] = rel
        if rel != HELPER and RUN_SERIAL.search(code):
            statement = SET_PROPS.search(code)
            if statement:
                errors.append(
                    f"{rel}: raw RUN_SERIAL assignment for {statement.group(1)} "
                    f"outside {HELPER}; use nexigen_test_exclusive")
            else:
                errors.append(
                    f"{rel}: raw RUN_SERIAL assignment outside {HELPER}")

    for name, rel in sorted(exclusive_calls.items()):
        if name not in allowlist:
            errors.append(
                f"{rel}: unlisted exclusive test {name} (add a reason to {ALLOWLIST})")
        if name not in registered:
            errors.append(f"{rel}: exclusive test {name} has no add_test(NAME ...) registration")
    for name in sorted(allowlist):
        if name not in exclusive_calls:
            errors.append(
                f"{ALLOWLIST}: stale allowlist row {name} (not assigned via nexigen_test_exclusive)")
        if name not in registered:
            errors.append(f"{ALLOWLIST}: allowlist test {name} is not a registered test")
    for name in sorted(mutual_calls):
        if name in allowlist:
            errors.append(
                f"{mutual_calls[name]}: allowlisted exclusive test {name} "
                "is assigned mutual exclusion instead")
    return errors


def run(root: Path) -> int:
    errors = check(root)
    if errors:
        for error in errors:
            print(f"test-scheduling: {error}")
        return 1
    allowlist = parse_allowlist(root / ALLOWLIST)
    print(f"test-scheduling: ok ({len(allowlist)} exclusive test(s) allowlisted)")
    return 0


def self_test() -> int:
    def write_fixture(root: Path, *, allowlist: str, tests_cmake: str,
                      helper: str | None = None) -> None:
        (root / "quality").mkdir(parents=True)
        (root / "cmake").mkdir()
        (root / "tests").mkdir()
        (root / "examples").mkdir()
        (root / "quality" / "run-serial-allowlist.tsv").write_text(
            allowlist, encoding="utf-8")
        (root / "tests" / "CMakeLists.txt").write_text(tests_cmake, encoding="utf-8")
        (root / "examples" / "CMakeLists.txt").write_text(
            "add_test(NAME ex_ok COMMAND ex_ok)\n"
            "nexigen_test_mutual_exclusion(ex_ok)\n", encoding="utf-8")
        helper_text = helper if helper is not None else (
            "function(nexigen_test_mutual_exclusion)\n"
            "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\")\n"
            "endfunction()\n"
            "function(nexigen_test_exclusive)\n"
            "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\" RUN_SERIAL TRUE)\n"
            "endfunction()\n")
        (root / "cmake" / "TestScheduling.cmake").write_text(helper_text, encoding="utf-8")

    valid_tests = (
        "add_test(NAME timing_test COMMAND timing_test)\n"
        "nexigen_test_exclusive(timing_test)\n"
        "add_test(NAME functional_test COMMAND functional_test)\n"
        "nexigen_test_mutual_exclusion(functional_test)\n")
    valid_allowlist = "# test\treason\n" "timing_test\tstrict latency gate\n"

    cases: list[tuple[str, bool, callable]] = []
    with tempfile.TemporaryDirectory() as temporary:
        base = Path(temporary)

        def case(name: str, allow: str, tests: str, ok: bool,
                 helper: str | None = None) -> bool:
            root = base / name
            root.mkdir()
            write_fixture(root, allowlist=allow, tests_cmake=tests, helper=helper)
            errors = check(root)
            return (not errors) == ok

        cases.append(("valid", case("valid", valid_allowlist, valid_tests, True), True))
        cases.append((
            "raw_run_serial",
            case("raw", valid_allowlist,
                 valid_tests + "set_tests_properties(other PROPERTIES RUN_SERIAL TRUE)\n"
                 "add_test(NAME other COMMAND other)\n", False),
            True))
        cases.append((
            "unlisted_exclusive",
            case("unlisted", valid_allowlist,
                 valid_tests + "add_test(NAME extra COMMAND extra)\n"
                 "nexigen_test_exclusive(extra)\n", False),
            True))
        cases.append((
            "stale_allowlist",
            case("stale", valid_allowlist + "old_test\told reason\n", valid_tests, False),
            True))
        cases.append((
            "duplicate_allowlist",
            case("duplicate", valid_allowlist + "timing_test\tagain\n", valid_tests, False),
            True))
        cases.append((
            "missing_reason",
            case("reason", "# test\treason\ntiming_test\t\n", valid_tests, False),
            True))
        cases.append((
            "malformed_header",
            case("header", "# test reason\ntiming_test\treason\n", valid_tests, False),
            True))
        cases.append((
            "mutual_sets_run_serial",
            case("badhelper", valid_allowlist, valid_tests, False, helper=(
                "function(nexigen_test_mutual_exclusion)\n"
                "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\" RUN_SERIAL TRUE)\n"
                "endfunction()\n"
                "function(nexigen_test_exclusive)\n"
                "  set_tests_properties(${ARGN} PROPERTIES RESOURCE_LOCK \"nexigen-heavy-com\" RUN_SERIAL TRUE)\n"
                "endfunction()\n")),
            True))
        failed = [(name, expected != actual) for name, actual, expected in cases if actual != expected]
        if failed:
            print("check_test_scheduling --self-test: FAILED")
            for name, mismatch in failed:
                print(f"  {name}: mismatch={mismatch}")
            return 1
    print(f"check_test_scheduling --self-test: ok ({len(cases)} cases)")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    return run(Path(args.root))


if __name__ == "__main__":
    sys.exit(main())
