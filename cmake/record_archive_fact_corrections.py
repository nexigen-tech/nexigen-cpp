#!/usr/bin/env python3
"""Deterministic closeout helper for archived-fact corrections (ADR 0127).

Default read-only mode reports archived `expected-facts.tsv` drift that is not
resolved by `after` equality, a valid legacy `amendment.md` or a matching latest
ledger row. `--write --successor SLUG --date YYYY-MM-DD` appends one full-snapshot
row per unresolved archive to `quality/archive-fact-corrections.tsv` in sorted
archive-name order, atomically and idempotently, never editing archived files.

Usage:
  record_archive_fact_corrections.py --root DIR
  record_archive_fact_corrections.py --root DIR --write --successor SLUG --date YYYY-MM-DD

Exit codes: 0 clean, 1 unresolved drift in read-only mode, 2 usage/malformed input.
"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import archive_fact_corrections as corrections  # noqa: E402
import check_architecture_docs as docs_gate  # noqa: E402


def _validate_write_inputs(root: Path, successor: str, date: str) -> list[str]:
    errors: list[str] = []
    if not corrections.valid_slug(successor):
        errors.append(
            f"archive-fact-corrections: invalid successor slug '{successor}'")
    elif not corrections.successor_resolves(root, successor):
        errors.append(
            f"archive-fact-corrections: unknown successor '{successor}' "
            "(expected an active change directory or archived change "
            "name/suffix)")
    if not corrections.valid_iso_date(date):
        errors.append(f"archive-fact-corrections: invalid ISO date '{date}'")
    return errors


def _selftest() -> int:
    import contextlib
    import io
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        (root / "openspec/changes/active-one").mkdir(parents=True)
        archived = root / "openspec/changes/archive/2026-12-19-archived-one"
        archived.mkdir(parents=True)
        for successor in ("active-one", "archived-one", archived.name):
            assert not _validate_write_inputs(
                root, successor, "2026-12-28"), successor
        for successor in ("missing", "retire-nexigen-hub-preflight"):
            errors = _validate_write_inputs(root, successor, "2026-12-28")
            assert len(errors) == 1 and "unknown successor" in errors[0], errors
            assert successor in errors[0]
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = main(["--root", str(root), "--write", "--successor",
                             successor, "--date", "2026-12-28"])
            assert code == 2 and "unknown successor" in err.getvalue()
            assert not (root / corrections.CORRECTIONS_PATH).exists()
        assert "invalid ISO date" in _validate_write_inputs(
            root, "active-one", "2026-13-40")[0]
    print("archive-fact-corrections self-test: ok")
    return 0


def _scan_archives(root: Path, facts: dict[str, int],
                   ledger_rows: list[dict[str, object]]
                   ) -> tuple[list[str], list[str]]:
    archive_dir = root / "openspec" / "changes" / "archive"
    unresolved: list[str] = []
    errors: list[str] = []
    if not archive_dir.is_dir():
        return unresolved, errors
    for change in sorted(archive_dir.iterdir(), key=lambda path: path.name):
        if not change.is_dir():
            continue
        facts_path = change / "expected-facts.tsv"
        if not facts_path.is_file():
            continue
        relative = f"openspec/changes/archive/{change.name}/expected-facts.tsv"
        expected, parse_errors = docs_gate.parse_expected_facts(
            facts_path.read_text(encoding="utf-8"), source=relative)
        if parse_errors:
            errors.extend(parse_errors)
            continue
        mismatches = [
            (key, expected[key][1], facts[key])
            for key in corrections.FACT_ORDER
            if key in facts and expected[key][1] != facts[key]
        ]
        if not mismatches:
            continue
        actual_pairs = [(key, actual) for key, _, actual in mismatches]
        if not docs_gate.validate_amendment(change, actual_pairs):
            continue
        matched, _reason = corrections.latest_matching_correction(
            ledger_rows, change.name, actual_pairs)
        if matched is not None:
            continue
        unresolved.append(change.name)
    return unresolved, errors


def _atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary = tempfile.mkstemp(
        dir=str(path.parent), prefix=f".{path.name}.", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="") as handle:
            handle.write(text)
        os.replace(temporary, path)
    except BaseException:
        try:
            os.unlink(temporary)
        except OSError:
            pass
        raise


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--write", action="store_true",
                        help="append corrections for unresolved archived drift")
    parser.add_argument("--successor", default=None,
                        help="successor change slug recorded in new ledger rows")
    parser.add_argument("--date", default=None,
                        help="ISO YYYY-MM-DD date recorded in new ledger rows")
    parser.add_argument("--self-test", action="store_true",
                        help="run built-in successor-validation self-test")
    args = parser.parse_args(argv)
    if args.self_test:
        return _selftest()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"archive-fact-corrections: root directory not found: {root}",
              file=sys.stderr)
        return 2
    if not args.write and (args.successor is not None or args.date is not None):
        print("archive-fact-corrections: --successor/--date require --write",
              file=sys.stderr)
        return 2
    if args.write:
        if args.successor is None or args.date is None:
            print("archive-fact-corrections: --write requires --successor and --date",
                  file=sys.stderr)
            return 2
        input_errors = _validate_write_inputs(root, args.successor, args.date)
        if input_errors:
            for message in input_errors:
                print(message, file=sys.stderr)
            return 2
    facts, fact_errors = docs_gate.collect_facts(root)
    if fact_errors:
        for message in fact_errors:
            print(message, file=sys.stderr)
        return 2
    ledger_rows, ledger_errors = corrections.load_corrections(root)
    if ledger_errors:
        for message in ledger_errors:
            print(message, file=sys.stderr)
        return 2
    unresolved, scan_errors = _scan_archives(root, facts, ledger_rows)
    if scan_errors:
        for message in scan_errors:
            print(message, file=sys.stderr)
        return 2
    if not args.write:
        if not unresolved:
            print("archive-fact-corrections: ok (all archived records resolve)")
            return 0
        print(f"archive-fact-corrections: {len(unresolved)} archived "
              "change(s) need correction:")
        for archive in unresolved:
            print(f"  {archive}")
        print("archive-fact-corrections: run "
              "python3 cmake/record_archive_fact_corrections.py --root . "
              "--write --successor <slug> --date YYYY-MM-DD")
        return 1
    if not unresolved:
        print("archive-fact-corrections: appended 0 row(s)")
        return 0
    assert args.successor is not None and args.date is not None
    reason = f"successor closeout {args.successor}"
    new_rows: list[str] = []
    for archive in sorted(unresolved):
        try:
            new_rows.append(corrections.correction_row(
                archive, args.date, args.successor, reason, facts))
        except ValueError as error:
            print(f"archive-fact-corrections: {error}", file=sys.stderr)
            return 2
    ledger_path = root / corrections.CORRECTIONS_PATH
    if ledger_path.is_file():
        existing = ledger_path.read_text(encoding="utf-8")
    else:
        existing = (corrections.CORRECTIONS_VERSION_HEADER + "\n"
                    + corrections.CORRECTIONS_HEADER + "\n")
    if existing and not existing.endswith("\n"):
        existing += "\n"
    updated = existing + "\n".join(new_rows) + "\n"
    _atomic_write(ledger_path, updated)
    print(f"archive-fact-corrections: appended {len(new_rows)} row(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
