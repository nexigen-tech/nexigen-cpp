#!/usr/bin/env python3
"""Compiler-free consistency check for authoritative spec statements (ADR 0084).

Reads the release bar, header-closure and build-budget authorities and checks
that `quality/definition-of-done`, `app/compile-surface` and
`quality/public-surface` state the same values, with clear diagnostics naming
the spec file and the authority on mismatch.

Usage:
  spec_consistency_test.py [--root DIR] [--self-test]
"""

from __future__ import annotations

import argparse
import importlib.util
import re
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DOD_SPEC = "openspec/specs/quality/definition-of-done/spec.md"
COMPILE_SURFACE_SPEC = "openspec/specs/app/compile-surface/spec.md"
PUBLIC_SURFACE_SPEC = "openspec/specs/quality/public-surface/spec.md"
RELEASE_BAR = "cmake/release_bar.py"
CLOSURE_BUDGET = "cmake/header-closure-budget.tsv"
BUILD_BUDGET = "quality/build-budget.tsv"

APP_CLOSURE_HEADERS = (
    "app/detail/application_impl_state.hpp",
    "app/detail/application_impl_definitions.hpp",
    "app/detail/application_instruments_definitions.hpp",
)
RELEASE_BAR_HEADING = "### Requirement: The release bar is twelve named gates"
DOD_STALE_WORDING = (
    "ten named gates",
    "all ten gates",
    "lists ten green gates",
    "9.5 quality bar",
)
COMPILE_SURFACE_STALE_WORDING = (
    ("25-header", CLOSURE_BUDGET),
    ("lowered to 556", BUILD_BUDGET),
    ("at most 16", BUILD_BUDGET),
)
PUBLIC_SURFACE_STALE_WORDING = ("1.4 target", "2027-03-31")


def collapse(text: str) -> str:
    """Collapse line wrapping and repeated whitespace for phrase checks."""
    return " ".join(text.split())


def block_after_heading(text: str, heading: str) -> str | None:
    """Return text after `heading` until the next heading at the same or a higher level."""
    lines = text.splitlines()
    level = len(heading) - len(heading.lstrip("#"))
    start = None
    for index, line in enumerate(lines):
        if line.strip() == heading:
            start = index + 1
            break
    if start is None:
        return None
    stop = re.compile(rf"^#{{1,{level}}}\s")
    body: list[str] = []
    for line in lines[start:]:
        if stop.match(line):
            break
        body.append(line)
    return "\n".join(body).strip()


def requirement_body(block: str) -> str:
    """Return the requirement prose before its first scenario."""
    return block.split("#### Scenario:", 1)[0].strip()


def contains_number(text: str, number: str) -> bool:
    return re.search(rf"(?<!\d){re.escape(number)}(?!\d)", text) is not None


def scenario_text(text: str, title: str, spec_rel: str, authority: str,
                  errors: list[str]) -> str | None:
    block = block_after_heading(text, f"#### Scenario: {title}")
    if block is None:
        errors.append(
            f"{spec_rel}: missing scenario '{title}' (authority: {authority})")
        return None
    return collapse(block)


def load_tsv_authority(path: Path, authority: str) -> tuple[dict[str, str], list[str]]:
    if not path.is_file():
        return {}, [f"authority file {authority} is missing"]
    rows: dict[str, str] = {}
    errors: list[str] = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        cells = line.split("\t")
        if len(cells) < 2:
            errors.append(
                f"{authority}:{number}: expected at least 2 tab-separated columns")
            continue
        key = cells[0].strip()
        value = cells[1].strip()
        if not key:
            errors.append(f"{authority}:{number}: empty key")
            continue
        rows[key] = value
    return rows, errors


def budget_value(rows: dict[str, str], key: str, authority: str, spec_rel: str,
                 errors: list[str]) -> str | None:
    raw = rows.get(key)
    if raw is None:
        errors.append(
            f"{spec_rel}: {authority} has no row for '{key}' (authority: {authority})")
        return None
    if re.fullmatch(r"\d+", raw) is None:
        errors.append(
            f"{spec_rel}: {authority} row '{key}' has non-integer value '{raw}' "
            f"(authority: {authority})")
        return None
    return raw


