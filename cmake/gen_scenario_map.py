#!/usr/bin/env python3
"""Generate the scenario-to-test map and enforce its ratchet.

Annotations use the form

```
// @scenario core/result#Success is representable
```

in a test source under `tests/` or a tool-local `tools/*/tests/` directory
(C++ `//`, shell or Python `#` comment). The capability must exist as
`openspec/specs/<capability>/spec.md` and the scenario must be one of its
`Scenario:` headings. The script writes
`quality/scenario-map.tsv` and prints the bound share.

With `--check` it also reads every `traceability.scenario` row from
`quality/ratchet.tsv`: the global share (scope `-`) and each staged module share
may not fall below its floor and every target must stay 100 %.

Usage:
  gen_scenario_map.py [--root DIR] [--output PATH] [--check] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from collections import Counter
from pathlib import Path

DEFAULT_OUTPUT = "quality/scenario-map.tsv"
RATCHET = "quality/ratchet.tsv"
SPEC_ROOT = "openspec/specs"
SCENARIO = re.compile(r"^#+\s*Scenario:\s*(.+?)\s*$")
ANNOTATION = re.compile(r"@scenario\s+([A-Za-z0-9_.-]+(?:/[A-Za-z0-9_.-]+)*)#(.+?)\s*$")
SOURCE_SUFFIXES = (".cpp", ".hpp", ".sh", ".py")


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


def test_id(capability: str) -> str:
    module = capability.split("/")[0]
    return f"nexigen_{module}_tests"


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


def annotations(root: Path) -> list[tuple[str, str, str, int]]:
    found: list[tuple[str, str, str, int]] = []
    for test_root in annotation_roots(root):
        for path in sorted(test_root.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            for number, line in enumerate(
                    path.read_text(encoding="utf-8", errors="ignore").splitlines(), start=1):
                match = ANNOTATION.search(line)
                if match is not None:
                    found.append((match.group(1), match.group(2),
                                  path.relative_to(root).as_posix(), number))
    return found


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
    seen: set[tuple[str, str]] = set()
    for capability, scenario, source, line in annotations(root):
        if capability not in valid_names:
            errors.append(f"scenario:{source}:{line}: unknown capability {capability}")
            continue
        if scenario not in valid_names[capability]:
            errors.append(f"scenario:{source}:{line}: unknown scenario "
                          f"{capability}#{scenario}")
            continue
        if capability not in known or scenario not in known[capability]:
            # Declared by an active change delta: valid annotation, not counted
            # until the change archives and merges the spec.
            continue
        if (capability, scenario) in seen:
            continue
        seen.add((capability, scenario))
        rows.append((capability, scenario, test_id(capability), source, line))
    share = 100.0 * len(rows) / total if total else 0.0
    return rows, errors, share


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


def ratchet(text: str) -> tuple[dict[str, tuple[float, float, str]], list[str]]:
    """Parse every traceability.scenario row as scope -> (floor, target, date)."""
    rows: dict[str, tuple[float, float, str]] = {}
    errors: list[str] = []
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.startswith("#") or not raw:
            continue
        cells = raw.split("\t")
        if len(cells) < 5 or cells[0] != "traceability.scenario":
            continue
        scope = cells[1]
        try:
            floor = float(cells[2])
            target = float(cells[3])
        except ValueError:
            errors.append(
                f"scenario: malformed traceability.scenario row at quality/ratchet.tsv:{number}")
            continue
        if scope in rows:
            errors.append(
                f"scenario: duplicate traceability.scenario scope {scope!r} at "
                f"quality/ratchet.tsv:{number}")
            continue
        rows[scope] = (floor, target, cells[4])
    return rows, errors


def evaluate(root: Path, check: bool) -> tuple[
        list[tuple[str, str, str, str, int]], list[str], float,
        dict[str, tuple[int, int, float]], dict[str, tuple[float, float, str]]]:
    known = scenarios(root)
    rows, errors, share = build(root)
    stats = module_shares(known, rows)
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
                for scope, (floor, target, target_date) in ratchet_rows.items():
                    if scope == "-":
                        measured = share
                    else:
                        if scope not in stats or stats[scope][1] == 0:
                            errors.append(
                                f"scenario: unknown module scope {scope!r} in "
                                "quality/ratchet.tsv")
                            continue
                        measured = stats[scope][2]
                    if target < floor:
                        errors.append(
                            f"scenario: scope {scope}: target {target:.2f}% is below floor "
                            f"{floor:.2f}%")
                    if measured + 1e-9 < floor:
                        if scope == "-":
                            errors.append(
                                f"scenario: bound share {measured:.2f}% is below the floor "
                                f"{floor:.2f}%")
                        else:
                            errors.append(
                                f"scenario: bound share {measured:.2f}% is below the floor "
                                f"{floor:.2f}% for module {scope}")
                    if abs(target - 100.0) > 1e-9:
                        if scope == "-":
                            errors.append(
                                f"scenario: target must stay 100%, got {target:.2f}%")
                        else:
                            errors.append(
                                f"scenario: target for module {scope} must stay 100%, got "
                                f"{target:.2f}%")
                    if target > floor and target_date == "-":
                        errors.append(
                            f"scenario: scope {scope}: target above floor needs a target date")
    return rows, errors, share, stats, ratchet_rows


def write(output: Path, rows: list[tuple[str, str, str, str, int]]) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# capability\tscenario\ttest\tsource\tline"]
    lines.extend(f"{cap}\t{scenario}\t{test}\t{source}\t{line}"
                 for cap, scenario, test, source, line in rows)
    output.write_text("\n".join(lines) + "\n", encoding="utf-8")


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
        ratchet_path = root / RATCHET
        ratchet_path.parent.mkdir(parents=True)
        header = "# gate\tscope\tfloor\ttarget\ttarget_date\tadr\n"

        def run_check(extra_rows: list[str]) -> tuple[list[str], float, dict[str, tuple[int, int, float]], dict[str, tuple[float, float, str]]]:
            ratchet_path.write_text(header + "".join(row + "\n" for row in extra_rows),
                                    encoding="utf-8")
            _rows, errors, share, stats, ratchet_rows = evaluate(root, check=True)
            return errors, share, stats, ratchet_rows

        valid_rows = [
            "traceability.scenario\t-\t60.0\t100.0\t2027-03-31\t-",
            "traceability.scenario\tcore\t50.0\t100.0\t2027-03-31\t-",
            "traceability.scenario\tcanopen\t50.0\t100.0\t2027-03-31\t-",
            "traceability.scenario\thw\t100.0\t100.0\t-\t-",
        ]
        errors, share, stats, ratchet_rows = run_check(valid_rows)
        if errors or abs(share - 60.0) > 1e-9 or stats["core"][2] != 50.0 or \
                stats["canopen"][2] != 50.0 or stats["hw"][2] != 100.0 or len(ratchet_rows) != 4:
            print(f"self-test FAILED: valid staged fixture errors={errors} share={share} "
                  f"stats={stats} ratchet={ratchet_rows}")
            return 1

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

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t100.0\t2027-03-31\t-",
             "traceability.scenario\tcore\t50.0\t99.0\t2027-03-31\t-"])
        if not any("target for module core must stay 100%" in error for error in errors):
            print(f"self-test FAILED: module target rejection missing: {errors}")
            return 1

        errors, _share, _stats, _ratchet = run_check(
            ["traceability.scenario\t-\t60.0\t100.0\t-\t-"])
        if not any("target above floor needs a target date" in error for error in errors):
            print(f"self-test FAILED: dated target rule missing: {errors}")
            return 1

        result_spec = root / SPEC_ROOT / "core/result/spec.md"
        saved_spec = result_spec.read_text(encoding="utf-8")
        result_spec.write_text(
            saved_spec + "#### Scenario: Success is representable\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False)
        duplicate = (
            "scenario: duplicate scenario heading "
            "core/result#Success is representable (2 occurrences)")
        if duplicate not in errors:
            print(f"self-test FAILED: duplicate heading not rejected: {errors}")
            return 1
        result_spec.write_text(saved_spec, encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False)
        if any("duplicate scenario heading" in error for error in errors):
            print(f"self-test FAILED: restored fixture still reports duplicate: {errors}")
            return 1

        py_test = root / "tests/core/core_py_test.py"
        py_test.write_text(
            "# @scenario core/result#Conflict has stable value and naming\n",
            encoding="utf-8")
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False)
        if errors or abs(share - 80.0) > 1e-9 or not any(
                row[3] == "tests/core/core_py_test.py" for row in rows):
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
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False)
        if errors or abs(share - 80.0) > 1e-9 or not any(
                row[3] == "tools/nexigen-demo/tests/demo_test.cpp" for row in rows):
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
        rows, errors, _share, _stats, _ratchet = evaluate(root, check=False)
        if errors or not any(row[0] == "packaging" and
                             row[1] == "Tools are installed" for row in rows):
            print(f"self-test FAILED: top-level capability annotation not accepted: "
                  f"errors={errors} rows={rows}")
            return 1
        packaging_test.unlink()
        packaging_tests.rmdir()
        (top_spec / "spec.md").unlink()
        top_spec.rmdir()

        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Missing scenario\n", encoding="utf-8")
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False)
        if not any("unknown scenario" in error for error in errors):
            print(f"self-test FAILED: unknown scenario was accepted: {errors}")
            return 1

        # A scenario declared in an active change delta validates annotations
        # provisionally but is not counted/written until the spec merges.
        active_delta = root / "openspec" / "changes" / "demo-change" / "specs" / "core" / "result" / "spec.md"
        active_delta.parent.mkdir(parents=True)
        active_delta.write_text(
            "# Spec Delta\n\n## ADDED Requirements\n\n### Requirement: Demo\n\n"
            "#### Scenario: Provisional result\n", encoding="utf-8")
        (root / "tests/core/core_test.cpp").write_text(
            "// @scenario core/result#Provisional result\n", encoding="utf-8")
        rows, errors, share, _stats, _ratchet = evaluate(root, check=False)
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
        _rows, errors, _share, _stats, _ratchet = evaluate(root, check=False)
        if not any("unknown capability ghost/capability" in error for error in errors):
            print(f"self-test FAILED: unknown capability was accepted: {errors}")
            return 1
        print("scenario map self-test: global/module floors, targets, scopes, annotations "
              "and duplicate headings checked")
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
    rows, errors, share, stats, ratchet_rows = evaluate(root, check=args.check)
    output = Path(args.output)
    if not output.is_absolute():
        output = root / output
    write(output, rows)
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
    print(f"scenario: {len(rows)} bound scenario(s), share {share:.2f}% -> {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
