#!/usr/bin/env python3
"""Compute the honest, owned mutation score from a Mull Elements report.

Rules (change honest-mutation-measurement, D1-D3):

* test code under ``tests/`` is the instrument, never the subject;
* a mutant belongs to the module whose ``include/nexigen/<module>/`` or
  ``src/<module>/`` directory contains it; anything else is *borrowed* and
  excluded from the owned score;
* a timeout is reported separately and is not a kill: ``strict`` is
  ``killed / owned mutants`` and ``effective`` is
  ``(killed + timeout) / owned mutants``.

Usage:
  mutation_score.py --report FILE --module NAME [--root DIR]
                    [--format json|tsv|survivors] [--last-run ISO]
  mutation_score.py --self-test
"""

from __future__ import annotations

import argparse
import datetime as _dt
import json
import sys
from pathlib import Path

STATUSES = ("Killed", "Survived", "Timeout")
OWNED_PREFIXES = ("include/nexigen/{module}", "src/{module}")


def relative_path(raw: str, root: Path) -> str:
    """Return a repo-relative POSIX path, tolerating absolute report paths."""
    text = raw.replace("\\", "/")
    candidate = Path(text)
    if candidate.is_absolute():
        try:
            return candidate.resolve().relative_to(root.resolve()).as_posix()
        except ValueError:
            return text.lstrip("/")
    return Path(text).as_posix()


def classify(rel_path: str, module: str) -> str:
    """Classify a repo-relative path as ``test``, ``owned`` or ``borrowed``."""
    parts = tuple(rel_path.split("/"))
    if parts and parts[0] == "tests":
        return "test"
    for template in OWNED_PREFIXES:
        prefix = tuple(template.format(module=module).split("/"))
        if parts[: len(prefix)] == prefix:
            return "owned"
    return "borrowed"


def _empty() -> dict[str, int]:
    return {status: 0 for status in STATUSES}


def _mutant_key(path: str, mutant: dict) -> str:
    mutant_id = mutant.get("id")
    if isinstance(mutant_id, str) and mutant_id:
        return mutant_id
    location = mutant.get("location", {}).get("start", {})
    return (
        f"{path}:{location.get('line')}:{location.get('column')}:"
        f"{mutant.get('mutatorName')}"
    )


def merge_status(statuses: list[str]) -> str:
    """A kill needs every run; a timeout needs every run; otherwise survived."""
    if statuses and all(status == "Killed" for status in statuses):
        return "Killed"
    if statuses and all(status == "Timeout" for status in statuses):
        return "Timeout"
    return "Survived"


def collect_mutants(reports: list[dict], module: str, root: Path) -> dict[str, dict]:
    """Return mutant key -> path/kind/status-per-run; a missing run survives."""
    records: dict[str, dict] = {}
    run_count = len(reports)
    for run_index, report in enumerate(reports):
        files = report.get("files")
        if not isinstance(files, dict):
            raise ValueError("report has no 'files' object")
        for path, entry in files.items():
            rel = relative_path(path, root)
            kind = classify(rel, module)
            mutants = entry.get("mutants", []) if isinstance(entry, dict) else []
            for mutant in mutants:
                status = mutant.get("status")
                if status not in STATUSES:
                    continue
                key = _mutant_key(rel, mutant)
                record = records.setdefault(
                    key, {"path": rel, "kind": kind, "statuses": [None] * run_count}
                )
                record["statuses"][run_index] = status
    for record in records.values():
        record["statuses"] = [
            status if status is not None else "Survived" for status in record["statuses"]
        ]
    return records


def score_reports(reports: list[dict], module: str, root: Path) -> dict[str, object]:
    """Score one or more Mull Elements reports, merging mutant statuses."""
    owned = _empty()
    borrowed = _empty()
    for record in collect_mutants(reports, module, root).values():
        if record["kind"] == "test":
            continue
        bucket = owned if record["kind"] == "owned" else borrowed
        bucket[merge_status(record["statuses"])] += 1

    mutants = sum(owned.values())
    killed = owned["Killed"]
    survived = owned["Survived"]
    timeout = owned["Timeout"]
    borrowed_total = sum(borrowed.values())
    if mutants:
        strict = killed * 100.0 / mutants
        effective = (killed + timeout) * 100.0 / mutants
    else:
        # A module with no mutants is reported as fully scored, matching the
        # historical reader; the nightly job separately fails a run whose log
        # says Mull found no mutants.
        strict = 100.0
        effective = 100.0

    return {
        "module": module,
        "mutants": mutants,
        "killed": killed,
        "survived": survived,
        "timeout": timeout,
        "borrowed": borrowed_total,
        "strict": round(strict, 1),
        "effective": round(effective, 1),
    }


def survivor_counts(reports: list[dict], module: str, root: Path) -> dict[str, int]:
    """Return owned files -> merged surviving mutant count."""
    counts: dict[str, int] = {}
    for record in collect_mutants(reports, module, root).values():
        if record["kind"] != "owned":
            continue
        if merge_status(record["statuses"]) == "Survived":
            counts[record["path"]] = counts.get(record["path"], 0) + 1
    return counts