def load_gate_names(root: Path) -> tuple[list[str], list[str]]:
    path = root / RELEASE_BAR
    authority = f"{RELEASE_BAR}::gates()"
    if not path.is_file():
        return [], [f"authority file {RELEASE_BAR} is missing"]
    try:
        spec = importlib.util.spec_from_file_location(
            "_nexigen_spec_release_bar_authority", path)
        if spec is None or spec.loader is None:
            return [], [f"{authority}: cannot create import spec"]
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        gate_names = [gate[0] for gate in module.gates(root, skip_heavy=True)]
    except Exception as error:  # noqa: BLE001 - report import/gate errors as diagnostics
        return [], [f"{authority}: failed to load gates: {error}"]
    if not all(isinstance(name, str) and name for name in gate_names):
        return [], [f"{authority}: gate names must be non-empty strings"]
    return gate_names, []


def check_definition_of_done(root: Path) -> list[str]:
    spec_rel = DOD_SPEC
    authority = f"{RELEASE_BAR}::gates()"
    path = root / spec_rel
    if not path.is_file():
        return [f"{spec_rel}: spec file is missing (authority: {authority})"]
    text = path.read_text(encoding="utf-8")
    normalized = collapse(text)
    errors: list[str] = []

    gate_names, gate_errors = load_gate_names(root)
    for error in gate_errors:
        errors.append(f"{spec_rel}: {error}")

    purpose = block_after_heading(text, "## Purpose")
    if purpose is None or "twelve named gates" not in collapse(purpose):
        errors.append(
            f"{spec_rel}: Purpose: expected 'twelve named gates' (authority: {authority})")

    if len(gate_names) != 12:
        errors.append(
            f"{spec_rel}: {authority} returned {len(gate_names)} gates, expected 12 "
            f"(authority: {authority})")

    requirement = block_after_heading(text, RELEASE_BAR_HEADING)
    if requirement is None:
        errors.append(
            f"{spec_rel}: missing heading '{RELEASE_BAR_HEADING}' (authority: {authority})")
    else:
        body = collapse(requirement_body(requirement))
        if "twelve gates" not in body:
            errors.append(
                f"{spec_rel}: release-bar requirement body: expected 'twelve gates' "
                f"(authority: {authority})")
        missing: list[str] = []
        positions: list[tuple[int, str]] = []
        for name in gate_names:
            match = re.search(
                rf"(?<![A-Za-z0-9_-]){re.escape(name)}(?![A-Za-z0-9_-])", body)
            if match is None:
                missing.append(name)
            else:
                positions.append((match.start(), name))
        if missing:
            errors.append(
                f"{spec_rel}: release-bar requirement body missing gate(s) "
                f"{', '.join(missing)} (authority: {authority})")
        elif any(left[0] >= right[0] for left, right in zip(positions, positions[1:])):
            errors.append(
                f"{spec_rel}: release-bar requirement body lists gates out of order; "
                f"expected {', '.join(gate_names)} (authority: {authority})")

    all_gates_green = scenario_text(
        text, "All gates green", spec_rel, authority, errors)
    if all_gates_green is not None and "twelve green gates" not in all_gates_green:
        errors.append(
            f"{spec_rel}: scenario 'All gates green': expected THEN to contain "
            f"'twelve green gates' (authority: {authority})")

    for needle in DOD_STALE_WORDING:
        if needle in normalized:
            errors.append(
                f"{spec_rel}: stale wording '{needle}' remains (authority: {authority})")
    return errors


