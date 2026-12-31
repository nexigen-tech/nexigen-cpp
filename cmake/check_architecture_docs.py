#!/usr/bin/env python3
"""Check architecture documents and README against repository facts.

Authorities:

* `cmake/layering.tsv` -- module ranks (the only layer numbering);
* `cmake/link-targets.tsv` -- each module's primary CMake target;
* `add_library(<target> <TYPE> ...)` in `CMakeLists.txt` and `src/**/CMakeLists.txt`
  -- library type (`STATIC`, `INTERFACE`, ...);
* `include/nexigen/` -- header counts and the direct module include graph;
* tracked repository files -- the canonical facts table (modules, headers,
  `src/` `.cpp` count, `tools/nexigen-*` count, OpenSpec capabilities /
  requirements / scenarios, ADRs, archived changes).

The checker validates:

* module rank rows in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview-rus.md` and `docs/project-overview.md`: every ranked module
  appears exactly once in `R<n>` notation with its real rank;
* declared module-table metadata columns (`Цель`/`Target`, `Тип`/`Type`,
  `Заголовки`/`Headers`) against their authorities;
* the mermaid map in `docs/architecture.md`: module nodes sit under the subgraph
  naming their rank (only standalone `core` carries its rank in the label), and
  module arrows equal the direct module-to-module include edges of
  `include/nexigen/` (all headers count, including guarded optional ones; the
  `tools/*` pseudo-node and its arrows are ignored);
* the generated facts region (`<!-- architecture-facts:begin -->` ..
  `<!-- architecture-facts:end -->`) in the four architecture documents and
  `README.md`;
* active change `expected-facts.tsv` files (`before` must match computed facts)
  and archived change `expected-facts.tsv` files (matching `after` values, a
  valid `amendment.md`, or a matching latest row in
  `quality/archive-fact-corrections.tsv`, while legacy archives without the file
  remain accepted).

`--write` rewrites only the body between existing facts markers; check mode is
read-only. `--write` refuses to rewrite while any active or archived
change-facts error exists. `--show-facts` prints the computed fact table.
`--self-test` runs the text-parser scenarios without reading the repository.

Usage:
  check_architecture_docs.py [--root DIR] [--table PATH] [--docs PATH ...]
                             [--write] [--show-facts] [--self-test]
                             [--check-change-facts DIR]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
import archive_fact_corrections as corrections  # noqa: E402

DEFAULT_TABLE = "cmake/layering.tsv"
DEFAULT_DOCS = (
    "docs/architecture.md",
    "docs/project-brief.md",
    "docs/project-overview-rus.md",
    "docs/project-overview.md",
)
README_DOC = "README.md"
DIAGRAM_DOC = "docs/architecture.md"
TABLE_HEADER = "# module\trank\tnote"

FACTS_BEGIN = "<!-- architecture-facts:begin -->"
FACTS_END = "<!-- architecture-facts:end -->"
FACT_ORDER = (
    "modules",
    "headers_total",
    "headers_public",
    "headers_detail",
    "source_cpp",
    "cli_tools",
    "capabilities",
    "requirements",
    "scenarios",
    "adrs",
    "archived_changes",
)
FACT_ROW = re.compile(r"^\|\s*`([^`]+)`\s*\|\s*(\d+)\s*\|\s*$")
EXPECTED_FACTS_NAME = "expected-facts.tsv"
EXPECTED_FACTS_HEADER = "# fact\tbefore\tafter"
AMENDMENT_DATE = re.compile(r"^Date:\s*\d{4}-\d{2}-\d{2}\s*$", re.M)
AMENDMENT_STATUS = re.compile(r"^Status:\s*\S", re.M)
AMENDMENT_REFERENCE = re.compile(
    r"(?<![A-Za-z0-9_.-])(?:[A-Za-z0-9_.-]+/)*amendment\.md(?![A-Za-z0-9_.-])")
ARCHIVED_CHANGE_NAME = re.compile(r"^\d{4}-\d{2}-\d{2}-.+$")
ADR_FILE_NAME = re.compile(r"^\d{4}-.+\.md$")
ADR_README = "docs/adr/README.md"
ADR_INDEX_HEADER = re.compile(r"^ {0,3}##[ \t]+ADR index[ \t]*$")
PURPOSE_HEADER = re.compile(r"^ {0,3}##(?!#)[ \t]+Purpose[ \t]*$", re.I)
TOP_LEVEL_HEADER = re.compile(r"^ {0,3}#{1,2}(?!#)[ \t]+")
HEADER_LINE = re.compile(r"^#{1,6}\s")
METADATA_LINE = re.compile(r"^\*\*[^*]+\*\*:")
MD_LINK = re.compile(r"\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
FENCE_MARKER = re.compile(r"^\s*(`{3,}|~{3,})")
CLOSING_FENCE = re.compile(r"^\s*(`{3,}|~{3,})\s*$")
PURPOSE_PLACEHOLDER_PREFIX = "TBD - created by archiving change "
PURPOSE_PLACEHOLDER_SUFFIX = ". Update Purpose after archive."
LEADING_MARKER_SHOUTED = re.compile(r"^(?:TBD|TODO)(?!\w)")
LEADING_MARKER_PUNCTUATED = re.compile(
    r"^(?:TBD|TODO)(?!\w)(?=[ \t]*(?:$|\n|[:–—.,;()\[\]{}]))", re.I)

RANK_ROW = re.compile(r"^([RL])(\d+)$")
BACKTICK = re.compile(r"^`([^`]+)`$")
MERMAID_BLOCK = re.compile(r"```mermaid[ \t]*\n(.*?)```", re.S)
SUBGRAPH = re.compile(r'^subgraph\s+([A-Za-z0-9_]+)\s*\[\s*"ранг\s+(\d+)\s*·')
NODE = re.compile(r'^([A-Za-z0-9_]+)\s*\[\s*"([^"]*)"\s*\]')
LABEL_RANK = re.compile(r'^([A-Za-z0-9_:*/-]+)\s*·\s*ранг\s+(\d+)\b')
ARROW = re.compile(r"^([A-Za-z0-9_]+)\s*(?:-->|-\.->)\s*([A-Za-z0-9_]+)")
INCLUDE_MODULE = re.compile(r'^\s*#\s*include\s*[<"]nexigen/([a-z0-9_]+)/')
ADD_LIBRARY = re.compile(
    r"add_library\(\s*([A-Za-z0-9_][A-Za-z0-9_.-]*)\s+"
    r"(STATIC|INTERFACE|SHARED|OBJECT|MODULE)\b")
HEADER_SUFFIXES = (".hpp", ".h")
TABLE_SEPARATOR = re.compile(r"^:?-{3,}:?$")


class RankRow(NamedTuple):
    line: int
    rank: int
    modules: list[str]
    target: str | None = None
    ctype: str | None = None
    headers: int | None = None


class Authorities(NamedTuple):
    targets: dict[str, str]
    types: dict[str, str]
    type_errors: dict[str, str]
    header_counts: dict[str, int]


# ---------------------------------------------------------------------------
# rank table and facts extraction


def parse_table(text: str) -> tuple[dict[str, int], list[str]]:
    ranks: dict[str, int] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = raw.strip() == TABLE_HEADER
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(f"layering:{number}: expected 3 tab-separated fields, "
                          f"got {len(cells)}")
            continue
        module, rank_text, note = (cell.strip() for cell in cells)
        if not module or not rank_text or not note:
            errors.append(f"layering:{number}: module, rank and note are required")
            continue
        try:
            rank = int(rank_text)
        except ValueError:
            errors.append(f"layering:{number}: rank '{rank_text}' is not an integer")
            continue
        if rank < 0:
            errors.append(f"layering:{number}: rank '{rank}' is negative")
            continue
        if module in ranks:
            errors.append(f"layering:{number}: module '{module}' is declared twice")
            continue
        ranks[module] = rank
    if not header_seen:
        errors.append("layering: missing the '# module<TAB>rank<TAB>note' header")
    return ranks, errors


def module_key(name: str) -> str:
    """Map a documented module name to its row in `cmake/layering.tsv`."""
    name = name.strip()
    if name.startswith("nexigen::"):
        name = name[len("nexigen::"):]
    return name.split("::", 1)[0]


def header_files(root: Path) -> tuple[list[Path], list[str]]:
    base = root / "include" / "nexigen"
    if not base.is_dir():
        return [], [f"architecture-facts: header tree not found: {base}"]
    files = sorted(
        path for path in base.rglob("*")
        if path.is_file() and path.suffix in HEADER_SUFFIXES)
    return files, []


def is_detail_header(rel: Path) -> bool:
    return "detail" in rel.parts[:-1]


def module_header_counts(root: Path) -> tuple[dict[str, int], list[str]]:
    files, errors = header_files(root)
    counts: dict[str, int] = {}
    base = root / "include" / "nexigen"
    for path in files:
        rel = path.relative_to(base)
        if len(rel.parts) >= 2:
            module = rel.parts[0]
            counts[module] = counts.get(module, 0) + 1
    return counts, errors


def collect_facts(root: Path,
                  table_path: Path | None = None) -> tuple[dict[str, int], list[str]]:
    """Derive the canonical repository facts from tracked files only."""
    errors: list[str] = []
    facts: dict[str, int] = {}

    table = table_path or (root / DEFAULT_TABLE)
    if table.is_file():
        ranks, rank_errors = parse_table(table.read_text(encoding="utf-8"))
        errors.extend(rank_errors)
        facts["modules"] = len(ranks)
    else:
        errors.append(f"architecture-facts: rank table not found: {table}")

    headers, header_errors = header_files(root)
    errors.extend(header_errors)
    if root.joinpath("include", "nexigen").is_dir():
        base = root / "include" / "nexigen"
        detail = sum(1 for path in headers
                     if is_detail_header(path.relative_to(base)))
        facts["headers_total"] = len(headers)
        facts["headers_detail"] = detail
        facts["headers_public"] = len(headers) - detail

    src = root / "src"
    if src.is_dir():
        facts["source_cpp"] = sum(
            1 for path in src.rglob("*.cpp") if path.is_file())
    else:
        errors.append(f"architecture-facts: source tree not found: {src}")

    tools = root / "tools"
    if tools.is_dir():
        facts["cli_tools"] = sum(
            1 for path in tools.iterdir()
            if path.is_dir() and path.name.startswith("nexigen-"))
    else:
        errors.append(f"architecture-facts: tools tree not found: {tools}")

    specs_dir = root / "openspec" / "specs"
    if specs_dir.is_dir():
        specs = sorted(path for path in specs_dir.rglob("spec.md")
                       if path.is_file())
        requirements = 0
        scenarios = 0
        for spec in specs:
            for line in spec.read_text(encoding="utf-8").splitlines():
                if line.startswith("### Requirement"):
                    requirements += 1
                elif line.startswith("#### Scenario"):
                    scenarios += 1
        facts["capabilities"] = len(specs)
        facts["requirements"] = requirements
        facts["scenarios"] = scenarios
    else:
        errors.append(
            f"architecture-facts: OpenSpec specs tree not found: {specs_dir}")

    adrs = root / "docs" / "adr"
    if adrs.is_dir():
        facts["adrs"] = sum(
            1 for path in adrs.glob("*.md")
            if path.is_file() and ADR_FILE_NAME.fullmatch(path.name))
    else:
        errors.append(f"architecture-facts: ADR tree not found: {adrs}")

    archive = root / "openspec" / "changes" / "archive"
    if archive.is_dir():
        facts["archived_changes"] = sum(
            1 for path in archive.iterdir() if path.is_dir())
    else:
        errors.append(
            f"architecture-facts: archive tree not found: {archive}")

    ordered = {key: facts[key] for key in FACT_ORDER if key in facts}
    return ordered, errors


# ---------------------------------------------------------------------------
# change closure facts


def parse_expected_facts(
        text: str, source: str = EXPECTED_FACTS_NAME
) -> tuple[dict[str, tuple[int, int]], list[str]]:
    """Parse a change's expected-facts.tsv strictly without writing files."""
    rows: dict[str, tuple[int, int]] = {}
    seen: set[str] = set()
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not header_seen:
            header_seen = True
            if raw != EXPECTED_FACTS_HEADER:
                errors.append(
                    f"{source}:{number}: expected header "
                    f"'{EXPECTED_FACTS_HEADER}'")
                return rows, errors
            continue
        cells = raw.split("\t")
        if len(cells) != 3:
            errors.append(
                f"{source}:{number}: expected 3 tab-separated "
                f"fields, got {len(cells)}")
            continue
        key, before_text, after_text = cells
        if key not in FACT_ORDER:
            errors.append(
                f"{source}:{number}: unknown fact '{key}'")
            continue
        if key in seen:
            errors.append(
                f"{source}:{number}: fact '{key}' is declared "
                f"twice")
            continue
        seen.add(key)
        values: list[int] = []
        valid = True
        for label, value_text in (("before", before_text), ("after", after_text)):
            if not re.fullmatch(r"\d+", value_text):
                errors.append(
                    f"{source}:{number}: {label} value "
                    f"'{value_text}' is not a non-negative base-10 integer")
                valid = False
                continue
            values.append(int(value_text))
        if valid:
            rows[key] = (values[0], values[1])
    if not header_seen:
        errors.append(
            f"{source}: missing header '{EXPECTED_FACTS_HEADER}'")
        return rows, errors
    for key in FACT_ORDER:
        if key not in seen:
            errors.append(
                f"{source}: missing fact '{key}'")
    return rows, errors