def tsv_row(result: dict[str, object], last_run: str) -> str:
    return "\t".join(
        [
            str(result["module"]),
            str(result["mutants"]),
            str(result["killed"]),
            str(result["survived"]),
            str(result["timeout"]),
            f"{result['strict']:.1f}",
            str(result["borrowed"]),
            last_run,
        ]
    )


def self_test() -> int:
    root = Path("/repo")

    def mutant(identifier: str, status: str) -> dict[str, str]:
        return {"id": identifier, "status": status}

    report = {
        "files": {
            "/repo/include/nexigen/demo/owned.hpp": {
                "mutants": [
                    mutant("owned-killed", "Killed"),
                    mutant("owned-survived", "Survived"),
                    mutant("owned-timeout", "Timeout"),
                ]
            },
            # The test-only kill must not reach the denominator.
            "/repo/tests/demo/owned_test.cpp": {
                "mutants": [mutant("test-killed", "Killed")]
            },
            # A shared header owned by another module must not be credited.
            "/repo/include/nexigen/core/shared.hpp": {
                "mutants": [mutant("borrowed-killed", "Killed")]
            },
        }
    }
    result = score_reports([report], "demo", root)
    expected = {
        "mutants": 3,
        "killed": 1,
        "survived": 1,
        "timeout": 1,
        "borrowed": 1,
        "strict": 33.3,
        "effective": 66.7,
    }
    for key, want in expected.items():
        if result[key] != want:
            print(f"self-test FAILED: {key}={result[key]!r}, expected {want!r} "
                  "(did the fixture start crediting a test-only or borrowed mutant?)")
            return 1

    arithmetic = (result["killed"], result["survived"], result["timeout"])
    if sum(arithmetic) != result["mutants"]:
        print("self-test FAILED: killed + survived + timeout != mutants")
        return 1

    def run(statuses: list[str]) -> dict:
        return {
            "files": {
                "/repo/include/nexigen/demo/merged.hpp": {
                    "mutants": [
                        {"id": f"m{index}", "status": status}
                        for index, status in enumerate(statuses)
                    ]
                }
            }
        }

    merged = score_reports(
        [
            run(["Killed", "Survived", "Timeout", "Killed", "Timeout"]),
            run(["Killed", "Killed", "Killed", "Survived", "Timeout"]),
        ],
        "demo",
        root,
    )
    merged_expected = {
        "mutants": 5,
        "killed": 1,
        "survived": 3,
        "timeout": 1,
        "strict": 20.0,
        "effective": 40.0,
    }
    for key, want in merged_expected.items():
        if merged[key] != want:
            print(
                f"self-test FAILED: merged {key}={merged[key]!r}, expected {want!r} "
                "(a one-run kill must not count)"
            )
            return 1

    cases = [
        ("tests/demo/owned_test.cpp", "test"),
        ("tests/core/owned.cpp", "test"),
        ("include/nexigen/demo/owned.hpp", "owned"),
        ("src/demo/owned.cpp", "owned"),
        ("include/nexigen/core/shared.hpp", "borrowed"),
        ("include/nexigen/demo_extra/shared.hpp", "borrowed"),
        ("tools/demo/main.cpp", "borrowed"),
    ]
    for path, want in cases:
        got = classify(path, "demo")
        if got != want:
            print(f"self-test FAILED: {path} classified {got!r}, expected {want!r}")
            return 1

    print("mutation score self-test: product-only denominator, single ownership, "
          "strict vs effective, two-run merge checked")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--report", action="append")
    parser.add_argument("--module")
    parser.add_argument("--root", default=".")
    parser.add_argument("--format", choices=("json", "tsv", "survivors"), default="json")
    parser.add_argument("--last-run", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test()
    if not args.report or not args.module:
        parser.error("--report and --module are required unless --self-test is used")

    root = Path(args.root).resolve()
    reports: list[dict] = []
    for report_path in args.report:
        try:
            reports.append(json.loads(Path(report_path).read_text(encoding="utf-8")))
        except (OSError, ValueError) as error:
            print(f"mutation score: cannot read {report_path}: {error}", file=sys.stderr)
            return 2

    try:
        result = score_reports(reports, args.module, root)
        survivors = survivor_counts(reports, args.module, root)
    except ValueError as error:
        print(f"mutation score: {args.report}: {error}", file=sys.stderr)
        return 2

    if args.format == "json":
        print(json.dumps(result, sort_keys=True))
    elif args.format == "tsv":
        last_run = args.last_run or _dt.datetime.now(_dt.timezone.utc).strftime(
            "%Y-%m-%dT%H:%M:%SZ"
        )
        print(tsv_row(result, last_run))
    else:
        for path, count in sorted(survivors.items(), key=lambda item: (-item[1], item[0])):
            print(f"{args.module}\t{path}\t{count}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