def check_compile_surface(root: Path) -> list[str]:
    spec_rel = COMPILE_SURFACE_SPEC
    path = root / spec_rel
    errors: list[str] = []

    closure_rows, closure_errors = load_tsv_authority(
        root / CLOSURE_BUDGET, CLOSURE_BUDGET)
    build_rows, build_errors = load_tsv_authority(
        root / BUILD_BUDGET, BUILD_BUDGET)
    for error in closure_errors + build_errors:
        errors.append(f"{spec_rel}: {error}")

    if not path.is_file():
        errors.append(
            f"{spec_rel}: spec file is missing (authority: {CLOSURE_BUDGET})")
        return errors
    text = path.read_text(encoding="utf-8")
    normalized = collapse(text)

    closure_values: dict[str, str | None] = {
        header: budget_value(closure_rows, header, CLOSURE_BUDGET, spec_rel, errors)
        for header in APP_CLOSURE_HEADERS
    }
    public_headers = budget_value(
        build_rows, "public_headers", BUILD_BUDGET, spec_rel, errors)
    json_direct_carriers = budget_value(
        build_rows, "json_direct_carriers", BUILD_BUDGET, spec_rel, errors)
    header_closure_over_50 = budget_value(
        build_rows, "header_closure_over_50", BUILD_BUDGET, spec_rel, errors)

    # @scenario app/compile-surface#The runtime declaration surface stays lightweight
    requirement_title = (
        "The application runtime body separates declaration and optional definitions")
    requirement = block_after_heading(
        text, f"### Requirement: {requirement_title}")
    if requirement is None:
        errors.append(
            f"{spec_rel}: missing requirement '{requirement_title}' "
            f"(authority: {CLOSURE_BUDGET})")
    else:
        body = collapse(requirement_body(requirement))
        for header in APP_CLOSURE_HEADERS:
            value = closure_values[header]
            if value is not None and not contains_number(body, value):
                errors.append(
                    f"{spec_rel}: requirement '{requirement_title}' body: expected "
                    f"closure budget {value} for {header} (authority: {CLOSURE_BUDGET})")

    declaration_scenario = scenario_text(
        text, "The runtime declaration surface stays lightweight",
        spec_rel, CLOSURE_BUDGET, errors)
    if declaration_scenario is not None:
        for header in APP_CLOSURE_HEADERS:
            value = closure_values[header]
            if value is not None and not contains_number(declaration_scenario, value):
                errors.append(
                    f"{spec_rel}: scenario 'The runtime declaration surface stays "
                    f"lightweight': expected closure budget {value} for {header} "
                    f"(authority: {CLOSURE_BUDGET})")

    policy_scenario = scenario_text(
        text, "Policy headers stay lightweight", spec_rel, BUILD_BUDGET, errors)
    if policy_scenario is not None:
        if json_direct_carriers is not None:
            expected = f"`json_direct_carriers` is at most {json_direct_carriers}"
            if expected not in policy_scenario:
                errors.append(
                    f"{spec_rel}: scenario 'Policy headers stay lightweight': "
                    f"expected '{expected}' (authority: {BUILD_BUDGET})")
        if header_closure_over_50 is not None:
            expected = (
                f"`header_closure_over_50` is at most {header_closure_over_50}")
            if expected not in policy_scenario:
                errors.append(
                    f"{spec_rel}: scenario 'Policy headers stay lightweight': "
                    f"expected '{expected}' (authority: {BUILD_BUDGET})")

    # @scenario app/compile-surface#Built-in policies and library units stay linked
    linked_scenario = scenario_text(
        text, "Built-in policies and library units stay linked",
        spec_rel, BUILD_BUDGET, errors)
    if linked_scenario is not None and public_headers is not None:
        if not contains_number(linked_scenario, public_headers):
            errors.append(
                f"{spec_rel}: scenario 'Built-in policies and library units stay "
                f"linked': expected public_headers ceiling {public_headers} "
                f"(authority: {BUILD_BUDGET})")

    for needle, authority in COMPILE_SURFACE_STALE_WORDING:
        if needle in normalized:
            errors.append(
                f"{spec_rel}: stale wording '{needle}' remains (authority: {authority})")
    return errors


def check_public_surface(root: Path) -> list[str]:
    spec_rel = PUBLIC_SURFACE_SPEC
    path = root / spec_rel
    errors: list[str] = []
    build_rows, build_errors = load_tsv_authority(
        root / BUILD_BUDGET, BUILD_BUDGET)
    for error in build_errors:
        errors.append(f"{spec_rel}: {error}")
    if not path.is_file():
        errors.append(
            f"{spec_rel}: spec file is missing (authority: {BUILD_BUDGET})")
        return errors
    text = path.read_text(encoding="utf-8")
    public_headers = budget_value(
        build_rows, "public_headers", BUILD_BUDGET, spec_rel, errors)
    scenario = scenario_text(
        text, "The reviewed ratio target is met", spec_rel, BUILD_BUDGET, errors)
    if scenario is not None:
        if public_headers is not None and f"at most {public_headers}" not in scenario:
            errors.append(
                f"{spec_rel}: scenario 'The reviewed ratio target is met': expected "
                f"'at most {public_headers}' (authority: {BUILD_BUDGET})")
        for needle in PUBLIC_SURFACE_STALE_WORDING:
            if needle in scenario:
                errors.append(
                    f"{spec_rel}: scenario 'The reviewed ratio target is met': stale "
                    f"wording '{needle}' remains (authority: {BUILD_BUDGET})")
    return errors