def check_active_changes(
        root: Path, facts: dict[str, int] | None = None) -> list[str]:
    """Require a valid expected-facts.tsv for every active change directory."""
    if facts is None:
        facts, fact_errors = collect_facts(root)
        if fact_errors:
            return fact_errors
    changes_dir = root / "openspec" / "changes"
    if not changes_dir.is_dir():
        return []
    errors: list[str] = []
    for change in sorted(changes_dir.iterdir(), key=lambda path: path.name):
        if not change.is_dir() or change.name == "archive":
            continue
        relative = f"openspec/changes/{change.name}/{EXPECTED_FACTS_NAME}"
        facts_path = change / EXPECTED_FACTS_NAME
        if not facts_path.is_file():
            errors.append(
                f"{relative}: file not found (active change requires "
                f"{EXPECTED_FACTS_NAME})")
            continue
        expected, parse_errors = parse_expected_facts(
            facts_path.read_text(encoding="utf-8"), source=relative)
        if parse_errors:
            errors.extend(parse_errors)
            continue
        for key in FACT_ORDER:
            if key not in facts:
                errors.append(
                    f"openspec/changes/{change.name}: computed fact "
                    f"'{key}' is unavailable")
            elif expected[key][0] != facts[key]:
                errors.append(
                    f"{relative}: {key}: expected before {expected[key][0]}, "
                    f"actual {facts[key]}")
    return errors


def check_archived_changes(
        root: Path, facts: dict[str, int] | None = None) -> list[str]:
    """Validate archived expected-facts.tsv files via amendment or ledger."""
    if facts is None:
        facts, fact_errors = collect_facts(root)
        if fact_errors:
            return fact_errors
    ledger_rows, ledger_errors = corrections.load_corrections(root)
    archive_dir = root / "openspec" / "changes" / "archive"
    if not archive_dir.is_dir():
        return list(ledger_errors)
    errors: list[str] = list(ledger_errors)
    for change in sorted(archive_dir.iterdir(), key=lambda path: path.name):
        if not change.is_dir():
            continue
        facts_path = change / EXPECTED_FACTS_NAME
        if not facts_path.is_file():
            continue
        relative_dir = f"openspec/changes/archive/{change.name}"
        relative = f"{relative_dir}/{EXPECTED_FACTS_NAME}"
        expected, parse_errors = parse_expected_facts(
            facts_path.read_text(encoding="utf-8"), source=relative)
        if parse_errors:
            errors.extend(parse_errors)
            continue
        mismatches: list[tuple[str, int, int]] = []
        missing = False
        for key in FACT_ORDER:
            if key not in facts:
                errors.append(
                    f"{relative_dir}: computed fact '{key}' is unavailable")
                missing = True
            elif expected[key][1] != facts[key]:
                mismatches.append((key, expected[key][1], facts[key]))
        if missing or not mismatches:
            continue
        actual_pairs = [(key, actual) for key, _, actual in mismatches]
        amendment_errors = validate_amendment(change, actual_pairs)
        if not amendment_errors:
            continue
        matched, ledger_reason = corrections.latest_matching_correction(
            ledger_rows, change.name, actual_pairs)
        if matched is not None:
            continue
        for key, want, actual in mismatches:
            errors.append(
                f"{relative}: {key}: expected after {want}, actual {actual}")
        for reason in amendment_errors:
            errors.append(f"{relative_dir}/amendment.md: {reason}")
        errors.append(
            f"{relative_dir}: {corrections.CORRECTIONS_PATH}: {ledger_reason}")
    return errors


def resolve_change_phase(
        root: Path,
        change_dir: str | Path) -> tuple[Path | None, str | None, list[str]]:
    """Resolve a change directory and classify it as active or archived."""
    root_resolved = root.resolve()
    requested = Path(change_dir)
    candidate = requested if requested.is_absolute() else root_resolved / requested
    candidate = candidate.resolve()
    try:
        relative = candidate.relative_to(root_resolved)
    except ValueError:
        return None, None, [
            f"change-facts: {change_dir}: expected openspec/changes/<slug> "
            f"(active) or openspec/changes/archive/<date>-<slug> (archived)"]
    label = relative.as_posix()
    parts = relative.parts
    phase: str | None = None
    if (len(parts) == 3 and parts[0] == "openspec" and parts[1] == "changes"
            and parts[2] != "archive"):
        phase = "active"
    elif (len(parts) == 4 and parts[0] == "openspec"
          and parts[1] == "changes" and parts[2] == "archive"
          and ARCHIVED_CHANGE_NAME.fullmatch(parts[3])):
        phase = "archived"
    if phase is None:
        return None, None, [
            f"change-facts: {label}: expected openspec/changes/<slug> "
            f"(active) or openspec/changes/archive/<date>-<slug> (archived)"]
    if not candidate.is_dir():
        return None, phase, [
            f"change-facts: {label}: change directory not found"]
    return candidate, phase, []


def _has_structured_fact_line(text: str, key: str, actual: int) -> bool:
    fact = r"[ _]+".join(re.escape(part) for part in key.split("_"))
    pattern = re.compile(
        rf"^\s*(?:[-*]\s+)?[`*]*{fact}[`*]*\s*[:=]\s*[`*]*{actual}[`*]*"
        rf"(?![0-9A-Za-z])",
        re.I | re.M)
    return pattern.search(text) is not None


def validate_amendment(
        change_dir: Path,
        mismatched: list[tuple[str, int]]) -> list[str]:
    """Return deterministic reasons why amendment.md does not accept drift."""
    reasons: list[str] = []
    amendment = change_dir / "amendment.md"
    text: str | None = None
    if not amendment.is_file():
        reasons.append("file not found")
    else:
        text = amendment.read_text(encoding="utf-8")
        if not text.strip():
            reasons.append("file is empty")
            text = None
    if text is not None:
        if AMENDMENT_DATE.search(text) is None:
            reasons.append("missing `Date: YYYY-MM-DD` line")
        if AMENDMENT_STATUS.search(text) is None:
            reasons.append("missing `Status:` line")
    mismatched_by_key = {key: actual for key, actual in mismatched}
    if text is not None:
        for key in FACT_ORDER:
            if key not in mismatched_by_key:
                continue
            actual = mismatched_by_key[key]
            if not _has_structured_fact_line(text, key, actual):
                reasons.append(
                    f"missing structured fact line for `{key}` with actual "
                    f"value {actual}")
    referenced = any(
        (change_dir / name).is_file()
        and AMENDMENT_REFERENCE.search(
            (change_dir / name).read_text(encoding="utf-8"))
        for name in ("proposal.md", "design.md", "tasks.md"))
    if not referenced:
        reasons.append(
            "not referenced as amendment.md in proposal.md, design.md or "
            "tasks.md")
    return list(dict.fromkeys(reasons))


