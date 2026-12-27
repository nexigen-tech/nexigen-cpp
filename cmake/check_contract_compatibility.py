#!/usr/bin/env python3
"""Enforce platform-contract compatibility (ADR 0104).

Externally visible platform contracts are registered in one strict seven-column
TSV (`quality/platform-contracts.tsv`). This deterministic, compiler- and
build-free gate validates the registry and the tree:

* strict seven-column registry parsing, contract id/owner/kind/version/source/
  marker/adr validation, owner path and source path existence, duplicate and
  malformed row rejection;
* the exact `marker` literal must appear in the registered `source` file;
* the ADR file under `docs/adr/` exists, is Accepted and mentions both
  `platform-contracts` and the contract id;
* comparison against the committed baseline (`--baseline PATH` or
  `git show <git-ref>:quality/platform-contracts.tsv`): a removed contract
  fails; any changed existing row requires a version greater than the baseline
  version and a different valid ADR; a version decrease fails explicitly; new
  rows are accepted with a valid ADR and marker; unchanged rows pass.

Usage:
  check_contract_compatibility.py [--root DIR] [--registry PATH]
                                  [--baseline PATH] [--git-ref REF]
                                  [--report] [--self-test]

Exit codes:
  0  clean (or self-test passed)
  1  policy violation
  2  usage or read error
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

DEFAULT_REGISTRY = "quality/platform-contracts.tsv"
DEFAULT_GIT_REF = "HEAD"
REGISTRY_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
ROW_FIELDS = 7
ALLOWED_KINDS = frozenset({
    "service-name",
    "pod-wire",
    "binary-format",
    "ipc-protocol",
    "json-schema",
    "metric-catalog",
    "host-fact-model",
    "json-schema-catalog",
    "json-schema-profiles",
})
CONTRACT_ID = re.compile(r"^[a-z][a-z0-9-]+$")
MODULE_OWNER = re.compile(r"^[a-z][a-z0-9_]*$")
VERSION = re.compile(r"^[1-9][0-9]*$")
ADR_NAME = re.compile(r"^[0-9]{4}-[^\s/\\]+\.md$")
ADR_ACCEPTED = re.compile(
    r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")


class UsageError(ValueError):
    """Raised for missing roots or unreadable registry/baseline files."""


def _validate_owner(owner: str, root: Path) -> list[str]:
    errors: list[str] = []
    if not owner:
        return ["owner is required"]
    if owner.startswith("/") or "\\" in owner or ".." in owner.split("/"):
        return [f"owner '{owner}' must be a relative POSIX path"]
    parts = owner.split("/")
    if any(not part for part in parts):
        return [f"owner '{owner}' has an empty path segment"]
    if parts[0] == "tools":
        if len(parts) != 2:
            return [f"owner '{owner}' must be a module or tools/<tool>"]
        if not (root / owner).is_dir():
            errors.append(f"owner directory not found: {owner}")
        return errors
    if not MODULE_OWNER.fullmatch(owner):
        return [f"owner '{owner}' must be a module or tools/<tool>"]
    if not (root / "include" / "nexigen" / owner).is_dir():
        errors.append(f"owner module directory not found: include/nexigen/{owner}")
    return errors


def _validate_source(source: str, root: Path) -> list[str]:
    if not source:
        return ["source is required"]
    if source.startswith("/") or "\\" in source:
        return [f"source '{source}' must be a repo-relative POSIX path"]
    parts = source.split("/")
    if ".." in parts or any(not part for part in parts):
        return [f"source '{source}' must be a repo-relative POSIX path"]
    if not (root / source).is_file():
        return [f"source file not found: {source}"]
    return []


def _validate_adr(adr: str, contract: str, root: Path) -> list[str]:
    if not adr:
        return ["adr is required"]
    if "/" in adr or "\\" in adr or ".." in adr or not ADR_NAME.fullmatch(adr):
        return [f"adr '{adr}' must be a file name under docs/adr/"]
    path = root / "docs" / "adr" / adr
    if not path.is_file():
        return [f"adr '{adr}' not found under docs/adr/"]
    text = path.read_text(encoding="utf-8", errors="ignore")
    errors: list[str] = []
    if ADR_ACCEPTED.search(text) is None:
        errors.append(f"adr '{adr}' is not Accepted")
    if "platform-contracts" not in text:
        errors.append(f"adr '{adr}' does not mention platform-contracts")
    if contract not in text:
        errors.append(f"adr '{adr}' does not mention contract '{contract}'")
    return errors


def parse_registry(text: str, root: Path) -> tuple[list[dict[str, object]], list[str]]:
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_contracts: set[str] = set()
    header_seen = False
    first_content = True
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if first_content:
            first_content = False
            if raw != REGISTRY_HEADER:
                errors.append(
                    f"platform-contracts:{number}: first non-empty line must be "
                    f"'{REGISTRY_HEADER}'")
                return rows, errors
            header_seen = True
            continue
        if raw.startswith("#") and header_seen:
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"platform-contracts:{number}: expected {ROW_FIELDS} tab-separated "
                f"fields, got {len(cells)}")
            continue
        contract, owner, kind, version_text, source, marker, adr = cells
        row_errors: list[str] = []
        for name, cell in (("contract", contract), ("owner", owner),
                           ("kind", kind), ("version", version_text),
                           ("source", source), ("marker", marker),
                           ("adr", adr)):
            if cell != cell.strip():
                row_errors.append(f"{name} has surrounding whitespace")
        if not contract:
            row_errors.append("contract is required")
        elif not CONTRACT_ID.fullmatch(contract):
            row_errors.append(
                f"contract id '{contract}' must match ^[a-z][a-z0-9-]+$")
        row_errors.extend(_validate_owner(owner, root))
        if not kind:
            row_errors.append("kind is required")
        elif kind not in ALLOWED_KINDS:
            row_errors.append(f"unknown kind '{kind}'")
        if not version_text:
            row_errors.append("version is required")
        elif not VERSION.fullmatch(version_text):
            row_errors.append(
                f"version '{version_text}' must be a positive integer")
        row_errors.extend(_validate_source(source, root))
        if not marker:
            row_errors.append("marker is required")
        if not adr:
            row_errors.append("adr is required")
        elif contract:
            row_errors.extend(_validate_adr(adr, contract, root))
        if contract and contract in seen_contracts:
            row_errors.append(f"duplicate row for contract '{contract}'")
        for message in row_errors:
            errors.append(
                f"platform-contracts:{number}: contract '{contract}': {message}")
        if not row_errors:
            seen_contracts.add(contract)
            rows.append({
                "number": number,
                "contract": contract,
                "owner": owner,
                "kind": kind,
                "version": int(version_text),
                "version_text": version_text,
                "source": source,
                "marker": marker,
                "adr": adr,
            })
    if first_content or not header_seen:
        errors.append(
            f"platform-contracts: missing registry header '{REGISTRY_HEADER}'")
    return rows, errors


def parse_baseline(text: str) -> tuple[list[dict[str, object]], list[str]]:
    """Parse a baseline registry structurally without tree validation."""
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    seen_contracts: set[str] = set()
    header_seen = False
    first_content = True
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if first_content:
            first_content = False
            if raw != REGISTRY_HEADER:
                errors.append(
                    f"baseline:{number}: first non-empty line must be "
                    f"'{REGISTRY_HEADER}'")
                return rows, errors
            header_seen = True
            continue
        if raw.startswith("#") and header_seen:
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"baseline:{number}: expected {ROW_FIELDS} tab-separated fields, "
                f"got {len(cells)}")
            continue
        contract, owner, kind, version_text, source, marker, adr = cells
        if not contract or not VERSION.fullmatch(version_text):
            errors.append(f"baseline:{number}: malformed contract row")
            continue
        if contract in seen_contracts:
            errors.append(f"baseline:{number}: duplicate contract '{contract}'")
            continue
        seen_contracts.add(contract)
        rows.append({
            "contract": contract,
            "owner": owner,
            "kind": kind,
            "version": int(version_text),
            "source": source,
            "marker": marker,
            "adr": adr,
        })
    if first_content or not header_seen:
        errors.append(
            f"baseline: missing registry header '{REGISTRY_HEADER}'")
    return rows, errors


def load_registry(root: Path, registry: Path) -> tuple[list[dict[str, object]], list[str]]:
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry}: {error}") from error
    return parse_registry(text, root)


def load_baseline(root: Path, baseline_path: str | None, git_ref: str,
                  registry: Path) -> list[dict[str, object]]:
    """Load baseline rows; an absent git baseline is an empty list.

    An explicitly supplied baseline must be readable and structurally valid;
    otherwise the gate exits with a usage/read error (2).
    """
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError as error:
            raise UsageError(
                f"cannot read baseline {path}: {error}") from error
        rows, errors = parse_baseline(text)
        if errors:
            raise UsageError(
                "invalid baseline: " + "; ".join(errors))
        return rows
    try:
        relative = registry.relative_to(root)
    except ValueError:
        relative = Path(DEFAULT_REGISTRY)
    result = subprocess.run(
        ["git", "-C", str(root), "show", f"{git_ref}:{relative.as_posix()}"],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        return []
    rows, errors = parse_baseline(result.stdout)
    return [] if errors else rows


def check_markers(rows: list[dict[str, object]], root: Path) -> list[str]:
    errors: list[str] = []
    for row in rows:
        contract = str(row["contract"])
        source = str(row["source"])
        marker = str(row["marker"])
        path = root / source
        try:
            text = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            errors.append(f"contract {contract}: cannot read source {source}")
            continue
        if marker not in text:
            errors.append(
                f"contract {contract}: marker '{marker}' not found in {source}")
    return errors


def compare_baseline(rows: list[dict[str, object]],
                     baseline: list[dict[str, object]]) -> list[str]:
    errors: list[str] = []
    current = {str(row["contract"]): row for row in rows}
    previous = {str(row["contract"]): row for row in baseline}
    for contract in sorted(previous):
        old = previous[contract]
        new = current.get(contract)
        if new is None:
            errors.append(
                f"contract {contract} was removed; breaking contract removal "
                f"requires a new policy ADR")
            continue
        old_version = int(old["version"])
        new_version = int(new["version"])
        changed = any(
            old[field] != new[field]
            for field in ("version", "source", "marker", "kind", "owner", "adr"))
        if not changed:
            continue
        if new_version < old_version:
            errors.append(
                f"contract {contract}: version decreased from {old_version} to "
                f"{new_version}; breaking contract changes require a version "
                f"bump and a new ADR")
            continue
        if new_version == old_version:
            errors.append(
                f"contract {contract}: changed row requires version greater than "
                f"baseline {old_version} (got {new_version}) and a new ADR "
                f"(baseline {old['adr']}, current {new['adr']})")
            continue
        if new["adr"] == old["adr"]:
            errors.append(
                f"contract {contract}: changed row from version {old_version} to "
                f"{new_version} requires a new ADR different from baseline "
                f"{old['adr']} (current {new['adr']})")
            continue
    return errors


def run_check(root: Path, registry: Path, baseline_path: str | None,
              git_ref: str, report: bool) -> int:
    rows, errors = load_registry(root, registry)
    errors.extend(check_markers(rows, root))
    baseline = load_baseline(root, baseline_path, git_ref, registry)
    errors.extend(compare_baseline(rows, baseline))
    if report:
        for row in rows:
            print(
                f"platform-contracts: {row['contract']} owner={row['owner']} "
                f"kind={row['kind']} version={row['version']} "
                f"source={row['source']} adr={row['adr']}")
    if errors:
        for message in errors:
            print(message)
        print(f"platform-contracts: {len(errors)} violation(s)")
        return 1
    print(f"platform-contracts: ok ({len(rows)} contract(s))")
    return 0


def self_test() -> int:
    import tempfile

    with tempfile.TemporaryDirectory(prefix="nexigen-platform-contracts-self-test-") as tmp:
        root = Path(tmp)
        for directory in ("include/nexigen/demo", "docs/adr"):
            (root / directory).mkdir(parents=True)
        (root / "include/nexigen/demo/version.hpp").write_text(
            "inline constexpr unsigned kVersion = 1U;\n", encoding="utf-8")
        (root / "docs/adr/0104-demo.md").write_text(
            "# ADR 0104: Demo platform contract\n\n- **Status:** Accepted\n\n"
            "The `platform-contracts` registry records `demo-contract`.\n",
            encoding="utf-8")
        registry = root / "quality/platform-contracts.tsv"
        registry.parent.mkdir(parents=True)
        registry.write_text(
            REGISTRY_HEADER + "\n"
            "demo-contract\tdemo\tpod-wire\t1\tinclude/nexigen/demo/version.hpp\t"
            "kVersion = 1U\t0104-demo.md\n", encoding="utf-8")
        if run_check(root, registry, None, "HEAD", False) != 0:
            print("platform-contracts selftest: valid fixture rejected")
            return 1
    print("platform-contracts selftest: ok")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--registry", default=None,
                        help=f"registry path relative to root (default: {DEFAULT_REGISTRY})")
    parser.add_argument("--baseline", default=None,
                        help="baseline registry file (default: git show <git-ref>:<registry>)")
    parser.add_argument("--git-ref", default=DEFAULT_GIT_REF,
                        help=f"revision holding the accepted baseline (default: {DEFAULT_GIT_REF})")
    parser.add_argument("--report", action="store_true",
                        help="print each registered platform contract")
    parser.add_argument("--self-test", action="store_true",
                        help="run a synthetic fixture self-test")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"platform-contracts: root directory not found: {root}", file=sys.stderr)
        return 2
    registry = Path(args.registry) if args.registry else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run_check(root, registry, args.baseline, args.git_ref, args.report)
    except UsageError as error:
        print(f"platform-contracts: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
