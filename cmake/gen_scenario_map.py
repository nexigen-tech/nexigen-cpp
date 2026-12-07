#!/usr/bin/env python3
"""Generate the scenario-to-test map and enforce its ratchet.

Annotations use the form

```
// @scenario core/result#Success is representable
```

in a test source. The capability must exist as `openspec/specs/<capability>/spec.md`
and the scenario must be one of its `Scenario:` headings. The script writes
`quality/scenario-map.tsv` and prints the bound share.

With `--check` it also reads `traceability.scenario` from
`quality/ratchet.tsv`: the share may not fall below the floor and the target
must stay 100 %.

Usage:
  gen_scenario_map.py [--root DIR] [--output PATH] [--check] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_OUTPUT = "quality/scenario-map.tsv"
RATCHET = "quality/ratchet.tsv"
SPEC_ROOT = "openspec/specs"
SCENARIO = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION = re.compile(r"@scenario\s+([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)#(.+?)\s*$")
SOURCE_SUFFIXES = (".cpp", ".hpp", ".sh")


def scenarios(root: Path) -> dict[str, set[str]]:
    found: dict[str, set[str]] = {}
    base = root / SPEC_ROOT
    if not base.is_dir():
        return found
    for path in base.rglob("spec.md"):
        capability = path.parent.relative_to(base).as_posix()
        names: set[str] = set()
        for line in path.read_text(encoding="utf-8").splitlines():
            match = SCENARIO.match(line.strip())
            if match is not None:
                names.add(match.group(1))
        found[capability] = names
    return found


def test_id(capability: str) -> str:
    module = capability.split("/")[0]
    return f"nexigen_{module}_tests"


def annotations(root: Path) -> list[tuple[str, str, str, int]]:
    found: list[tuple[str, str, str, int]] = []
    tests = root / "tests"
    if not tests.is_dir():
        return found
    for path in sorted(tests.rglob("*")):
        if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
            continue
        for number, line in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(),
                                      start=1):
            match = ANNOTATION.search(line)
            if match is not None:
                found.append((match.group(1), match.group(2), path.relative_to(root).as_posix(),
                              number))
    return found


def build(root: Path) -> tuple[list[tuple[str, str, str, str, int]], list[str], float]:
    known = scenarios(root)
    total = sum(len(names) for names in known.values())
    rows: list[tuple[str, str, str, str, int]] = []
    errors: list[str] = []
    seen: set[tuple[str, str]] = set()
    for capability, scenario, source, line in annotations(root):
        if capability not in known:
            errors.append(f"scenario:{source}:{line}: unknown capability {capability}")
            continue
        if scenario not in known[capability]:
            errors.append(f"scenario:{source}:{line}: unknown scenario "
                          f"{capability}#{scenario}")
            continue
        if (capability, scenario) in seen:
            continue
        seen.add((capability, scenario))
        rows.append((capability, scenario, test_id(capability), source, line))
    share = 100.0 * len(rows) / total if total else 0.0
    return rows, errors, share


def ratchet(text: str) -> tuple[float, float] | None:
    for raw in text.splitlines():
        if raw.startswith("#") or not raw:
            continue
        cells = raw.split("\t")
        if len(cells) >= 5 and cells[0] == "traceability.scenario":
            return float(cells[2]), float(cells[3])
    return None


def write(output: Path, rows: list[tuple[str, str, str, str, int]]) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# capability\tscenario\ttest\tsource\tline"]
    lines.extend(f"{cap}\t{scenario}\t{test}\t{source}\t{line}"
                 for cap, scenario, test, source, line in rows)
    output.write_text("\n".join(lines) + "\n", encoding="utf-8")


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        spec = root / SPEC_ROOT / "core/result"
        spec.mkdir(parents=True)
        (spec / "spec.md").write_text(
            "# spec\n#### Scenario: Success is representable\n"
            "#### Scenario: Conflict has stable value\n", encoding="utf-8")
        tests = root / "tests/core"
        tests.mkdir(parents=True)
        (tests / "core_test.cpp").write_text(
            "// @scenario core/result#Success is representable\n"
            "void test() {}\n", encoding="utf-8")
        rows, errors, share = build(root)
        if errors or len(rows) != 1 or abs(share - 50.0) > 1e-9:
            print(f"self-test FAILED: valid fixture produced rows={rows} errors={errors} "
                  f"share={share}")
            return 1
        (tests / "core_test.cpp").write_text(
            "// @scenario core/result#Missing scenario\n", encoding="utf-8")
        _rows, errors, _share = build(root)
        if not any("unknown scenario" in error for error in errors):
            print(f"self-test FAILED: unknown scenario was accepted: {errors}")
            return 1
        print("scenario map self-test: share and unknown annotation checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--output", default=DEFAULT_OUTPUT)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    rows, errors, share = build(root)
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    write(output, rows)
    if args.check:
        path = root / RATCHET
        values = ratchet(path.read_text(encoding="utf-8")) if path.is_file() else None
        if values is None:
            errors.append("scenario: no traceability.scenario row in quality/ratchet.tsv")
        else:
            floor, target = values
            if share + 1e-9 < floor:
                errors.append(f"scenario: bound share {share:.2f}% is below the floor "
                              f"{floor:.2f}%")
            if abs(target - 100.0) > 1e-9:
                errors.append(f"scenario: target must stay 100%, got {target:.2f}%")
    if errors:
        for message in errors:
            print(message)
        print(f"scenario: {len(errors)} violation(s)")
        return 1
    print(f"scenario: {len(rows)} bound scenario(s), share {share:.2f}% -> {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