def check_change_facts(root: Path, table_path: Path,
                       change_dir: str | Path) -> int:
    """Verify one active or archived change's expected-facts.tsv contract."""
    change_path, phase, path_errors = resolve_change_phase(root, change_dir)
    if path_errors:
        for message in path_errors:
            print(message)
        return 2
    assert change_path is not None and phase is not None
    facts_path = change_path / EXPECTED_FACTS_NAME
    if not facts_path.is_file():
        print(f"{EXPECTED_FACTS_NAME}: file not found: "
              f"{relative_name(root, facts_path)}")
        return 2
    expected, parse_errors = parse_expected_facts(
        facts_path.read_text(encoding="utf-8"))
    if parse_errors:
        for message in parse_errors:
            print(message)
        return 2
    facts, fact_errors = collect_facts(root, table_path)
    if fact_errors:
        for message in fact_errors:
            print(message)
        return 2
    missing_facts = [key for key in FACT_ORDER if key not in facts]
    if missing_facts:
        for key in missing_facts:
            print(f"architecture-facts: computed fact '{key}' is unavailable")
        return 2
    ledger_rows, ledger_errors = corrections.load_corrections(root)
    if ledger_errors:
        for message in ledger_errors:
            print(message)
        print(f"archive-fact-corrections: {len(ledger_errors)} error(s)")
        return 1

    if phase == "active":
        mismatches = [
            (key, expected[key][0], facts[key])
            for key in FACT_ORDER
            if facts[key] != expected[key][0]
        ]
        if not mismatches:
            after = " ".join(
                f"{key}={expected[key][1]}" for key in FACT_ORDER)
            print("change-facts: ok (active; before matches; after: "
                  f"{after})")
            return 0
        for key, want, actual in mismatches:
            print(f"change-facts: {key}: expected before {want}, "
                  f"actual {actual}")
        print(f"change-facts: {len(mismatches)} mismatch(es)")
        return 1

    mismatches = [
        (key, expected[key][1], facts[key])
        for key in FACT_ORDER
        if facts[key] != expected[key][1]
    ]
    if not mismatches:
        print("change-facts: ok (archived; after matches)")
        return 0
    actual_pairs = [(key, actual) for key, _, actual in mismatches]
    amendment_errors = validate_amendment(change_path, actual_pairs)
    if not amendment_errors:
        keys = ", ".join(key for key, _, _ in mismatches)
        print(f"change-facts: ok (archived; amended: {keys})")
        return 0
    matched, ledger_reason = corrections.latest_matching_correction(
        ledger_rows, change_path.name, actual_pairs)
    if matched is not None:
        keys = ", ".join(key for key, _, _ in mismatches)
        print(f"change-facts: ok (archived; corrected by "
              f"{corrections.CORRECTIONS_PATH}: {keys})")
        return 0
    for key, want, actual in mismatches:
        print(f"change-facts: {key}: expected after {want}, actual {actual}")
    print(f"change-facts: {len(mismatches)} mismatch(es)")
    for reason in amendment_errors:
        print(f"amendment.md: {reason}")
    print(f"{corrections.CORRECTIONS_PATH}: {ledger_reason}")
    return 1


# ---------------------------------------------------------------------------
# generated facts region


def facts_body_lines(facts: dict[str, int]) -> list[str]:
    lines = ["| Fact | Value |", "|---|---:|"]
    for key in FACT_ORDER:
        lines.append(f"| `{key}` | {facts[key]} |")
    return lines


def render_facts_block(facts: dict[str, int]) -> str:
    return "\n".join([FACTS_BEGIN, *facts_body_lines(facts), FACTS_END])


def locate_facts_region(doc: str, text: str) -> tuple[int | None, int | None, list[str]]:
    lines = text.splitlines()
    begins = [index for index, line in enumerate(lines)
              if line.strip() == FACTS_BEGIN]
    ends = [index for index, line in enumerate(lines)
            if line.strip() == FACTS_END]
    errors: list[str] = []
    if not begins:
        errors.append(f"{doc}: missing `{FACTS_BEGIN}` marker")
    if not ends:
        errors.append(f"{doc}: missing `{FACTS_END}` marker")
    if len(begins) > 1:
        for index in begins[1:]:
            errors.append(
                f"{doc}:{index + 1}: duplicate `{FACTS_BEGIN}` marker "
                f"(facts region is duplicated or nested)")
    if len(ends) > 1:
        for index in ends[1:]:
            errors.append(f"{doc}:{index + 1}: duplicate `{FACTS_END}` marker")
    if errors:
        return None, None, errors
    begin, end = begins[0], ends[0]
    if end < begin:
        return None, None, [
            f"{doc}:{end + 1}: unbalanced markers: `{FACTS_END}` appears "
            f"before `{FACTS_BEGIN}`"]
    return begin, end, []


def check_facts_region(doc: str, text: str,
                       facts: dict[str, int]) -> list[str]:
    begin, end, errors = locate_facts_region(doc, text)
    if errors:
        return errors
    assert begin is not None and end is not None
    lines = text.splitlines()
    body = lines[begin + 1:end]
    expected = facts_body_lines(facts)
    if body == expected:
        return []
    for index, want in enumerate(expected):
        got = body[index] if index < len(body) else None
        line_no = begin + 2 + index
        if got == want:
            continue
        want_match = FACT_ROW.match(want)
        if want_match is None:
            return [
                f"{doc}:{line_no}: facts table differs from canonical output "
                f"(expected `{want}`; run check_architecture_docs.py --write)"]
        key, want_value = want_match.group(1), want_match.group(2)
        if got is None:
            return [
                f"{doc}:{line_no}: facts region ends early; expected fact "
                f"`{key}` = {want_value}"]
        got_match = FACT_ROW.match(got)
        if got_match is None:
            return [
                f"{doc}:{line_no}: expected fact `{key}` = {want_value}, got "
                f"`{got.strip()}`"]
        got_key, got_value = got_match.group(1), got_match.group(2)
        if got_key != key:
            return [
                f"{doc}:{line_no}: expected fact `{key}`, found `{got_key}` "
                f"(run check_architecture_docs.py --write)"]
        return [
            f"{doc}:{line_no}: fact `{key}` is {got_value}, but repository "
            f"counts {want_value}"]
    if len(body) > len(expected):
        return [
            f"{doc}:{begin + 2 + len(expected)}: unexpected extra line in facts "
            f"region (run check_architecture_docs.py --write)"]
    return [f"{doc}: facts region differs from canonical output "
            f"(run check_architecture_docs.py --write)"]


def rewrite_facts_region(doc: str, text: str,
                         facts: dict[str, int]) -> tuple[str | None, list[str]]:
    begin, end, errors = locate_facts_region(doc, text)
    if errors:
        return None, errors
    assert begin is not None and end is not None
    lines = text.splitlines()
    new_lines = lines[:begin + 1] + facts_body_lines(facts) + lines[end:]
    new_text = "\n".join(new_lines)
    if text.endswith("\n"):
        new_text += "\n"
    return new_text, []


# ---------------------------------------------------------------------------
# ADR index and specification hygiene


def code_fence_mask(lines: list[str]) -> list[bool]:
    """Mark lines inside Markdown fenced code blocks (fence lines included)."""
    mask = [False] * len(lines)
    active: tuple[str, int] | None = None
    for index, line in enumerate(lines):
        if active is None:
            match = FENCE_MARKER.match(line)
            if match is not None:
                marker = match.group(1)
                active = (marker[0], len(marker))
                mask[index] = True
            continue
        mask[index] = True
        closing = CLOSING_FENCE.match(line)
        if (closing is not None and closing.group(1)[0] == active[0]
                and len(closing.group(1)) >= active[1]):
            active = None
    return mask


def markdown_links(line: str) -> list[str]:
    return [match.group(1).strip("<>") for match in MD_LINK.finditer(line)]


def _is_external_link(target: str) -> bool:
    lowered = target.lower()
    return (not target or target.startswith("#")
            or lowered.startswith(("http://", "https://", "mailto:")))


def check_adr_index(root: Path) -> list[str]:
    """Check docs/adr/README.md index completeness and relative links."""
    adr_dir = root / "docs" / "adr"
    readme = root / ADR_README
    errors: list[str] = []
    if not readme.is_file():
        return [f"{ADR_README}: file not found"]
    lines = readme.read_text(encoding="utf-8").splitlines()
    mask = code_fence_mask(lines)
    actual = sorted(
        path.name for path in adr_dir.glob("[0-9][0-9][0-9][0-9]-*.md")
        if path.is_file() and ADR_FILE_NAME.fullmatch(path.name)) \
        if adr_dir.is_dir() else []
    header_index: int | None = None
    for index, line in enumerate(lines):
        if not mask[index] and ADR_INDEX_HEADER.match(line):
            header_index = index
            break
    seen: dict[str, int] = {}
    entries: dict[str, int] = {}
    if header_index is None:
        errors.append(f"{ADR_README}: missing '## ADR index' section")
    else:
        for index in range(header_index + 1, len(lines)):
            if mask[index]:
                continue
            line = lines[index]
            if TOP_LEVEL_HEADER.match(line):
                break
            stripped = line.strip()
            if not stripped.startswith("|"):
                continue
            if _is_table_separator(line):
                continue
            links = markdown_links(line)
            if not links:
                continue
            target = links[0].split("#", 1)[0]
            if target.startswith("./"):
                target = target[2:]
            line_no = index + 1
            if target not in actual:
                kind = ("stale ADR link" if ADR_FILE_NAME.fullmatch(target)
                        else "unknown ADR link")
                errors.append(
                    f"{ADR_README}:{line_no}: {kind} '{target}' does not name "
                    f"an ADR file")
                continue
            if target in seen:
                errors.append(
                    f"{ADR_README}:{line_no}: duplicate ADR index entry "
                    f"'{target}' (first at line {seen[target]})")
                continue
            seen[target] = line_no
            entries[target] = line_no
        for name in actual:
            if name not in seen:
                errors.append(
                    f"{ADR_README}: missing ADR index entry for '{name}'")
    for index, line in enumerate(lines):
        if mask[index]:
            continue
        for target in markdown_links(line):
            if _is_external_link(target):
                continue
            path_part = target.split("#", 1)[0]
            if path_part.startswith("./"):
                path_part = path_part[2:]
            if not path_part:
                continue
            if not (adr_dir / path_part).exists():
                errors.append(
                    f"{ADR_README}:{index + 1}: broken relative link '{target}'")
    return errors


def extract_requirement_body(lines: list[str], start: int) -> str:
    """Mirror OpenSpec extractRequirementBody for lines following a header."""
    body_lines = lines[start + 1:]
    mask = code_fence_mask(body_lines)
    captured: list[str] = []
    metadata: list[str] = []
    for index, line in enumerate(body_lines):
        if mask[index]:
            continue
        if HEADER_LINE.match(line):
            break
        trimmed = line.strip()
        if not trimmed:
            continue
        if METADATA_LINE.match(trimmed):
            metadata.append(trimmed)
            continue
        captured.append(trimmed)
    return "\n".join(captured if captured else metadata)


def _finding_line(purpose_lines: list[tuple[int, str]],
                  leading: bool) -> int | None:
    if leading:
        for line_no, text in purpose_lines:
            if text.strip():
                return line_no
        return None
    text = "\n".join(text for _, text in purpose_lines)
    suffix_at = text.find(PURPOSE_PLACEHOLDER_SUFFIX)
    while suffix_at != -1:
        prefix_at = text.rfind(PURPOSE_PLACEHOLDER_PREFIX, 0, suffix_at)
        if prefix_at != -1:
            offset = text[:prefix_at].count("\n")
            if offset < len(purpose_lines):
                return purpose_lines[offset][0]
            return None
        suffix_at = text.find(PURPOSE_PLACEHOLDER_SUFFIX, suffix_at + 1)
    return None


