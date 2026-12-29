#!/usr/bin/env python3
"""Strict parser and matcher for the append-only archived-fact corrections ledger.

`quality/archive-fact-corrections.tsv` records full fact snapshots that qualify
archived `expected-facts.tsv` drift as an alternative to per-archive legacy
`amendment.md` files (ADR 0127). The ledger is append-only: the latest row per
archive wins, exact duplicate rows are rejected and malformed data fails closed.
"""

from __future__ import annotations

import datetime as _dt
import re
from pathlib import Path

CORRECTIONS_PATH = "quality/archive-fact-corrections.tsv"
CORRECTIONS_VERSION_HEADER = "# archive_fact_corrections 1"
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
METADATA_COLUMNS = ("archive", "date", "status", "successor", "reason")
COLUMNS = METADATA_COLUMNS + FACT_ORDER
CORRECTIONS_HEADER = "# " + "\t".join(COLUMNS)
ARCHIVE_NAME = re.compile(r"^\d{4}-\d{2}-\d{2}-[A-Za-z0-9._-]+$")
ISO_DATE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
SLUG = re.compile(r"^[A-Za-z0-9]+(?:[-_][A-Za-z0-9]+)*$")


def valid_slug(value: str) -> bool:
    return bool(value) and SLUG.fullmatch(value) is not None


def successor_resolves(root: Path, successor: str) -> bool:
    """Return True for an active change directory or archived change match."""
    if not valid_slug(successor):
        return False
    if (root / "openspec" / "changes" / successor).is_dir():
        return True
    archive_dir = root / "openspec" / "changes" / "archive"
    if not archive_dir.is_dir():
        return False
    return any(
        path.is_dir()
        and (path.name == successor or path.name.endswith("-" + successor))
        for path in archive_dir.iterdir())


def valid_iso_date(value: str) -> bool:
    if ISO_DATE.fullmatch(value) is None:
        return False
    try:
        _dt.date.fromisoformat(value)
    except ValueError:
        return False
    return True


def _valid_reason(value: str) -> bool:
    return bool(value.strip()) and not any(
        char in value for char in ("\t", "\r", "\n"))


def parse_corrections(root: Path, text: str
                      ) -> tuple[list[dict[str, object]], list[str]]:
    """Parse and strictly validate the corrections ledger text.

    Returns `(rows, errors)`. Each row is a dict with metadata keys, the eleven
    canonical fact keys as non-negative ints plus a `facts` mapping and line.
    """
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    lines = text.splitlines()
    if len(lines) < 1 or lines[0] != CORRECTIONS_VERSION_HEADER:
        errors.append(
            f"{CORRECTIONS_PATH}:1: expected version header "
            f"'{CORRECTIONS_VERSION_HEADER}'")
    if len(lines) < 2 or lines[1] != CORRECTIONS_HEADER:
        errors.append(
            f"{CORRECTIONS_PATH}:2: expected 16-column header "
            f"'{CORRECTIONS_HEADER}'")
    if errors:
        return rows, errors
    seen: dict[tuple[str, ...], int] = {}
    for number, raw in enumerate(lines[2:], start=3):
        if raw == "":
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != len(COLUMNS):
            errors.append(
                f"{CORRECTIONS_PATH}:{number}: expected {len(COLUMNS)} "
                f"tab-separated cells, got {len(cells)}")
            continue
        row_errors: list[str] = []

        def cell_error(index: int, message: str) -> None:
            row_errors.append(
                f"{CORRECTIONS_PATH}:{number}: cell {index + 1} "
                f"({COLUMNS[index]}): {message}")

        archive, date, status, successor, reason = cells[:5]
        if ARCHIVE_NAME.fullmatch(archive) is None:
            cell_error(0, "invalid archived change name")
        else:
            archive_path = root / "openspec" / "changes" / "archive" / archive
            if (not archive_path.is_dir()
                    or not (archive_path / "expected-facts.tsv").is_file()):
                cell_error(
                    0, f"unknown archive '{archive}' without expected-facts.tsv")
        if not valid_iso_date(date):
            cell_error(1, "invalid ISO date (expected YYYY-MM-DD)")
        if status.lower() != "accepted":
            cell_error(2, "status must be 'accepted'")
        if not valid_slug(successor):
            cell_error(3, "invalid non-empty successor slug")
        elif not successor_resolves(root, successor):
            cell_error(
                3, f"unknown successor '{successor}' (expected an active "
                   "change directory or archived change name/suffix)")
        if not _valid_reason(reason):
            cell_error(4, "reason must be non-empty without tabs or newlines")
        facts: dict[str, int] = {}
        for offset, key in enumerate(FACT_ORDER, start=5):
            value = cells[offset]
            if not value.isdigit():
                cell_error(offset, "expected non-negative integer fact")
                continue
            facts[key] = int(value)
        if row_errors:
            errors.extend(row_errors)
            continue
        raw_key = tuple(cells)
        if raw_key in seen:
            errors.append(
                f"{CORRECTIONS_PATH}:{number}: duplicate ledger row for "
                f"archive '{archive}' (first at line {seen[raw_key]})")
            continue
        seen[raw_key] = number
        row: dict[str, object] = {
            "archive": archive,
            "date": date,
            "status": "accepted",
            "successor": successor,
            "reason": reason,
            "line": number,
            "facts": facts,
        }
        for key in FACT_ORDER:
            row[key] = facts[key]
        rows.append(row)
    return rows, errors