def check_repository(root: Path) -> list[str]:
    errors: list[str] = []
    errors.extend(check_definition_of_done(root))
    errors.extend(check_compile_surface(root))
    errors.extend(check_public_surface(root))
    return errors


FIXTURE_GATES = (
    "coverage", "measurement", "flake", "static-depth", "fuzzing", "mutation",
    "latency", "traceability", "safety", "maintainability", "header-cost",
    "supply-chain",
)


def fixture_definition_of_done() -> str:
    names = list(FIXTURE_GATES)
    listing = ", ".join(names[:-1]) + f", and {names[-1]}"
    return (
        "# quality/definition-of-done Specification\n"
        "\n"
        "## Purpose\n"
        "Defines the quality bar a nexigen release must clear: twelve named gates.\n"
        "\n"
        "## Requirements\n"
        "\n"
        "### Requirement: The release bar is twelve named gates\n"
        "\n"
        "A release SHALL claim the quality bar only when all twelve gates are green on "
        f"`HEAD`: {listing}. The gates SHALL be runnable as one command and each SHALL "
        "name its owner.\n"
        "\n"
        "#### Scenario: All gates green\n"
        "\n"
        "- **WHEN** every gate exits zero on `HEAD`\n"
        "- **THEN** the release may claim the bar and the gate report lists twelve green "
        "gates\n"
        "\n"
        "#### Scenario: One gate red\n"
        "\n"
        "- **WHEN** any gate exits non-zero\n"
        "- **THEN** the bar is not met and the failing gate is named in the report\n"
    )


def fixture_compile_surface() -> str:
    return (
        "# app/compile-surface Specification\n"
        "\n"
        "### Requirement: Policy headers are declaration surfaces with definitions "
        "support\n"
        "\n"
        "The public policy headers SHALL declare policy structs.\n"
        "\n"
        "#### Scenario: Policy headers stay lightweight\n"
        "\n"
        "- **WHEN** the transitive project-include closures are computed\n"
        "- **THEN** each is within its recorded 30-header budget, `json_direct_carriers` "
        "is at most 8 and `header_closure_over_50` is at most 2 (the recorded "
        "`quality/build-budget.tsv` ceilings)\n"
        "\n"
        "### Requirement: The application runtime body separates declaration and "
        "optional definitions\n"
        "\n"
        "`application_impl_state.hpp` SHALL declare the types within recorded closure "
        "budgets (53 headers). Core definitions live in "
        "`application_impl_definitions.hpp` (99), instruments in "
        "`application_instruments_definitions.hpp` (76).\n"
        "\n"
        "#### Scenario: The runtime declaration surface stays lightweight\n"
        "\n"
        "- **WHEN** the transitive closures are computed\n"
        "- **THEN** they are at most the recorded closure budgets (53, 99 and 76 "
        "headers)\n"
        "\n"
        "#### Scenario: Built-in policies and library units stay linked\n"
        "\n"
        "- **WHEN** the built-in probes are built\n"
        "- **THEN** all link and run as before, with the public header count at the "
        "recorded shrink-only ceiling (555) and no new module edges/targets\n"
    )


def fixture_public_surface() -> str:
    return (
        "# quality/public-surface Specification\n"
        "\n"
        "### Requirement: The installed surface is budgeted and shrink-only\n"
        "\n"
        "The repository SHALL record ceilings in `quality/build-budget.tsv`.\n"
        "\n"
        "#### Scenario: The reviewed ratio target is met\n"
        "\n"
        "- **WHEN** the ratio is measured after this change\n"
        "- **THEN** it is below 1.70, the installed count is at most 555 (at least 10 "
        "demotions), and the ratio carries no dated target\n"
    )