def _check_spec_purpose(rel: str, lines: list[str]) -> list[str]:
    mask = code_fence_mask(lines)
    header_index: int | None = None
    for index, line in enumerate(lines):
        if not mask[index] and PURPOSE_HEADER.match(line):
            header_index = index
            break
    if header_index is None:
        return [f"{rel}:1: missing `## Purpose` section"]
    purpose_lines: list[tuple[int, str]] = []
    for index in range(header_index + 1, len(lines)):
        if mask[index]:
            continue
        if TOP_LEVEL_HEADER.match(lines[index]):
            break
        purpose_lines.append((index + 1, lines[index]))
    prose = "\n".join(text for _, text in purpose_lines).strip()
    if not prose:
        return [f"{rel}:{header_index + 2}: empty `## Purpose` section"]
    leading = bool(LEADING_MARKER_SHOUTED.match(prose)
                   or LEADING_MARKER_PUNCTUATED.match(prose))
    generated = False
    suffix_at = prose.find(PURPOSE_PLACEHOLDER_SUFFIX)
    while suffix_at != -1:
        if prose.rfind(PURPOSE_PLACEHOLDER_PREFIX, 0, suffix_at) != -1:
            generated = True
            break
        suffix_at = prose.find(PURPOSE_PLACEHOLDER_SUFFIX, suffix_at + 1)
    if not leading and not generated:
        return []
    line_no = _finding_line(purpose_lines, leading) or header_index + 2
    return [f"{rel}:{line_no}: placeholder `## Purpose` description"]


def check_spec_hygiene(root: Path) -> list[str]:
    """Check OpenSpec main specs for concise requirements and real Purpose."""
    specs_dir = root / "openspec" / "specs"
    if not specs_dir.is_dir():
        return []
    errors: list[str] = []
    for path in sorted(specs_dir.rglob("spec.md")):
        if not path.is_file():
            continue
        rel = relative_name(root, path)
        lines = path.read_text(encoding="utf-8").splitlines()
        errors.extend(_check_spec_purpose(rel, lines))
        mask = code_fence_mask(lines)
        for index, line in enumerate(lines):
            if mask[index] or not line.startswith("### Requirement:"):
                continue
            title = line[len("### Requirement:"):].strip()
            body = extract_requirement_body(lines, index)
            if len(body) > 500:
                errors.append(
                    f"{rel}:{index + 1}: requirement '{title}' body is "
                    f"{len(body)} characters (maximum 500)")
    return errors


# ---------------------------------------------------------------------------
# platform configuration: openspec/config.yaml namespace map and claims


PLATFORM_CONFIG = "openspec/config.yaml"
NAMESPACE_MAP_HEADER = re.compile(r"^\s*Namespace & Directory Mapping:\s*$")
MODULE_MAP_ROW = re.compile(
    r"^\s*-\s+nexigen::([a-z][a-z0-9_]*)\s*->\s*(.+?)\s*$")
MODULE_NAME_IN_ROW = re.compile(r"nexigen::([a-z][a-z0-9_]*)")
FORBIDDEN_PLATFORM_CLAIM = re.compile(r"cross[-\s]platform", re.I)


def check_platform_config(root: Path,
                          table_path: Path | None = None) -> list[str]:
    """Validate the Linux-only platform context and config module map.

    Parses `openspec/config.yaml` without PyYAML. The namespace map must
    contain exactly the modules in `cmake/layering.tsv`, each rooted at
    `include/nexigen/<module>/`; missing, extra, duplicate and malformed rows
    fail with deterministic file/line/module diagnostics, and any forbidden
    platform-generalization claim fails naming file, line and token.
    """
    errors: list[str] = []
    config_path = root / PLATFORM_CONFIG
    table = table_path or (root / DEFAULT_TABLE)
    if not table.is_file():
        errors.append(f"{DEFAULT_TABLE}: file not found: {table}")
        ranks: dict[str, int] = {}
    else:
        ranks, table_errors = parse_table(table.read_text(encoding="utf-8"))
        errors.extend(table_errors)
    if not config_path.is_file():
        errors.append(f"{PLATFORM_CONFIG}: file not found")
        return errors
    text = config_path.read_text(encoding="utf-8")
    lines = text.splitlines()
    for number, line in enumerate(lines, start=1):
        for match in FORBIDDEN_PLATFORM_CLAIM.finditer(line):
            token = re.sub(r"\s+", "-", match.group(0).lower())
            errors.append(
                f"{PLATFORM_CONFIG}:{number}: forbidden platform claim "
                f"'{token}'; the supported contract is Linux x86-64 Tier 1 "
                f"and Linux ARM64 Tier 2 experimental only")
    header_index: int | None = None
    for index, line in enumerate(lines):
        if NAMESPACE_MAP_HEADER.match(line):
            header_index = index
            break
    if header_index is None:
        errors.append(
            f"{PLATFORM_CONFIG}: missing 'Namespace & Directory Mapping:' "
            f"section")
        return errors
    mapped: dict[str, int] = {}
    parsed_rows = 0
    index = header_index + 1
    while index < len(lines):
        line_no = index + 1
        raw = lines[index]
        stripped = raw.strip()
        index += 1
        if stripped == "":
            if parsed_rows:
                break
            continue
        if not raw[:1].isspace():
            break
        row = MODULE_MAP_ROW.match(raw)
        if row is None:
            module_match = MODULE_NAME_IN_ROW.search(raw)
            detail = (f" for module '{module_match.group(1)}'"
                      if module_match else "")
            errors.append(
                f"{PLATFORM_CONFIG}:{line_no}: malformed namespace mapping "
                f"row{detail}: expected "
                f"'- nexigen::<module> -> include/nexigen/<module>/, ...'")
            continue
        module, paths_text = row.group(1), row.group(2)
        parsed_rows += 1
        if module in mapped:
            errors.append(
                f"{PLATFORM_CONFIG}:{line_no}: duplicate module mapping "
                f"'{module}' (first at line {mapped[module]})")
            continue
        mapped[module] = line_no
        cells = [cell.strip() for cell in paths_text.split(",")]
        expected = f"include/nexigen/{module}/"
        if not cells or any(not cell for cell in cells):
            errors.append(
                f"{PLATFORM_CONFIG}:{line_no}: malformed path list for module "
                f"'{module}': expected '{expected}' plus non-empty directories")
        elif cells[0] != expected:
            errors.append(
                f"{PLATFORM_CONFIG}:{line_no}: module '{module}' include path "
                f"is '{cells[0]}', expected '{expected}'")
    if parsed_rows == 0:
        errors.append(
            f"{PLATFORM_CONFIG}:{header_index + 1}: namespace map has no "
            f"module rows")
    for module in sorted(ranks):
        if module not in mapped:
            errors.append(
                f"{PLATFORM_CONFIG}: missing module mapping for '{module}' "
                f"(required by {DEFAULT_TABLE})")
    for module, line_no in mapped.items():
        if ranks and module not in ranks:
            errors.append(
                f"{PLATFORM_CONFIG}:{line_no}: module mapping '{module}' is "
                f"not in {DEFAULT_TABLE}")
    return errors


# ---------------------------------------------------------------------------
# authorities: primary targets, library types, header counts


def parse_link_targets(root: Path) -> tuple[dict[str, str], list[str]]:
    path = root / "cmake" / "link-targets.tsv"
    if not path.is_file():
        return {}, [f"cmake/link-targets.tsv: file not found: {path}"]
    primaries: dict[str, list[str]] = {}
    errors: list[str] = []
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) < 3:
            errors.append(
                f"cmake/link-targets.tsv:{number}: expected target, module, role")
            continue
        target, module, role = (cell.strip() for cell in cells[:3])
        if role == "primary":
            primaries.setdefault(module, []).append(target)
    targets: dict[str, str] = {}
    for module, names in sorted(primaries.items()):
        if len(names) == 1:
            targets[module] = names[0]
        else:
            errors.append(
                f"cmake/link-targets.tsv: module `{module}` has {len(names)} "
                f"primary targets: {', '.join(names)}")
    return targets, errors


def parse_library_types(root: Path) -> tuple[dict[str, str], dict[str, str], list[str]]:
    files: list[Path] = []
    top = root / "CMakeLists.txt"
    if top.is_file():
        files.append(top)
    src = root / "src"
    if src.is_dir():
        files.extend(sorted(src.rglob("CMakeLists.txt")))
    declarations: dict[str, list[tuple[str, str]]] = {}
    for path in files:
        rel = path.relative_to(root).as_posix()
        for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if raw.lstrip().startswith("#"):
                continue
            for match in ADD_LIBRARY.finditer(raw):
                target, ctype = match.group(1), match.group(2)
                declarations.setdefault(target, []).append(
                    (ctype, f"{rel}:{number}"))
    types: dict[str, str] = {}
    type_errors: dict[str, str] = {}
    for target, decls in declarations.items():
        if len(decls) == 1:
            types[target] = decls[0][0]
        else:
            places = ", ".join(f"{ctype} at {where}" for ctype, where in decls)
            type_errors[target] = (
                f"target `{target}` has multiple add_library declarations ({places})")
    return types, type_errors, []


def load_authorities(root: Path) -> tuple[Authorities, list[str]]:
    targets, errors = parse_link_targets(root)
    types, type_errors, type_load_errors = parse_library_types(root)
    errors.extend(type_load_errors)
    header_counts, header_errors = module_header_counts(root)
    errors.extend(header_errors)
    return Authorities(targets, types, type_errors, header_counts), errors


def resolve_type(target: str, authorities: Authorities) -> tuple[str | None, str | None]:
    if target in authorities.type_errors:
        return None, authorities.type_errors[target]
    if target in authorities.types:
        return authorities.types[target], None
    return None, (f"target `{target}` has no `add_library(<target> <TYPE>)` "
                  f"declaration")


# ---------------------------------------------------------------------------
# module tables


def _normalised_header(cell: str) -> str:
    return cell.strip().strip("`").strip().lower()


def _is_table_separator(raw: str) -> bool:
    stripped = raw.strip()
    if not stripped.startswith("|"):
        return False
    cells = [cell.strip() for cell in stripped.strip("|").split("|")]
    return bool(cells) and all(TABLE_SEPARATOR.match(cell) for cell in cells)


