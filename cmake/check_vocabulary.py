#!/usr/bin/env python3
"""Reject overloaded vocabulary that the glossary marks as avoided.

`GLOSSARY.md` lists canonical terms with `_Avoid_:` aliases and `_Contested_:`
notes. The gate turns every **multi-word** avoided alias into identifier forms
(`machine capacity` -> `machine_capacity`, `MachineCapacity`) and fails when one
appears in a public type declaration or a maintained file name. Single-word
aliases such as `run` or `job` stay prose-only: they are legitimate English
identifiers in unrelated contexts.

`cmake/vocabulary-allowlist.tsv` (`term`, `scope`, `deadline`, `reason`) keeps a
known alias accepted until a dated follow-up lands; an expired entry fails the
gate even if the alias is gone.

Usage:
  check_vocabulary.py [--root DIR] [--glossary PATH] [--allowlist PATH]
                      [--self-test]
"""

from __future__ import annotations

import argparse
import datetime as _dt
import fnmatch
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_GLOSSARY = "GLOSSARY.md"
DEFAULT_ALLOWLIST = "cmake/vocabulary-allowlist.tsv"
SCAN_DIRS = ("include", "src", "tests", "tools")
SOURCE_SUFFIXES = (".hpp", ".cpp", ".h", ".cc")
AVOID = re.compile(r"^_Avoid_:\s*(.+)$")
CONTESTED = re.compile(r"^_Contested_:\s*(.+)$")
TERM = re.compile(r"^\*\*(.+?)\*\*")
TYPE = re.compile(r"\b(?:struct|class|enum\s+class|using)\s+([A-Z][A-Za-z0-9_]*)")
HEADER = ["# term", "scope", "deadline", "reason"]


def forms(alias: str) -> tuple[str, str] | None:
    words = [word for word in re.split(r"[\s_-]+", alias.strip()) if word]
    if len(words) < 2:
        return None
    snake = "_".join(word.lower() for word in words)
    pascal = "".join(word[:1].upper() + word[1:] for word in words)
    return snake, pascal


def parse_glossary(text: str) -> tuple[dict[str, str], set[str]]:
    """Return (alias -> canonical term, contested terms)."""
    aliases: dict[str, str] = {}
    contested: set[str] = set()
    term = ""
    for line in text.splitlines():
        stripped = line.strip()
        match = TERM.match(stripped)
        if match is not None:
            term = re.sub(r"\s*\(.*\)$", "", match.group(1)).strip()
            continue
        avoid = AVOID.match(stripped)
        if avoid is not None:
            for alias in avoid.group(1).split(","):
                alias = alias.strip().strip("`")
                if alias:
                    aliases[alias] = term
            continue
        note = CONTESTED.match(stripped)
        if note is not None:
            contested.add(term)
    return aliases, contested


def parse_allowlist(text: str) -> tuple[dict[str, tuple[str, str, str]], list[str]]:
    entries: dict[str, tuple[str, str, str]] = {}
    errors: list[str] = []
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw == "":
            continue
        if raw.startswith("#"):
            if not header_seen:
                header_seen = [c.strip().lstrip("#").strip() for c in raw.split("\t")] == [
                    "term", "scope", "deadline", "reason"]
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            errors.append(f"vocabulary:{number}: expected 4 tab-separated fields, got {len(cells)}")
            continue
        term, scope, deadline, reason = (cell.strip() for cell in cells)
        try:
            _dt.date.fromisoformat(deadline)
        except ValueError:
            errors.append(f"vocabulary:{number}: deadline '{deadline}' is not an ISO date")
            continue
        if not term or not scope or not reason:
            errors.append(f"vocabulary:{number}: term, scope and reason are required")
            continue
        entries[term] = (scope, deadline, reason)
    if not header_seen:
        errors.append("vocabulary: missing the term/scope/deadline/reason header")
    return entries, errors


def scan_sources(root: Path) -> list[tuple[str, int, str]]:
    findings: list[tuple[str, int, str]] = []
    for directory in SCAN_DIRS:
        base = root / directory
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            relative = path.relative_to(root).as_posix()
            if path.suffix in (".hpp", ".h"):
                findings.append((relative, 0, path.stem))
            for number, line in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(),
                                          start=1):
                for match in TYPE.finditer(line):
                    findings.append((relative, number, match.group(1)))
    return findings