def write_fixture_repository(root: Path) -> None:
    files = {
        RELEASE_BAR: (
            f"GATES = {FIXTURE_GATES!r}\n\n"
            "def gates(root, skip_heavy):\n"
            "    return [(name, [], None) for name in GATES]\n"
        ),
        CLOSURE_BUDGET: (
            "# header\tbudget\tnote\n"
            "app/detail/application_impl_state.hpp\t53\tfixture\n"
            "app/detail/application_impl_definitions.hpp\t99\tfixture\n"
            "app/detail/application_instruments_definitions.hpp\t76\tfixture\n"
        ),
        BUILD_BUDGET: (
            "# metric\tvalue\ttarget\ttarget_date\tadr\n"
            "public_headers\t555\t-\t-\t-\n"
            "header_ratio\t1.391\t-\t-\t-\n"
            "json_direct_carriers\t8\t8\t-\t-\n"
            "header_closure_over_50\t2\t2\t-\t-\n"
        ),
        DOD_SPEC: fixture_definition_of_done(),
        COMPILE_SURFACE_SPEC: fixture_compile_surface(),
        PUBLIC_SURFACE_SPEC: fixture_public_surface(),
    }
    for relative, content in files.items():
        path = root / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")


def failure_mentions(errors: list[str], spec_rel: str, needle: str) -> bool:
    return any(spec_rel in error and needle in error for error in errors)


def run_self_test() -> int:
    with tempfile.TemporaryDirectory(prefix="nexigen-spec-consistency-") as temporary:
        root = Path(temporary)
        write_fixture_repository(root)
        errors = check_repository(root)
        if errors:
            for error in errors:
                print(f"spec-consistency self-test: unexpected failure: {error}")
            print("spec-consistency self-test: FAILED")
            return 1

        dod_path = root / DOD_SPEC
        original = dod_path.read_text(encoding="utf-8")
        dod_path.write_text(
            original.replace("twelve named gates", "ten named gates"),
            encoding="utf-8")
        errors = check_repository(root)
        if not failure_mentions(errors, DOD_SPEC, "cmake/release_bar.py"):
            print("spec-consistency self-test: stale ten-gate wording was not diagnosed")
            print("spec-consistency self-test: FAILED")
            return 1
        dod_path.write_text(original, encoding="utf-8")

        compile_path = root / COMPILE_SURFACE_SPEC
        original = compile_path.read_text(encoding="utf-8")
        mutated = original.replace(
            "`json_direct_carriers` is at most 8",
            "`json_direct_carriers` is at most 16")
        compile_path.write_text(mutated, encoding="utf-8")
        errors = check_repository(root)
        if not failure_mentions(errors, COMPILE_SURFACE_SPEC, "json_direct_carriers"):
            print("spec-consistency self-test: stale carrier ceiling was not diagnosed")
            print("spec-consistency self-test: FAILED")
            return 1
        compile_path.write_text(original, encoding="utf-8")

        public_path = root / PUBLIC_SURFACE_SPEC
        original = public_path.read_text(encoding="utf-8")
        public_path.write_text(
            original.replace("at most 555", "at most 556"), encoding="utf-8")
        errors = check_repository(root)
        if not failure_mentions(errors, PUBLIC_SURFACE_SPEC, "555"):
            print("spec-consistency self-test: stale public-header ceiling was not "
                  "diagnosed")
            print("spec-consistency self-test: FAILED")
            return 1
        public_path.write_text(original, encoding="utf-8")

    print("spec-consistency self-test: ok")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root", type=Path, default=REPO_ROOT,
        help="repository root (default: repository containing this test)")
    parser.add_argument(
        "--self-test", action="store_true",
        help="run synthetic fixture self-test without touching the repository")
    args = parser.parse_args(argv)
    if args.self_test:
        return run_self_test()
    root = args.root.resolve()
    errors = check_repository(root)
    if errors:
        for error in errors:
            print(f"spec-consistency: {error}")
        print(f"spec-consistency: {len(errors)} mismatch(es)")
        return 1
    print("spec-consistency: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