def _column_role(header: str, cells: list[str]) -> tuple[int | None, int | None, int | None]:
    target_col = type_col = headers_col = None
    for index, cell in enumerate(cells):
        name = _normalised_header(cell)
        if name in ("цель", "target", "cmake-цель", "cmake цель", "cmake target") \
                or "цель" in name or name.endswith("target"):
            target_col = index
        elif name in ("тип", "type"):
            type_col = index
        elif name.startswith("заголов") or name.startswith("header"):
            headers_col = index
    return target_col, type_col, headers_col


def parse_rank_rows(doc: str, text: str) -> tuple[list[RankRow], list[str]]:
    rows: list[RankRow] = []
    errors: list[str] = []
    lines = text.splitlines()
    header_cells: list[str] | None = None
    for index, raw in enumerate(lines):
        number = index + 1
        stripped = raw.strip()
        if stripped.startswith("|"):
            if _is_table_separator(raw):
                continue
            if index + 1 < len(lines) and _is_table_separator(lines[index + 1]):
                header_cells = [cell.strip() for cell in stripped.strip("|").split("|")]
                continue
            cells = [cell.strip() for cell in stripped.strip("|").split("|")]
            if len(cells) < 2:
                continue
            match = RANK_ROW.match(cells[0])
            if match is None:
                continue
            letter, rank_text = match.group(1), match.group(2)
            if letter == "L":
                errors.append(
                    f"{doc}:{number}: rank cell `{cells[0]}` uses the old level "
                    f"numbering; the rank table is the only numbering (use `R<n>`)")
                continue
            module_col = 1
            target_col = type_col = headers_col = None
            if header_cells is not None:
                for col, cell in enumerate(header_cells):
                    name = _normalised_header(cell)
                    if name in ("модуль", "модули", "module", "modules") \
                            or name.startswith("модул") or name.startswith("module"):
                        module_col = col
                target_col, type_col, headers_col = _column_role("", header_cells)
            if module_col >= len(cells):
                errors.append(f"{doc}:{number}: module column is missing")
                continue
            modules: list[str] = []
            for token in cells[module_col].split(","):
                token = token.strip()
                backticked = BACKTICK.match(token)
                if backticked is None:
                    modules = []
                    break
                modules.append(backticked.group(1).strip())
            if not modules:
                errors.append(
                    f"{doc}:{number}: expected a rank row of the form "
                    f"'| R<n> | `module` |' or a comma-separated list of backticked "
                    f"modules, got '{cells[module_col]}'")
                continue
            target = None
            ctype = None
            header_count = None
            if target_col is not None:
                value = cells[target_col] if target_col < len(cells) else ""
                target = value.strip().strip("`").strip() or None
                if target is None:
                    errors.append(
                        f"{doc}:{number}: empty target cell for module "
                        f"`{modules[0]}`")
            if type_col is not None:
                value = cells[type_col] if type_col < len(cells) else ""
                clean = value.strip().strip("`").strip()
                type_match = re.match(
                    r"(STATIC|INTERFACE|SHARED|OBJECT|MODULE)\b", clean)
                if type_match is None:
                    errors.append(
                        f"{doc}:{number}: cannot read library type from `{value}` "
                        f"for module `{modules[0]}`")
                else:
                    ctype = type_match.group(1)
            if headers_col is not None:
                value = cells[headers_col] if headers_col < len(cells) else ""
                clean = value.strip().strip("`").replace(" ", "")
                if not clean.isdigit():
                    errors.append(
                        f"{doc}:{number}: cannot read header count from `{value}` "
                        f"for module `{modules[0]}`")
                else:
                    header_count = int(clean)
            if len(modules) > 1 and (target is not None or ctype is not None
                                     or header_count is not None):
                errors.append(
                    f"{doc}:{number}: metadata columns require one module per row")
            rows.append(RankRow(number, int(rank_text), modules,
                                target, ctype, header_count))
            continue
        if stripped == "":
            header_cells = None
    return rows, errors


def check_document(doc: str, text: str, ranks: dict[str, int],
                   authorities: Authorities | None = None) -> list[str]:
    errors: list[str] = []
    rows, row_errors = parse_rank_rows(doc, text)
    errors.extend(row_errors)
    if not rows and not row_errors:
        errors.append(f"{doc}: no module rank rows found "
                      f"(expected '| R<n> | `module` |')")
    seen: dict[str, int] = {}
    for row in rows:
        for name in row.modules:
            module = module_key(name)
            if module not in ranks:
                errors.append(f"{doc}:{row.line}: module `{name}` is not in "
                              f"{DEFAULT_TABLE}")
                continue
            if module in seen:
                errors.append(f"{doc}:{row.line}: module `{module}` is already "
                              f"listed at line {seen[module]} (one row per module)")
                continue
            seen[module] = row.line
            if row.rank != ranks[module]:
                errors.append(f"{doc}:{row.line}: {module} is documented as "
                              f"R{row.rank}, but {DEFAULT_TABLE} says "
                              f"R{ranks[module]}")
            if authorities is None:
                if row.target is not None or row.ctype is not None \
                        or row.headers is not None:
                    errors.append(
                        f"{doc}:{row.line}: {module} declares metadata columns, "
                        f"but metadata authorities are unavailable")
                continue
            expected_target = authorities.targets.get(module)
            if row.target is not None:
                if expected_target is None:
                    errors.append(
                        f"{doc}:{row.line}: {module} target `{row.target}` is not "
                        f"the primary target of any module in cmake/link-targets.tsv")
                elif row.target != expected_target:
                    errors.append(
                        f"{doc}:{row.line}: {module} target is documented as "
                        f"`{row.target}`, but cmake/link-targets.tsv primary "
                        f"target is `{expected_target}`")
            target_for_type = expected_target or row.target
            if row.ctype is not None:
                if target_for_type is None:
                    errors.append(
                        f"{doc}:{row.line}: {module} library type `{row.ctype}` "
                        f"cannot be resolved: no primary target")
                else:
                    expected_type, type_error = resolve_type(
                        target_for_type, authorities)
                    if type_error is not None:
                        errors.append(f"{doc}:{row.line}: {module}: {type_error}")
                    elif row.ctype != expected_type:
                        errors.append(
                            f"{doc}:{row.line}: {module} library type is "
                            f"documented as {row.ctype}, but `{target_for_type}` "
                            f"is declared {expected_type} by add_library")
            if row.headers is not None:
                expected_headers = authorities.header_counts.get(module)
                if expected_headers is None:
                    errors.append(
                        f"{doc}:{row.line}: {module} header tree not found under "
                        f"include/nexigen/{module}/")
                elif row.headers != expected_headers:
                    errors.append(
                        f"{doc}:{row.line}: {module} header count is documented "
                        f"as {row.headers}, but include/nexigen/{module}/ has "
                        f"{expected_headers}")
    for module in sorted(ranks, key=lambda name: (ranks[name], name)):
        if module not in seen:
            errors.append(f"{doc}: missing module `{module}` "
                          f"(rank R{ranks[module]})")
    return errors


# ---------------------------------------------------------------------------
# mermaid diagram: rank placement and edge parity


def include_edges(root: Path, ranks: dict[str, int]) -> tuple[set[tuple[str, str]], list[str]]:
    files, errors = header_files(root)
    base = root / "include" / "nexigen"
    edges: set[tuple[str, str]] = set()
    for path in files:
        rel = path.relative_to(base)
        if len(rel.parts) < 2:
            continue
        owner = rel.parts[0]
        if owner not in ranks:
            continue
        for raw in path.read_text(encoding="utf-8").splitlines():
            stripped = raw.lstrip()
            if stripped.startswith("//") or stripped.startswith("*") \
                    or stripped.startswith("/*"):
                continue
            match = INCLUDE_MODULE.match(raw)
            if match is None:
                continue
            target = match.group(1)
            if target != owner and target in ranks:
                edges.add((owner, target))
    return edges, errors


def check_diagram(doc: str, text: str, ranks: dict[str, int],
                  actual_edges: set[tuple[str, str]] | None = None) -> list[str]:
    errors: list[str] = []
    block: str | None = None
    start = 0
    for match in MERMAID_BLOCK.finditer(text):
        if "subgraph" in match.group(1) and "ранг" in match.group(1):
            block = match.group(1)
            start = match.start(1)
            break
    if block is None:
        return [f"{doc}: unparsable mermaid map; no "
                f"`subgraph <id>[\"ранг <n> · …\"]` labels found; expected the "
                f"shape `subgraph rank7[\"ранг 7 · …\"]` with node labels "
                f"`[\"<module><br/>…\"]`"]
    start_line = text[:start].count("\n") + 1
    current_id: str | None = None
    current_rank: int | None = None
    seen: dict[str, int] = {}
    node_modules: dict[str, str] = {}
    drawn_edges: dict[tuple[str, str], int] = {}
    parsed = 0
    for index, raw in enumerate(block.splitlines()):
        line_no = start_line + index
        line = raw.strip()
        if line == "" or line.startswith("%%"):
            continue
        subgraph = SUBGRAPH.match(line)
        if subgraph:
            current_id = subgraph.group(1)
            current_rank = int(subgraph.group(2))
            parsed += 1
            continue
        if line == "end":
            current_id = None
            current_rank = None
            continue
        if "subgraph" in line:
            errors.append(f"{doc}:{line_no}: unparsable subgraph; expected "
                          f"`subgraph <id>[\"ранг <n> · …\"]`")
            continue
        arrow = ARROW.match(line)
        if arrow is not None:
            edge = (arrow.group(1), arrow.group(2))
            drawn_edges.setdefault(edge, line_no)
            continue
        node = NODE.match(line)
        if node is None:
            continue
        node_id, label = node.group(1), node.group(2)
        if label.strip().startswith("tools"):
            continue
        ranked = LABEL_RANK.match(label)
        if ranked:
            name = ranked.group(1)
            label_rank = int(ranked.group(2))
            if module_key(name) != "core" or current_rank is not None:
                errors.append(f"{doc}:{line_no}: only the standalone `core` node "
                              f"may carry its rank in the label; `{name}` must "
                              f"sit in a `ранг <n>` subgraph")
                continue
            where = "standalone"
        else:
            name = label.split("<br/>", 1)[0].strip()
            if name == "":
                errors.append(f"{doc}:{line_no}: unparsable node label; "
                              f"expected `<module><br/>…`")
                continue
            if current_rank is None:
                errors.append(f"{doc}:{line_no}: node `{name}` is outside a "
                              f"`ранг <n>` subgraph")
                continue
            label_rank = current_rank
            where = f"in subgraph `{current_id}` (ранг {current_rank})"
        module = module_key(name)
        if module not in ranks:
            errors.append(f"{doc}:{line_no}: diagram lists `{name}`, which is "
                          f"not in {DEFAULT_TABLE}")
            continue
        if module in seen:
            errors.append(f"{doc}:{line_no}: diagram lists `{module}` twice "
                          f"(first at line {seen[module]})")
            continue
        seen[module] = line_no
        node_modules[node_id] = module
        parsed += 1
        if label_rank != ranks[module]:
            errors.append(f"{doc}:{line_no}: `{module}` sits {where}, but "
                          f"{DEFAULT_TABLE} says R{ranks[module]}")
    if parsed == 0:
        errors.append(f"{doc}: the mermaid map is unparsable; expected "
                      f"`subgraph <id>[\"ранг <n> · …\"]` and "
                      f"`[\"<module><br/>…\"]` nodes")
    for module in sorted(ranks, key=lambda name: (ranks[name], name)):
        if module not in seen:
            errors.append(f"{doc}: diagram is missing module `{module}` "
                          f"(rank R{ranks[module]})")
    if actual_edges is not None:
        drawn: set[tuple[str, str]] = set()
        for (left_id, right_id), line_no in sorted(drawn_edges.items(),
                                                   key=lambda item: item[1]):
            if left_id not in node_modules or right_id not in node_modules:
                continue
            edge = (node_modules[left_id], node_modules[right_id])
            drawn.add(edge)
            if edge not in actual_edges:
                errors.append(f"{doc}:{line_no}: extra edge {edge[0]} -> {edge[1]}")
        for left, right in sorted(actual_edges - drawn):
            errors.append(f"{doc}: missing edge {left} -> {right}")
    return errors


