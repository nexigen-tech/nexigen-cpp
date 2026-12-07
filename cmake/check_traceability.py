#!/usr/bin/env python3
"""Bind every maintained capability to at least one existing test.

`quality/traceability.tsv` is generated as a draft and reviewed once:

```
# capability	tests	note
core/result	nexigen_core_tests,nexigen_core_diagnostic_tests
```

The gate fails when:
* a capability spec has no row;
* a row names no test;
* a row names a capability that is absent from the specs;
* a row names a test that is absent from the registered test list.

The registered list comes from `ctest --show-only=json-v1` when
`--ctest-json` is supplied, otherwise from `add_test(NAME ...)` in the CMake
files (so the pre-commit hook does not need a build).

Usage:
  check_traceability.py [--root DIR] [--file PATH] [--ctest-json PATH]
                        [--self-test]
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_FILE = "quality/traceability.tsv"
SPEC_ROOT = "openspec/specs"
ADD_TEST = re.compile(r"add_test\(\s*NAME\s+([A-Za-z0-9_.+-]+)")
HEADER = ["# capability", "tests", "note"]


def capabilities(root: Path) -> set[str]:
    base = root / SPEC_ROOT
    if not base.is_dir():
        return set()
    return {path.parent.relative_to(base).as_posix() for path in base.rglob("spec.md")}


def tests_from_cmake(root: Path) -> set[str]:
    names: set[str] = set()
    files = [root / "tests" / "CMakeLists.txt"]
    files.extend(sorted((root / "tools").glob("*/CMakeLists.txt")))
    files.extend(sorted((root / "benchmarks").rglob("CMakeLists.txt")))
    for path in files:
        if not path.is_file():
            continue
        names.update(ADD_TEST.findall(path.read_text(encoding="utf-8")))
    return names


def tests_from_ctest(path: Path) -> set[str]:
    document = json.loads(path.read_text(encoding="utf-8"))
    return {entry["name"] for entry in document.get("tests", [])}


def parse(text: str) -> tuple[dict[str, tuple[list[str], str]], list[str]]:
    errors: list[str] = []
    rows: dict[str, tuple[list[str], str]] = {}
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [cell.strip().lstrip("#").strip() for cell in raw.split("\t")] == [
                    "capability", "tests", "note"]
            continue
        cells = raw.split("\t")
        if len(cells) not in (2, 3):
            errors.append(f"traceability:{number}: expected 2 or 3 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        capability = cells[0].strip()
        tests = [item.strip() for item in cells[1].split(",") if item.strip()]
        note = cells[2] if len(cells) == 3 else ""
        if capability in rows:
            errors.append(f"traceability:{number}: duplicate capability {capability}")
        rows[capability] = (tests, note)
    if not header_seen:
        errors.append("traceability: missing the capability/tests/note header")
    return rows, errors


def scan(rows: dict[str, tuple[list[str], str]], known_caps: set[str], known_tests: set[str],
         check_tests: bool) -> list[str]:
    errors: list[str] = []
    for capability, (tests, _note) in sorted(rows.items()):
        if capability not in known_caps:
            errors.append(f"traceability: unknown capability {capability}")
        if not tests:
            errors.append(f"traceability: capability {capability} maps no test")
        if check_tests:
            for test in tests:
                if test not in known_tests:
                    errors.append(f"traceability: {capability} maps missing test {test}")
    for capability in sorted(known_caps):
        if capability not in rows:
            errors.append(f"traceability: capability {capability} has no row")
    return errors


def run(root: Path, path: Path, ctest_json: Path | None) -> int:
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        print(f"traceability: cannot read {path}: {error}", file=sys.stderr)
        return 2
    rows, errors = parse(text)
    known_caps = capabilities(root)
    if ctest_json is not None:
        try:
            known_tests = tests_from_ctest(ctest_json)
        except (OSError, json.JSONDecodeError, KeyError) as error:
            print(f"traceability: cannot read {ctest_json}: {error}", file=sys.stderr)
            return 2
    else:
        known_tests = tests_from_cmake(root)
    errors.extend(scan(rows, known_caps, known_tests, ctest_json is not None))
    if errors:
        for message in errors:
            print(message)
        print(f"traceability: {len(errors)} violation(s)")
        return 1
    print(f"traceability: {len(rows)} capabilities bound to existing tests")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        (root / SPEC_ROOT / "core/result").mkdir(parents=True)
        (root / SPEC_ROOT / "core/result/spec.md").write_text("# result\n", encoding="utf-8")
        (root / "tests").mkdir()
        (root / "tests/CMakeLists.txt").write_text(
            "add_test(NAME nexigen_core_tests COMMAND true)\n", encoding="utf-8")

        good = ("# capability\ttests\tnote\n"
                "core/result\tnexigen_core_tests\t\n")
        rows, errors = parse(good)
        if errors or len(rows) != 1:
            print(f"self-test FAILED: valid fixture produced {errors}")
            return 1
        if scan(rows, capabilities(root), tests_from_cmake(root), True):
            print("self-test FAILED: valid fixture was rejected")
            return 1

        missing_cap = parse("# capability\ttests\tnote\n")[0]
        if not any("has no row" in error
                   for error in scan(missing_cap, capabilities(root), tests_from_cmake(root), True)):
            print("self-test FAILED: missing capability was accepted")
            return 1

        dangling = parse("# capability\ttests\tnote\ncore/result\tnexigen_missing\t\n")[0]
        if not any("maps missing test" in error
                   for error in scan(dangling, capabilities(root), tests_from_cmake(root), True)):
            print("self-test FAILED: dangling test was accepted")
            return 1

        unknown = parse("# capability\ttests\tnote\ncore/other\tnexigen_core_tests\t\n")[0]
        if not any("unknown capability" in error
                   for error in scan(unknown, capabilities(root), tests_from_cmake(root), True)):
            print("self-test FAILED: unknown capability was accepted")
            return 1

        empty = parse("# capability\ttests\tnote\ncore/result\t\t\n")[0]
        if not any("maps no test" in error
                   for error in scan(empty, capabilities(root), tests_from_cmake(root), True)):
            print("self-test FAILED: empty mapping was accepted")
            return 1
        print("traceability self-test: valid, missing, dangling, unknown and empty checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--file", default=DEFAULT_FILE)
    parser.add_argument("--ctest-json", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    path = Path(args.file)
    if not path.is_absolute():
        path = root / path
    ctest_json = Path(args.ctest_json) if args.ctest_json else None
    if ctest_json is not None and not ctest_json.is_absolute():
        ctest_json = root / ctest_json
    return run(root, path, ctest_json)


if __name__ == "__main__":
    sys.exit(main())