def load_corrections(root: Path) -> tuple[list[dict[str, object]], list[str]]:
    path = root / CORRECTIONS_PATH
    if not path.is_file():
        return [], []
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        return [], [f"{CORRECTIONS_PATH}: cannot read ledger: {error}"]
    return parse_corrections(root, text)


def latest_matching_correction(
        rows: list[dict[str, object]], archive: str,
        mismatched: list[tuple[str, int]]
        ) -> tuple[dict[str, object] | None, str | None]:
    """Return the latest row for archive when it matches every actual mismatch."""
    archive_rows = [row for row in rows if row["archive"] == archive]
    if not archive_rows:
        return None, f"missing ledger row for archive '{archive}'"
    latest = archive_rows[-1]
    differences: list[str] = []
    for fact, actual in mismatched:
        if fact not in latest:
            differences.append(
                f"{fact} missing from row (actual {int(actual)})")
            continue
        row_value = int(latest[fact])
        if row_value != int(actual):
            differences.append(
                f"{fact} expected row value {row_value}, actual {int(actual)}")
    if differences:
        line = latest.get("line", "?")
        return None, (
            f"stale latest ledger row for archive '{archive}' (line {line}): "
            + "; ".join(differences))
    return latest, None


def correction_row(archive: str, date: str, successor: str, reason: str,
                   facts: dict[str, int]) -> str:
    """Render one canonical ledger row in FACT_ORDER."""
    if ARCHIVE_NAME.fullmatch(archive) is None:
        raise ValueError(f"invalid archived change name '{archive}'")
    if not valid_iso_date(date):
        raise ValueError(f"invalid ISO date '{date}'")
    if not valid_slug(successor):
        raise ValueError(f"invalid successor slug '{successor}'")
    if not _valid_reason(reason):
        raise ValueError("reason must be non-empty without tabs or newlines")
    values: list[str] = [archive, date, "accepted", successor, reason]
    for key in FACT_ORDER:
        if key not in facts:
            raise ValueError(f"missing fact '{key}'")
        value = facts[key]
        if isinstance(value, bool) or not isinstance(value, int) or value < 0:
            raise ValueError(f"fact '{key}' must be a non-negative integer")
        values.append(str(value))
    return "\t".join(values)


def _selftest() -> int:
    import tempfile
    facts = {key: 1 for key in FACT_ORDER}
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        (root / "openspec/changes/active-one").mkdir(parents=True)
        archived = root / "openspec/changes/archive/2026-12-19-archived-one"
        archived.mkdir(parents=True)
        (archived / "expected-facts.tsv").write_text("x", encoding="utf-8")
        header = CORRECTIONS_VERSION_HEADER + "\n" + CORRECTIONS_HEADER + "\n"
        for successor in ("active-one", "archived-one", archived.name):
            row = correction_row(
                archived.name, "2026-12-19", successor, "r", facts)
            rows, errors = parse_corrections(root, header + row + "\n")
            assert not errors, errors
            assert rows[0]["successor"] == successor
        good = correction_row(
            archived.name, "2026-12-19", "active-one", "r", facts)
        _, errors = parse_corrections(root, header + good + "\n" + good + "\n")
        assert any("duplicate" in e for e in errors), errors
        for bad, needle in (
                ("missing", "unknown successor 'missing'"),
                ("retire-nexigen-hub-preflight",
                 "unknown successor 'retire-nexigen-hub-preflight'"),
                ("bad slug/", "invalid non-empty successor slug")):
            row = good.replace("\tactive-one\t", f"\t{bad}\t", 1)
            _, errors = parse_corrections(root, header + row + "\n")
            assert any(needle in e and "successor" in e
                       for e in errors), (bad, errors)
        rows, errors = parse_corrections(
            root, header + good + "\n"
            + good.replace("\t2026-12-19\t", "\t2026-12-18\t", 1) + "\n")
        assert not errors, errors
        matched, reason = latest_matching_correction(
            rows, archived.name, [("modules", 1)])
        assert matched is not None and reason is None
        stale, reason = latest_matching_correction(
            rows, archived.name, [("modules", 2)])
        assert stale is None and reason is not None
        assert not valid_slug("bad slug/") and not valid_iso_date("2026-13-40")
    print("archive-fact-corrections self-test: ok")
    return 0


def main(argv: list[str] | None = None) -> int:
    import argparse
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)
    if args.self_test:
        return _selftest()
    parser.print_help()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