# ---------------------------------------------------------------------------
# runner


def relative_name(root: Path, path: Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return str(path)


def _default_fact_docs(root: Path, doc_paths: list[Path]) -> list[Path]:
    paths = list(doc_paths)
    readme = root / README_DOC
    if readme not in paths:
        paths.append(readme)
    return paths


def run(root: Path, table_path: Path, doc_paths: list[Path],
        fact_docs: list[Path] | None = None, write: bool = False) -> int:
    facts, fact_errors = collect_facts(root, table_path)
    if fact_errors:
        for message in fact_errors:
            print(message)
        print(f"architecture-facts: {len(fact_errors)} error(s) in fact sources")
        return 1

    active_errors = check_active_changes(root, facts)
    archived_errors = check_archived_changes(root, facts)
    change_errors = active_errors + archived_errors
    if fact_docs is None:
        fact_docs = _default_fact_docs(root, doc_paths)

    if write:
        if change_errors:
            for message in change_errors:
                print(message)
            print(f"architecture-facts: {len(change_errors)} mismatch(es)")
            return 1
        new_texts: dict[Path, str] = {}
        errors: list[str] = []
        for path in fact_docs:
            name = relative_name(root, path)
            if not path.is_file():
                errors.append(f"{name}: document not found")
                continue
            text = path.read_text(encoding="utf-8")
            rewritten, rewrite_errors = rewrite_facts_region(name, text, facts)
            errors.extend(rewrite_errors)
            if rewritten is not None and rewritten != text:
                new_texts[path] = rewritten
        if errors:
            for message in errors:
                print(message)
            print(f"architecture-facts: {len(errors)} mismatch(es)")
            return 1
        for path, text in new_texts.items():
            path.write_text(text, encoding="utf-8")
        print(f"architecture-facts: updated {len(new_texts)} document(s)")
        return 0

    if table_path.is_file():
        ranks, errors = parse_table(table_path.read_text(encoding="utf-8"))
    else:
        ranks, errors = {}, [f"architecture-docs: rank table not found: {table_path}"]
    errors.extend(change_errors)

    authorities, authority_errors = load_authorities(root)
    errors.extend(authority_errors)
    actual_edges, edge_errors = include_edges(root, ranks)
    errors.extend(edge_errors)

    checked = 0
    for path in doc_paths:
        name = relative_name(root, path)
        if not path.is_file():
            errors.append(f"{name}: document not found")
            continue
        text = path.read_text(encoding="utf-8")
        errors.extend(check_document(name, text, ranks, authorities))
        if name == DIAGRAM_DOC:
            errors.extend(check_diagram(name, text, ranks, actual_edges))
        checked += 1

    fact_checked = 0
    for path in fact_docs:
        name = relative_name(root, path)
        if not path.is_file():
            errors.append(f"{name}: document not found")
            continue
        text = path.read_text(encoding="utf-8")
        errors.extend(check_facts_region(name, text, facts))
        fact_checked += 1

    errors.extend(check_adr_index(root))
    errors.extend(check_spec_hygiene(root))
    errors.extend(check_platform_config(root, table_path))

    if errors:
        for message in errors:
            print(message)
        print(f"architecture-docs: {len(errors)} mismatch(es)")
        return 1
    print(f"architecture-docs: ok ({len(ranks)} modules x {checked} document(s), "
          f"{fact_checked} facts region(s) and the diagram)")
    return 0


# ---------------------------------------------------------------------------
# synthetic self-test for the text parsers (independent of the repository)


SELFTEST_RANKS = {
    "core": 0,
    "runtime": 1,
    "chrono": 2,
    "com": 2,
    "contracts": 3,
    "diagnostics": 3,
    "logging": 3,
    "metrics": 3,
    "tracing": 3,
    "recorder": 4,
    "phm": 4,
    "sm": 4,
    "app": 5,
    "synchro": 5,
    "exec": 6,
    "hw": 6,
    "hub": 7,
    "canopen": 7,
}


def _doc_text(ranks: dict[str, int]) -> str:
    groups: dict[int, list[str]] = {}
    for module, rank in ranks.items():
        groups.setdefault(rank, []).append(module)
    lines = ["# Document", "", "| Слой | Модули | Назначение |", "|---|---|---|"]
    for rank in sorted(groups):
        modules = ", ".join(f"`{module}`" for module in sorted(groups[rank]))
        lines.append(f"| R{rank} | {modules} | purpose |")
    return "\n".join(lines) + "\n"


def _diagram_text(ranks: dict[str, int],
                  placement: dict[str, int] | None = None) -> str:
    placement = placement or {}
    groups: dict[int, list[str]] = {}
    for module, rank in ranks.items():
        target = placement.get(module, rank)
        if target == 0:
            continue
        groups.setdefault(target, []).append(module)
    lines = ["```mermaid", "flowchart TB"]
    for rank in sorted(groups, reverse=True):
        lines.append(f'    subgraph rank{rank}["ранг {rank} · group"]')
        for module in sorted(groups[rank]):
            lines.append(f'        N_{module.upper()}["{module}<br/>purpose"]')
        lines.append("    end")
        lines.append("")
    lines.append('    CORE["core · ранг 0<br/>purpose"]')
    lines.append("```")
    return "\n".join(lines) + "\n"


def _selftest() -> int:
    ranks = dict(SELFTEST_RANKS)
    doc = _doc_text(ranks)
    diagram = _diagram_text(ranks)
    cases: list[tuple[str, bool]] = []

    def expect(name: str, errors: list[str], needle: str) -> None:
        cases.append((name, any(needle in error for error in errors)))

    cases.append(("passing document", not check_document("doc.md", doc, ranks)))
    cases.append(("passing diagram", not check_diagram("diagram.md", diagram, ranks)))

    wrong_rank = doc.replace("| R6 | `exec`, `hw` |", "| R3 | `exec`, `hw` |")
    expect("wrong rank", check_document("doc.md", wrong_rank, ranks),
           "exec is documented as R3")

    missing = _doc_text({m: r for m, r in ranks.items() if m != "runtime"})
    expect("missing module", check_document("doc.md", missing, ranks),
           "missing module `runtime`")

    duplicate = doc + "| R4 | `recorder` | again |\n"
    expect("duplicate row", check_document("doc.md", duplicate, ranks),
           "already listed")

    old_level = doc.replace("| R0 | `core` |", "| L0 | `core` |")
    expect("L<n> cell", check_document("doc.md", old_level, ranks),
           "rank table is the only numbering")

    misplaced = _diagram_text(ranks, {"exec": 5})
    expect("misplaced diagram node", check_diagram("diagram.md", misplaced, ranks),
           "`exec` sits in subgraph")

    ranked_label = diagram.replace('HUB["hub<br/>purpose"]',
                                   'HUB["hub · ранг 4<br/>purpose"]')
    expect("rank label outside core",
           check_diagram("diagram.md", ranked_label, ranks),
           "only the standalone `core` node")

    unparsable = ("```mermaid\nflowchart TB\n"
                  '    subgraph rank7["обсерватория"]\n'
                  '        HUB["hub<br/>purpose"]\n'
                  "    end\n```\n")
    expect("unparsable diagram", check_diagram("diagram.md", unparsable, ranks),
           "unparsable")

    facts = {key: index + 1 for index, key in enumerate(FACT_ORDER)}
    facts_block = render_facts_block(facts)
    fact_doc = "# Docs\n\n" + facts_block + "\n"
    cases.append(("facts region passes",
                  not check_facts_region("doc.md", fact_doc, facts)))
    stale = fact_doc.replace("| `modules` | 1 |", "| `modules` | 99 |")
    expect("stale fact", check_facts_region("doc.md", stale, facts),
           "fact `modules` is 99")
    missing_marker = fact_doc.replace(FACTS_END, "")
    expect("missing end marker", check_facts_region("doc.md", missing_marker, facts),
           "missing")

    expected_tsv = EXPECTED_FACTS_HEADER + "\n" + "".join(
        f"{key}\t{facts[key]}\t{facts[key] + 1}\n" for key in FACT_ORDER)
    parsed, parse_errors = parse_expected_facts(expected_tsv + "\n")
    cases.append((
        "expected facts parse",
        not parse_errors
        and parsed["modules"] == (facts["modules"], facts["modules"] + 1)
        and list(parsed.keys()) == list(FACT_ORDER)))
    _, errors = parse_expected_facts(
        expected_tsv.replace(EXPECTED_FACTS_HEADER, "fact\tbefore\tafter"))
    expect("expected facts header", errors, "expected header")
    _, errors = parse_expected_facts(expected_tsv + "modules\t1\n")
    expect("expected facts fields", errors, "expected 3 tab-separated fields")
    _, errors = parse_expected_facts(expected_tsv + "modules\t1\t1\n")
    expect("expected facts duplicate", errors, "declared twice")
    _, errors = parse_expected_facts(expected_tsv.replace(
        f"modules\t{facts['modules']}\t{facts['modules'] + 1}",
        "mystery\t1\t1"))
    expect("expected facts unknown", errors, "unknown fact 'mystery'")
    _, errors = parse_expected_facts(expected_tsv.replace(
        f"modules\t{facts['modules']}\t{facts['modules'] + 1}",
        "modules\tx\t1"))
    expect("expected facts non-integer", errors, "non-negative base-10 integer")
    _, errors = parse_expected_facts(expected_tsv.replace(
        f"modules\t{facts['modules']}\t{facts['modules'] + 1}",
        "modules\t-1\t1"))
    expect("expected facts negative", errors, "non-negative base-10 integer")
    _, errors = parse_expected_facts(expected_tsv.replace(
        f"modules\t{facts['modules']}\t{facts['modules'] + 1}\n", ""))
    expect("expected facts missing", errors, "missing fact 'modules'")

    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        active = root / "openspec" / "changes" / "active-one"
        archived = (root / "openspec" / "changes" / "archive" /
                    "2026-12-19-archived-one")
        active.mkdir(parents=True)
        archived.mkdir(parents=True)
        path, phase, errors = resolve_change_phase(
            root, "openspec/changes/active-one")
        cases.append((
            "active change phase",
            not errors and path == active.resolve() and phase == "active"))
        expect("active change missing expected facts",
               check_active_changes(root, facts),
               "openspec/changes/active-one/expected-facts.tsv: file not "
               "found")
        (active / EXPECTED_FACTS_NAME).write_text(
            expected_tsv, encoding="utf-8")
        cases.append((
            "active change valid expected facts",
            not check_active_changes(root, facts)))
        (active / EXPECTED_FACTS_NAME).write_text(
            expected_tsv.replace(EXPECTED_FACTS_HEADER, "fact\tbefore\tafter"),
            encoding="utf-8")
        expect("active change malformed expected facts",
               check_active_changes(root, facts),
               "openspec/changes/active-one/expected-facts.tsv:1: "
               "expected header")
        (active / EXPECTED_FACTS_NAME).write_text(
            expected_tsv.replace(
                f"modules\t{facts['modules']}\t{facts['modules'] + 1}",
                f"modules\t{facts['modules'] + 5}\t{facts['modules'] + 1}"),
            encoding="utf-8")
        expect("active change before mismatch",
               check_active_changes(root, facts),
               f"openspec/changes/active-one/expected-facts.tsv: modules: "
               f"expected before {facts['modules'] + 5}, "
               f"actual {facts['modules']}")
        (active / EXPECTED_FACTS_NAME).write_text(
            expected_tsv, encoding="utf-8")
        path, phase, errors = resolve_change_phase(
            root, "openspec/changes/archive/2026-12-19-archived-one")
        cases.append((
            "archived change phase",
            not errors and path == archived.resolve() and phase == "archived"))
        cases.append((
            "archived legacy accepted",
            not check_archived_changes(root, facts)))
        archived_tsv = EXPECTED_FACTS_HEADER + "\n" + "".join(
            f"{key}\t{facts[key]}\t{facts[key]}\n" for key in FACT_ORDER)
        (archived / EXPECTED_FACTS_NAME).write_text(
            archived_tsv, encoding="utf-8")
        cases.append((
            "archived matching after accepted",
            not check_archived_changes(root, facts)))
        stale_archived_tsv = archived_tsv.replace(
            f"requirements\t{facts['requirements']}\t"
            f"{facts['requirements']}",
            f"requirements\t{facts['requirements']}\t"
            f"{facts['requirements'] - 1}")
        (archived / EXPECTED_FACTS_NAME).write_text(
            stale_archived_tsv, encoding="utf-8")
        expect("archived stale rejected",
               check_archived_changes(root, facts),
               f"openspec/changes/archive/2026-12-19-archived-one/"
               f"expected-facts.tsv: requirements: expected after "
               f"{facts['requirements'] - 1}, actual {facts['requirements']}")
        expect("archived stale amendment reason",
               check_archived_changes(root, facts),
               "amendment.md: file not found")
        (archived / "proposal.md").write_text(
            "See amendment.md for the correction.\n", encoding="utf-8")
        (archived / "amendment.md").write_text(
            "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
            f"- requirements: **{facts['requirements']}**\n",
            encoding="utf-8")
        cases.append((
            "archived valid amendment accepted",
            not check_archived_changes(root, facts)))
        ledger_path = root / corrections.CORRECTIONS_PATH
        ledger_path.parent.mkdir(parents=True, exist_ok=True)
        valid_row = corrections.correction_row(
            archived.name, "2026-12-19", "active-one", "legacy amendment",
            facts)
        ledger_path.write_text(
            corrections.CORRECTIONS_VERSION_HEADER + "\n"
            + corrections.CORRECTIONS_HEADER + "\n" + valid_row + "\n",
            encoding="utf-8")
        (archived / "amendment.md").unlink()
        cases.append((
            "archived valid ledger correction accepted",
            not check_archived_changes(root, facts)))
        stale_row = corrections.correction_row(
            archived.name, "2026-12-19", "active-one", "stale",
            dict(facts, requirements=facts["requirements"] + 1))
        ledger_path.write_text(
            corrections.CORRECTIONS_VERSION_HEADER + "\n"
            + corrections.CORRECTIONS_HEADER + "\n" + stale_row + "\n",
            encoding="utf-8")
        expect("archived stale ledger rejected",
               check_archived_changes(root, facts),
               "stale latest ledger row")
        bad_successor = corrections.correction_row(
            archived.name, "2026-12-19", "retire-nexigen-hub-preflight",
            "bad successor", facts)
        ledger_path.write_text(
            corrections.CORRECTIONS_VERSION_HEADER + "\n"
            + corrections.CORRECTIONS_HEADER + "\n" + bad_successor + "\n",
            encoding="utf-8")
        expect("unknown successor ledger rejected",
               check_archived_changes(root, facts),
               "unknown successor 'retire-nexigen-hub-preflight'")
        ledger_path.write_text("bad header\n", encoding="utf-8")
        expect("malformed ledger rejected globally",
               check_archived_changes(root, facts),
               corrections.CORRECTIONS_PATH)
        (archived / "amendment.md").write_text(
            "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
            f"- requirements: **{facts['requirements']}**\n",
            encoding="utf-8")
        ledger_path.unlink()
        (archived / EXPECTED_FACTS_NAME).write_text(
            stale_archived_tsv.replace(EXPECTED_FACTS_HEADER, "bad header"),
            encoding="utf-8")
        expect("archived malformed rejected",
               check_archived_changes(root, facts),
               "openspec/changes/archive/2026-12-19-archived-one/"
               "expected-facts.tsv:1: expected header")
        _, _, errors = resolve_change_phase(
            root, "openspec/changes/archive")
        expect("archive root rejected", errors, "expected openspec/changes/")
        _, _, errors = resolve_change_phase(
            root, "openspec/changes/active-one/nested")
        expect("nested change rejected", errors, "expected openspec/changes/")
        _, _, errors = resolve_change_phase(
            root, "openspec/changes/missing-one")
        expect("missing change rejected", errors, "change directory not found")

        drift = archived
        mismatched = [("requirements", 1519), ("archived_changes", 331)]
        (drift / "proposal.md").write_text(
            "See amendment.md for the correction.\n", encoding="utf-8")
        amendment = drift / "amendment.md"
        valid_amendment = (
            "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
            "- requirements: **1519**\n"
            "archived changes = 331 (after split)\n")
        amendment.write_text(valid_amendment, encoding="utf-8")
        cases.append((
            "valid amendment",
            not validate_amendment(drift, mismatched)))
        for name, body in (
                ("amendment plain form", "requirements: 1519\n"
                 "archived changes: 331\n"),
                ("amendment bullet form", "- requirements: **1519**\n"
                 "- archived changes: 331\n"),
                ("amendment backtick form", "- `requirements`: 1519\n"
                 "- `archived changes`: 331\n"),
                ("amendment equals form", "requirements = 1519\n"
                 "archived changes = 331\n")):
            amendment.write_text(
                "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n" + body,
                encoding="utf-8")
            cases.append((name, not validate_amendment(drift, mismatched)))
        amendment.write_text(
            valid_amendment.replace("Date: 2026-12-19\n", ""),
            encoding="utf-8")
        expect("amendment missing date",
               validate_amendment(drift, mismatched), "Date:")
        amendment.write_text(
            valid_amendment.replace("Status: accepted\n", ""),
            encoding="utf-8")
        expect("amendment missing status",
               validate_amendment(drift, mismatched), "Status:")
        amendment.write_text(
            valid_amendment.replace("1519", "999"), encoding="utf-8")
        expect("amendment wrong value",
               validate_amendment(drift, mismatched),
               "missing structured fact line for `requirements` with actual "
               "value 1519")
        amendment.write_text(
            valid_amendment.replace("requirements", "reqs"),
            encoding="utf-8")
        expect("amendment missing fact name",
               validate_amendment(drift, mismatched),
               "missing structured fact line for `requirements` with actual "
               "value 1519")
        amendment.write_text(
            "# Amendment\n\nDate: 2026-12-19\nStatus: accepted\n\n"
            "requirements actual 1519\n"
            "the archived changes count is 331\n",
            encoding="utf-8")
        expect("amendment prose only rejected",
               validate_amendment(drift, mismatched),
               "missing structured fact line for `requirements` with actual "
               "value 1519")
        expect("amendment prose archived rejected",
               validate_amendment(drift, mismatched),
               "missing structured fact line for `archived_changes` with "
               "actual value 331")
        amendment.write_text(valid_amendment, encoding="utf-8")
        (drift / "proposal.md").write_text(
            "See ./amendment.md for the correction.\n", encoding="utf-8")
        cases.append((
            "amendment relative path reference",
            not validate_amendment(drift, mismatched)))
        (drift / "proposal.md").write_text(
            "See [amendment.md](amendment.md) for the correction.\n",
            encoding="utf-8")
        cases.append((
            "amendment markdown link reference",
            not validate_amendment(drift, mismatched)))
        (drift / "proposal.md").write_text(
            "See old-amendment.md for the correction.\n", encoding="utf-8")
        expect("amendment substring name rejected",
               validate_amendment(drift, mismatched),
               "not referenced as amendment.md")
        (drift / "proposal.md").write_text(
            "See amendment.md.bak for the correction.\n", encoding="utf-8")
        expect("amendment substring suffix rejected",
               validate_amendment(drift, mismatched),
               "not referenced as amendment.md")
        (drift / "proposal.md").write_text(
            "No pointer here.\n", encoding="utf-8")
        expect("amendment unreferenced",
               validate_amendment(drift, mismatched),
               "not referenced as amendment.md")
        amendment.unlink()
        expect("amendment missing file",
               validate_amendment(drift, mismatched), "file not found")

    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        adr = root / "docs" / "adr"
        adr.mkdir(parents=True)
        (adr / "0001-first.md").write_text("# ADR 0001 — First\n", encoding="utf-8")
        (adr / "0002-second.md").write_text("# ADR 0002 — Second\n", encoding="utf-8")
        readme = adr / "README.md"
        passing_readme = (
            "# ADRs\n\n## Current decisions by area\n\n"
            "- [First](0001-first.md)\n\n## ADR index\n\n"
            "| ADR | Title | Status | Area |\n|---|---|---|---|\n"
            "| [0001](0001-first.md) | First | Accepted | A |\n"
            "| [0002](0002-second.md) | Second | Accepted | B |\n")
        readme.write_text(passing_readme, encoding="utf-8")
        cases.append(("passing ADR index", not check_adr_index(root)))
        readme.write_text(
            passing_readme.replace(
                "| [0002](0002-second.md) | Second | Accepted | B |\n", ""),
            encoding="utf-8")
        expect("ADR index missing ADR", check_adr_index(root),
               "missing ADR index entry for '0002-second.md'")
        readme.write_text(
            passing_readme.replace(
                "| [0002](0002-second.md) | Second | Accepted | B |\n",
                "| [0002](0002-second.md) | Second | Accepted | B |\n"
                "| [0002](0002-second.md) | Again | Accepted | B |\n"),
            encoding="utf-8")
        expect("ADR index duplicate", check_adr_index(root),
               "duplicate ADR index entry '0002-second.md'")
        readme.write_text(
            passing_readme.replace("[0002](0002-second.md)",
                                   "[0002](0099-stale.md)"),
            encoding="utf-8")
        expect("ADR index stale link", check_adr_index(root),
               "stale ADR link '0099-stale.md'")
        readme.write_text(
            passing_readme.replace("[0002](0002-second.md)",
                                   "[0002](other.md)"),
            encoding="utf-8")
        expect("ADR index unknown link", check_adr_index(root),
               "unknown ADR link 'other.md'")
        readme.write_text(
            passing_readme.replace("[First](0001-first.md)",
                                   "[First](missing.md)"),
            encoding="utf-8")
        expect("ADR index broken area link", check_adr_index(root),
               "broken relative link 'missing.md'")

        specs = root / "openspec" / "specs" / "quality" / "demo"
        specs.mkdir(parents=True)
        spec = specs / "spec.md"
        purpose = ("Defines a synthetic capability used only by the parser "
                   "self-test.")
        passing_spec = (
            "# Demo Specification\n\n## Purpose\n\n" + purpose + "\n\n"
            "## Requirements\n\n### Requirement: Short body\n\n"
            "The system SHALL do the documented thing.\n\n"
            "#### Scenario: It works\n\n- **WHEN** called\n"
            "- **THEN** it works\n")
        spec.write_text(passing_spec, encoding="utf-8")
        cases.append(("passing specification hygiene",
                      not check_spec_hygiene(root)))
        long_body = "The system SHALL " + ("x" * 501) + ".\n"
        spec.write_text(
            passing_spec.replace("The system SHALL do the documented thing.",
                                 long_body),
            encoding="utf-8")
        expect("long requirement body", check_spec_hygiene(root),
               "requirement 'Short body' body is")
        spec.write_text(
            passing_spec.replace(purpose,
                "TBD - created by archiving change demo. Update Purpose after archive."),
            encoding="utf-8")
        expect("placeholder Purpose", check_spec_hygiene(root),
               "placeholder `## Purpose`")
        spec.write_text(
            passing_spec.replace("## Purpose\n\n" + purpose + "\n\n", ""),
            encoding="utf-8")
        expect("missing Purpose", check_spec_hygiene(root),
               "missing `## Purpose`")
        spec.write_text(
            passing_spec.replace("## Purpose\n\n" + purpose + "\n\n",
                                 "## Purpose\n\n\n## Requirements\n"),
            encoding="utf-8")
        expect("empty Purpose", check_spec_hygiene(root),
               "empty `## Purpose`")

        facts_root = root / "facts"
        (facts_root / "cmake").mkdir(parents=True)
        (facts_root / "cmake" / "layering.tsv").write_text(
            "# module\trank\tnote\ncore\t0\tvocabulary\n", encoding="utf-8")
        (facts_root / "include" / "nexigen" / "core").mkdir(parents=True)
        (facts_root / "include" / "nexigen" / "core" / "a.hpp").write_text(
            "#pragma once\n", encoding="utf-8")
        (facts_root / "src" / "core").mkdir(parents=True)
        (facts_root / "src" / "core" / "a.cpp").write_text("", encoding="utf-8")
        (facts_root / "tools" / "nexigen-a").mkdir(parents=True)
        (facts_root / "openspec" / "specs" / "q" / "c").mkdir(parents=True)
        (facts_root / "openspec" / "specs" / "q" / "c" / "spec.md").write_text(
            "# C\n\n### Requirement: R\n\n#### Scenario: S\n", encoding="utf-8")
        (facts_root / "openspec" / "changes" / "archive").mkdir(parents=True)
        facts_adr = facts_root / "docs" / "adr"
        facts_adr.mkdir(parents=True)
        (facts_adr / "README.md").write_text("# ADRs\n", encoding="utf-8")
        (facts_adr / "0001-test.md").write_text("# ADR\n", encoding="utf-8")
        adr_facts, adr_errors = collect_facts(facts_root)
        cases.append((
            "ADR count excludes README",
            not adr_errors and adr_facts.get("adrs") == 1))

    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        (root / "cmake").mkdir(parents=True)
        (root / "cmake" / "layering.tsv").write_text(
            "# module\trank\tnote\ncore\t0\tvocab\nruntime\t1\tthreads\n",
            encoding="utf-8")
        config = root / PLATFORM_CONFIG
        config.parent.mkdir(parents=True)
        valid_config = (
            "schema: spec-driven\n\ncontext: |\n"
            "  Project: nexigen-cpp — Linux-only C++23 core library.\n"
            "  Namespace & Directory Mapping:\n"
            "  - nexigen::core    -> include/nexigen/core/, src/core/\n"
            "  - nexigen::runtime -> include/nexigen/runtime/, src/runtime/\n"
            "\n  Strict mandates follow.\n")
        config.write_text(valid_config, encoding="utf-8")
        cases.append((
            "valid platform config",
            not check_platform_config(root)))
        config.write_text(
            valid_config.replace(
                "  - nexigen::runtime -> include/nexigen/runtime/, "
                "src/runtime/\n", ""),
            encoding="utf-8")
        expect("platform config missing module",
               check_platform_config(root),
               "missing module mapping for 'runtime'")
        config.write_text(
            valid_config.replace(
                "  - nexigen::runtime",
                "  - nexigen::ghost  -> include/nexigen/ghost/, src/ghost/\n"
                "  - nexigen::runtime"),
            encoding="utf-8")
        expect("platform config extra module",
               check_platform_config(root),
               "module mapping 'ghost' is not in cmake/layering.tsv")
        config.write_text(
            valid_config.replace(
                "  - nexigen::runtime",
                "  - nexigen::core    -> include/nexigen/core/, src/core/\n"
                "  - nexigen::runtime"),
            encoding="utf-8")
        expect("platform config duplicate module",
               check_platform_config(root),
               "duplicate module mapping 'core'")
        config.write_text(
            valid_config.replace(
                "  - nexigen::runtime -> include/nexigen/runtime/, "
                "src/runtime/",
                "  - nexigen::runtime include/nexigen/runtime/"),
            encoding="utf-8")
        expect("platform config malformed row",
               check_platform_config(root),
               "malformed namespace mapping row for module 'runtime'")
        config.write_text(
            valid_config.replace(
                "nexigen::runtime -> include/nexigen/runtime/",
                "nexigen::runtime -> include/nexigen/other/"),
            encoding="utf-8")
        expect("platform config wrong include path",
               check_platform_config(root),
               "module 'runtime' include path is 'include/nexigen/other/'")
        config.write_text(
            valid_config.replace(
                "Project: nexigen-cpp — Linux-only C++23 core library.",
                "Project: nexigen-cpp — cross-platform C++23 core library."),
            encoding="utf-8")
        errors = check_platform_config(root)
        expect("platform config forbidden claim",
               errors,
               f"{PLATFORM_CONFIG}:4: forbidden platform claim 'cross-platform'")

    failed = [name for name, ok in cases if not ok]
    for name, ok in cases:
        print(f"self-test: {'ok  ' if ok else 'FAIL'} {name}")
    if failed:
        print(f"self-test: {len(failed)} scenario(s) failed")
        return 1
    print(f"self-test: ok ({len(cases)} scenarios)")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description=__doc__.splitlines()[0],
        epilog="Default check mode validates active and archived change "
               "expected-facts.tsv records (archived drift requires a valid "
               "amendment.md or matching archive-fact-corrections ledger row).")
    parser.add_argument("--root", default=".")
    parser.add_argument("--table", default=DEFAULT_TABLE)
    parser.add_argument("--docs", nargs="+", default=list(DEFAULT_DOCS))
    parser.add_argument("--write", action="store_true",
                        help="rewrite the facts region in covered documents")
    parser.add_argument("--show-facts", action="store_true",
                        help="print the computed facts and exit")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--check-change-facts", metavar="DIR",
                        help="verify one change's expected-facts.tsv "
                             "(active before/after or archived after/amendment/ledger; "
                             "read-only, incompatible with --write)")
    args = parser.parse_args(argv)
    root = Path(args.root).resolve()
    table = Path(args.table)
    if not table.is_absolute():
        table = root / table
    if args.check_change_facts is not None and args.write:
        print("change-facts: --check-change-facts cannot be combined with --write")
        return 2
    if args.self_test:
        return _selftest()
    if args.check_change_facts is not None:
        return check_change_facts(root, table, args.check_change_facts)
    if args.show_facts:
        facts, errors = collect_facts(root, table)
        for message in errors:
            print(message)
        if errors:
            return 1
        for key in FACT_ORDER:
            if key in facts:
                print(f"{key}: {facts[key]}")
        return 0
    docs = []
    for doc in args.docs:
        path = Path(doc)
        if not path.is_absolute():
            path = root / path
        docs.append(path)
    return run(root, table, docs, write=args.write)


if __name__ == "__main__":
    sys.exit(main())
