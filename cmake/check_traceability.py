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
* a row names a test that is absent from the registered test list;
* a row names a `ci:<id>` identifier that is absent from or invalid in
  `quality/ci-evidence.tsv`.

The registered list comes from `ctest --show-only=json-v1` when
`--ctest-json` is supplied, otherwise from `add_test(NAME ...)` in the CMake
files (so the pre-commit hook does not need a build). Validated `ci:` evidence
identifiers are accepted alongside the CTest names.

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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ci_evidence  # noqa: E402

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
    files = [root / "tests" / "CMakeLists.txt", root / "tools" / "CMakeLists.txt"]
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
         check_tests: bool, ci_map: dict[str, set[str]] | None = None) -> list[str]:
    ci_map = ci_map or {}
    errors: list[str] = []
    for capability, (tests, _note) in sorted(rows.items()):
        if capability not in known_caps:
            errors.append(f"traceability: unknown capability {capability}")
        if not tests:
            errors.append(f"traceability: capability {capability} maps no test")
        for test in tests:
            if test.startswith("ci:"):
                if test[3:] not in ci_map:
                    errors.append(
                        f"traceability: {capability} maps unvalidated ci evidence {test}")
                continue
            if check_tests and test not in known_tests:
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
    ci_map, ci_errors = ci_evidence.load_registry(root)
    errors.extend(ci_errors)
    errors.extend(scan(rows, known_caps, known_tests, ctest_json is not None, ci_map))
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
        (root / "tools").mkdir()
        (root / "tools/CMakeLists.txt").write_text(
            "add_test(NAME nexigen_tool_tests COMMAND true)\n", encoding="utf-8")
        tool_rows = parse("# capability\ttests\tnote\n"
                          "core/result\tnexigen_tool_tests\t\n")[0]
        if scan(tool_rows, capabilities(root), tests_from_cmake(root), True):
            print("self-test FAILED: tools/CMakeLists test was rejected")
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

        workflows = root / ".github" / "workflows"
        workflows.mkdir(parents=True)
        workflow = workflows / "ci.yml"
        workflow.write_text(
            "jobs:\n"
            "  clang:\n"
            "    steps:\n"
            "      - run: ./tests/packaging/smoke_test.sh build/clang\n",
            encoding="utf-8")
        packaging = root / "tests" / "packaging"
        packaging.mkdir(parents=True)
        (packaging / "smoke_test.sh").write_text("#!/bin/sh\n", encoding="utf-8")
        registry = root / ci_evidence.DEFAULT_REGISTRY
        registry.parent.mkdir(parents=True)
        registry.write_text(
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tclang\ttests/packaging/smoke_test.sh\n",
            encoding="utf-8")
        ci_map, ci_errors = ci_evidence.load_registry(root)
        if ci_errors or "packaging-smoke" not in ci_map:
            print(f"self-test FAILED: valid ci registry rejected: {ci_errors}")
            return 1
        valid_ci = parse(
            "# capability\ttests\tnote\n"
            "core/result\tnexigen_core_tests,ci:packaging-smoke\t\n")[0]
        if scan(valid_ci, capabilities(root), tests_from_cmake(root), True, ci_map):
            print("self-test FAILED: valid ci identifier was rejected")
            return 1
        missing_ci = parse(
            "# capability\ttests\tnote\ncore/result\tci:missing\t\n")[0]
        if not any("unvalidated ci evidence ci:missing" in error
                   for error in scan(missing_ci, capabilities(root),
                                     tests_from_cmake(root), True, ci_map)):
            print("self-test FAILED: missing ci identifier was accepted")
            return 1
        workflow.write_text(
            "jobs:\n"
            "  clang:\n"
            "    steps:\n"
            "      - run: echo tests/packaging/smoke_test.sh\n",
            encoding="utf-8")
        ci_map, ci_errors = ci_evidence.load_registry(root)
        if not any("packaging-smoke" in error and "ci.yml" in error and
                   "clang" in error for error in ci_errors):
            print(f"self-test FAILED: mismatched workflow path not rejected: {ci_errors}")
            return 1
        invalid_ci = parse(
            "# capability\ttests\tnote\n"
            "core/result\tnexigen_core_tests,ci:packaging-smoke\t\n")[0]
        if not any("unvalidated ci evidence ci:packaging-smoke" in error
                   for error in scan(invalid_ci, capabilities(root),
                                     tests_from_cmake(root), True, ci_map)):
            print("self-test FAILED: invalid ci identifier was accepted")
            return 1
        registry.write_text(
            "# id\tworkflow\tjob\tpath\n"
            "packaging-smoke\tci.yml\tmissing\ttests/packaging/smoke_test.sh\n",
            encoding="utf-8")
        _ci_map, ci_errors = ci_evidence.load_registry(root)
        if not any("packaging-smoke" in error and "ci.yml" in error and
                   "missing" in error for error in ci_errors):
            print(f"self-test FAILED: mismatched workflow job not rejected: {ci_errors}")
            return 1
        print("traceability self-test: valid, missing, dangling, unknown, empty and "
              "ci evidence checked")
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