def run(root: Path, glossary: Path, allowlist: Path, today: _dt.date) -> int:
    try:
        aliases, _contested = parse_glossary(glossary.read_text(encoding="utf-8"))
    except OSError as error:
        print(f"vocabulary: cannot read {glossary}: {error}", file=sys.stderr)
        return 2
    allowed, errors = parse_allowlist(allowlist.read_text(encoding="utf-8")) \
        if allowlist.is_file() else ({}, [])
    errors = list(errors)
    for term, (scope, deadline, reason) in allowed.items():
        if _dt.date.fromisoformat(deadline) < today:
            errors.append(f"vocabulary: allowlist entry '{term}' expired on {deadline} ({reason})")

    alias_forms: dict[tuple[str, str], str] = {}
    for alias, canonical in aliases.items():
        pair = forms(alias)
        if pair is not None:
            alias_forms[(pair[0], canonical)] = alias
            alias_forms[(pair[1], canonical)] = alias

    for path, line, identifier in scan_sources(root):
        for (form, canonical), alias in alias_forms.items():
            if identifier != form and not (path.endswith(f"/{form}.hpp")
                                            or path.endswith(f"/{form}.cpp")):
                continue
            snake, _pascal = forms(alias) or ("", "")
            entry = allowed.get(snake)
            if entry is not None:
                scope, deadline, _reason = entry
                if scope == "-" or fnmatch.fnmatchcase(path, scope):
                    continue
            location = f"{path}:{line}" if line else path
            errors.append(f"vocabulary: {location}: avoided alias '{alias}' "
                          f"(use {canonical})")

    if errors:
        for message in errors:
            print(message)
        print(f"vocabulary: {len(errors)} violation(s)")
        return 1
    print(f"vocabulary: {len(alias_forms)} identifier form(s) checked, no avoided alias")
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        glossary = root / "GLOSSARY.md"
        glossary.write_text(
            "# glossary\n\n**Host capacity**:\nHost resources.\n"
            "_Avoid_: machine capacity, machine_capacity, MachineCapacity\n",
            encoding="utf-8")
        allowlist = root / "allow.tsv"
        allowlist.write_text("# term\tscope\tdeadline\treason\n", encoding="utf-8")
        source = root / "include/nexigen/exec/machine_capacity.hpp"
        source.parent.mkdir(parents=True)
        source.write_text("struct MachineCapacity {};\n", encoding="utf-8")
        code = run(root, glossary, allowlist, _dt.date(2026, 12, 8))
        if code != 1:
            print("self-test FAILED: a planted alias passed")
            return 1
        allowlist.write_text(
            "# term\tscope\tdeadline\treason\n"
            "machine_capacity\tinclude/nexigen/exec/*\t2027-03-31\tpending\n",
            encoding="utf-8")
        if run(root, glossary, allowlist, _dt.date(2026, 12, 8)) != 0:
            print("self-test FAILED: an unexpired allowlist entry did not suppress the alias")
            return 1
        allowlist.write_text(
            "# term\tscope\tdeadline\treason\n"
            "machine_capacity\tinclude/nexigen/exec/*\t2026-01-01\tpending\n",
            encoding="utf-8")
        if run(root, glossary, allowlist, _dt.date(2026, 12, 8)) != 1:
            print("self-test FAILED: an expired allowlist entry was accepted")
            return 1
        source.unlink()
        allowlist.write_text("# term\tscope\tdeadline\treason\n", encoding="utf-8")
        if run(root, glossary, allowlist, _dt.date(2026, 12, 8)) != 0:
            print("self-test FAILED: the clean tree was rejected")
            return 1
        print("vocabulary self-test: planted alias, allowlist, expiry and clean tree checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--glossary", default=DEFAULT_GLOSSARY)
    parser.add_argument("--allowlist", default=DEFAULT_ALLOWLIST)
    parser.add_argument("--today", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    glossary = Path(args.glossary)
    if not glossary.is_absolute():
        glossary = root / glossary
    allowlist = Path(args.allowlist)
    if not allowlist.is_absolute():
        allowlist = root / allowlist
    today = _dt.date.fromisoformat(args.today) if args.today else _dt.date.today()
    return run(root, glossary, allowlist, today)


if __name__ == "__main__":
    sys.exit(main())
