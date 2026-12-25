#!/usr/bin/env python3
"""Enforce the canonical host-facts registry and shared layer contract (ADR 0106).

`quality/host-facts.tsv` is the single versioned registry of canonical host
facts and their explicit bridge-metric and observe-snapshot mappings. This
deterministic, compiler- and build-tree-free gate validates the registry schema,
the `kHostSources` source registry, one-to-one coverage of the 37 `l1` host
metrics, observe-path contract leaves, adapter structural ownership, read-only
shared sources, baseline version bumps and the `host-facts` platform contract.

Usage:
  check_host_facts.py [--root DIR] [--registry PATH] [--baseline PATH]
                      [--git-ref REF] [--report]

Exit codes:
  0  clean
  1  policy violation
  2  usage or read error
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

DEFAULT_REGISTRY = "quality/host-facts.tsv"
DEFAULT_CONTRACTS = "quality/platform-contracts.tsv"
DEFAULT_METRICS = "quality/host-metrics.tsv"
DEFAULT_GIT_REF = "HEAD"
REGISTRY_HEADER = (
    "# fact\tkind\tunit\tsource\tbridge_metric\tobserve_path\tstatus\towner"
)
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
FACT_VERSION = re.compile(r"^# facts_version ([1-9][0-9]*)$")
FACT_NAME = re.compile(r"^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$")
SOURCE_ID = re.compile(r"^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)*$")
KINDS = frozenset({
    "statistics",
    "observable-counter-u64",
    "observable-counter-double",
    "state",
    "text",
    "inventory",
})
STATUSES = frozenset({"stable", "experimental"})
OWNER = "tools/host-facts"
OBSERVE_ROOTS = frozenset({"cpu", "interrupts", "sensors", "inventory", "sources", "warnings"})
ROW_FIELDS = 8
CATALOG_HEADER = "# metric\tkind\tunit\tsource\tlabels\tstatus\towner"
CATALOG_VERSION = re.compile(r"^# catalog_version ([1-9][0-9]*)$")
SOURCE_DESCRIPTOR = re.compile(
    r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*(true|false)\s*\}')
ADAPTER_INCLUDE = re.compile(r'#\s*include\s*[<"]nexigen/tools/host/[^>"]+[>"]')
BRIDGE_METRIC_LITERAL = re.compile(
    r'"((?:cpu|memory|disk|net|thermal|power|irq|softirq|inventory)\.[a-z0-9_]+)"')
MUTATION_PATTERNS = (
    ("O_WRONLY", re.compile(r"\bO_WRONLY\b")),
    ("O_RDWR", re.compile(r"\bO_RDWR\b")),
    ("O_CREAT", re.compile(r"\bO_CREAT\b")),
    ("unlink(", re.compile(r"\bunlink\s*\(")),
    ("chmod(", re.compile(r"\bchmod\s*\(")),
    ("mkdir(", re.compile(r"\bmkdir\s*\(")),
    ("pwrite(", re.compile(r"\bpwrite\s*\(")),
    ("write(", re.compile(r"\bwrite\s*\(")),
)
ADAPTER_DIRECT_PATTERNS = (
    ("::open(", re.compile(r"::open\s*\(")),
    ("fopen(", re.compile(r"\bfopen\s*\(")),
    ("std::ifstream", re.compile(r"\bstd::ifstream\b")),
    ('"/proc', re.compile(r'"/proc')),
    ('"/sys', re.compile(r'"/sys')),
)
SOURCE_SUFFIXES = (".cpp", ".hpp", ".h", ".cc")

ADAPTERS = (
    ("tools/nexigen-metrics-bridge/src/l1_collector.cpp",
     "tools/nexigen-metrics-bridge/CMakeLists.txt"),
    ("tools/nexigen-observe/src/host/host_collector.cpp",
     "tools/nexigen-observe/CMakeLists.txt"),
)


class UsageError(ValueError):
    """Raised for unreadable files or invalid inputs (exit 2)."""


def _strip_cpp_comments(text: str) -> str:
    out: list[str] = []
    index = 0
    length = len(text)
    state = "code"
    while index < length:
        char = text[index]
        if state == "code":
            if char == "/" and index + 1 < length and text[index + 1] == "/":
                state = "line"
                index += 2
                continue
            if char == "/" and index + 1 < length and text[index + 1] == "*":
                state = "block"
                index += 2
                continue
            if char == '"':
                out.append(char)
                state = "string"
                index += 1
                continue
            if char == "'":
                out.append(char)
                state = "char"
                index += 1
                continue
            out.append(char)
            index += 1
            continue
        if state == "line":
            if char == "\n":
                out.append(char)
                state = "code"
            index += 1
            continue
        if state == "block":
            if char == "*" and index + 1 < length and text[index + 1] == "/":
                state = "code"
                index += 2
            else:
                if char == "\n":
                    out.append(char)
                index += 1
            continue
        out.append(char)
        if char == "\\" and index + 1 < length:
            out.append(text[index + 1])
            index += 2
            continue
        if (state == "string" and char == '"') or (state == "char" and char == "'"):
            state = "code"
        index += 1
    return "".join(out)


def _parse_registry_struct(text: str, prefix: str,
                           *, full: bool) -> tuple[int | None, list[dict[str, object]], list[str]]:
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    version: int | None = None
    content_seen = False
    header_seen = False
    seen_facts: set[str] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not content_seen:
            content_seen = True
            match = FACT_VERSION.fullmatch(raw)
            if match is None:
                errors.append(f"{prefix}:{number}: first non-empty line must be '# facts_version N'")
                return None, rows, errors
            version = int(match.group(1))
            continue
        if not header_seen:
            header_seen = True
            if raw != REGISTRY_HEADER:
                errors.append(f"{prefix}:{number}: header must be '{REGISTRY_HEADER}'")
                return version, rows, errors
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != ROW_FIELDS:
            errors.append(
                f"{prefix}:{number}: expected {ROW_FIELDS} tab-separated fields, "
                f"got {len(cells)}")
            continue
        fact, kind, unit, source, bridge_metric, observe_path, status, owner = cells
        label = fact if fact else f"@{number}"
        row_errors: list[str] = []
        if full:
            for name, cell in (("fact", fact), ("kind", kind), ("unit", unit),
                               ("source", source), ("bridge_metric", bridge_metric),
                               ("observe_path", observe_path), ("status", status),
                               ("owner", owner)):
                if cell == "":
                    row_errors.append(f"fact '{label}': {name} is required")
                elif cell != cell.strip():
                    row_errors.append(
                        f"fact '{label}': {name} has surrounding whitespace")
            if fact and not FACT_NAME.fullmatch(fact):
                row_errors.append(
                    f"fact '{label}': must match "
                    r"^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$")
            if fact and fact in seen_facts:
                row_errors.append(f"fact '{fact}': duplicate fact id")
            if kind and kind not in KINDS:
                row_errors.append(f"fact '{label}': unknown kind '{kind}'")
            if unit and any(character.isspace() for character in unit):
                row_errors.append(
                    f"fact '{label}': unit '{unit}' must not contain whitespace")
            if source:
                tokens = source.split(",")
                if any(token == "" for token in tokens):
                    row_errors.append(
                        f"fact '{label}': source '{source}' has an empty entry")
                duplicates = sorted({token for token in tokens if tokens.count(token) > 1})
                if duplicates:
                    row_errors.append(
                        f"fact '{label}': duplicate source id(s) {', '.join(duplicates)}")
            if status and status not in STATUSES:
                row_errors.append(f"fact '{label}': unknown status '{status}'")
            if owner and owner != OWNER:
                row_errors.append(
                    f"fact '{label}': owner '{owner}' must be '{OWNER}'")
            if bridge_metric == "-" and observe_path == "-":
                row_errors.append(
                    f"fact '{label}': at least one consumer mapping must be non-'-'")
        else:
            if not fact:
                row_errors.append(f"row {number}: missing fact")
        for message in row_errors:
            errors.append(f"{prefix}:{number}: {message}")
        if not row_errors:
            seen_facts.add(fact)
            rows.append({
                "number": number,
                "fact": fact,
                "kind": kind,
                "unit": unit,
                "source": source,
                "bridge_metric": bridge_metric,
                "observe_path": observe_path,
                "status": status,
                "owner": owner,
            })
    if not content_seen:
        errors.append(f"{prefix}: missing '# facts_version N' header")
    elif version is not None and not header_seen:
        errors.append(f"{prefix}: missing registry header '{REGISTRY_HEADER}'")
    return version, rows, errors


def parse_registry_full(text: str) -> tuple[int | None, list[dict[str, object]], list[str]]:
    return _parse_registry_struct(text, "host-facts", full=True)


def parse_baseline(text: str) -> tuple[int | None, list[dict[str, object]], list[str]]:
    return _parse_registry_struct(text, "baseline", full=False)


def load_baseline(root: Path, baseline_path: str | None, git_ref: str,
                  registry: Path) -> tuple[int | None, list[dict[str, object]]]:
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError as error:
            raise UsageError(f"cannot read baseline {path}: {error}") from error
        version, rows, errors = parse_baseline(text)
        if errors:
            raise UsageError("invalid baseline: " + "; ".join(errors))
        return version, rows
    try:
        relative = registry.relative_to(root).as_posix()
    except ValueError:
        relative = DEFAULT_REGISTRY
    result = subprocess.run(
        ["git", "-C", str(root), "show", f"{git_ref}:{relative}"],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        return None, []
    version, rows, errors = parse_baseline(result.stdout)
    if errors:
        return None, []
    return version, rows


def compare_baseline(current_version: int, rows: list[dict[str, object]],
                     baseline_version: int | None,
                     baseline_rows: list[dict[str, object]]) -> list[str]:
    errors: list[str] = []
    if baseline_version is None:
        return errors
    if current_version < baseline_version:
        errors.append(
            f"facts_version decreased from baseline {baseline_version} to {current_version}")
    current = {str(row["fact"]): row for row in rows}
    for old in baseline_rows:
        fact = str(old["fact"])
        new = current.get(fact)
        if new is None:
            if current_version <= baseline_version:
                errors.append(
                    f"fact '{fact}' was removed without increasing facts_version "
                    f"above baseline {baseline_version} (current {current_version})")
            continue
        changed = [
            field for field in ("kind", "unit", "source", "bridge_metric",
                                "observe_path", "status")
            if old.get(field) != new.get(field)
        ]
        if changed and current_version <= baseline_version:
            details = ", ".join(
                f"{field} '{old.get(field)}' -> '{new.get(field)}'" for field in changed)
            errors.append(
                f"fact '{fact}' changed ({details}) without increasing facts_version "
                f"above baseline {baseline_version} (current {current_version})")
    return errors


def load_catalog(root: Path) -> tuple[dict[str, dict[str, str]], list[str]]:
    path = root / DEFAULT_METRICS
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read host-metric catalog {DEFAULT_METRICS}: {error}") from error
    rows: dict[str, dict[str, str]] = {}
    errors: list[str] = []
    content_seen = False
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not content_seen:
            content_seen = True
            if CATALOG_VERSION.fullmatch(raw) is None:
                errors.append(f"{DEFAULT_METRICS}:{number}: malformed catalog version")
            continue
        if not header_seen:
            header_seen = True
            if raw != CATALOG_HEADER:
                errors.append(f"{DEFAULT_METRICS}:{number}: malformed catalog header")
                return rows, errors
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 7:
            errors.append(
                f"{DEFAULT_METRICS}:{number}: expected 7 tab-separated fields")
            continue
        metric, kind, unit, source, labels, status, owner = cells
        if metric in rows:
            errors.append(f"{DEFAULT_METRICS}:{number}: duplicate metric '{metric}'")
            continue
        rows[metric] = {
            "kind": kind, "unit": unit, "source": source, "status": status,
            "owner": owner,
        }
    if not content_seen:
        errors.append(f"{DEFAULT_METRICS}: missing '# catalog_version N'")
    elif not header_seen:
        errors.append(f"{DEFAULT_METRICS}: missing catalog header")
    return rows, errors


def extract_sources(root: Path) -> tuple[dict[str, dict[str, str]], list[str]]:
    path = root / "tools/host-facts/src/host_source_registry.cpp"
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read host source registry: {error}") from error
    stripped = _strip_cpp_comments(text)
    index = stripped.find("kHostSources")
    if index < 0:
        return {}, ["tools/host-facts/src/host_source_registry.cpp: "
                    "missing kHostSources descriptor table"]
    equals = stripped.find("=", index)
    end = stripped.find("};", equals if equals >= 0 else index)
    if equals < 0 or end < 0:
        return {}, ["tools/host-facts/src/host_source_registry.cpp: "
                    "malformed kHostSources descriptor table"]
    block = stripped[equals:end]
    sources: dict[str, dict[str, str]] = {}
    errors: list[str] = []
    for match in SOURCE_DESCRIPTOR.finditer(block):
        source_id, source_root, source_path, read_only = match.groups()
        label = f"source '{source_id}'"
        if not SOURCE_ID.fullmatch(source_id):
            errors.append(f"{label}: malformed source id")
        if source_id in sources:
            errors.append(f"{label}: duplicate source descriptor")
        if source_root not in ("proc", "sys"):
            errors.append(f"{label}: root '{source_root}' must be proc or sys")
        if (not source_path or source_path.startswith("/") or "\\" in source_path
                or ".." in source_path.split("/")):
            errors.append(f"{label}: path '{source_path}' must be root-relative without '..'")
        if read_only != "true":
            errors.append(f"{label}: read_only must be true")
        if not errors or not any(error.startswith(label) for error in errors):
            sources[source_id] = {"root": source_root, "path": source_path}
    if not sources and not errors:
        errors.append("tools/host-facts/src/host_source_registry.cpp: "
                      "no kHostSources descriptors found")
    return sources, errors


def observe_contract_text(root: Path) -> str:
    texts: list[str] = []
    observe_host = root / "tools/nexigen-observe/src/host"
    if observe_host.is_dir():
        for path in sorted(observe_host.rglob("*")):
            if path.is_file() and path.suffix in SOURCE_SUFFIXES:
                texts.append(path.read_text(encoding="utf-8", errors="ignore"))
    snapshot_header = root / "tools/nexigen-observe/include/nexigen/observe/host_snapshot.hpp"
    if snapshot_header.is_file():
        texts.append(snapshot_header.read_text(encoding="utf-8", errors="ignore"))
    shared_src = root / "tools/host-facts/src"
    if shared_src.is_dir():
        for path in sorted(shared_src.rglob("*")):
            if path.is_file() and path.suffix in SOURCE_SUFFIXES:
                texts.append(path.read_text(encoding="utf-8", errors="ignore"))
    return "\n".join(texts)


def _validate_observe_path(fact: str, path_text: str, contract: str) -> list[str]:
    if path_text == "-":
        return []
    parts = path_text.split(".")
    if any(part == "" for part in parts):
        return [f"fact '{fact}': observe_path '{path_text}' has an empty segment"]
    if parts[0] not in OBSERVE_ROOTS:
        return [
            f"fact '{fact}': observe_path '{path_text}' root '{parts[0]}' is not "
            f"one of {', '.join(sorted(OBSERVE_ROOTS))}"
        ]
    if parts[0] in ("sources", "warnings") and len(parts) != 1:
        return [
            f"fact '{fact}': observe_path '{path_text}' must name top-level "
            f"'{parts[0]}' directly"
        ]
    leaf = parts[-1]
    if re.search(rf"(?<![A-Za-z0-9_]){re.escape(leaf)}(?![A-Za-z0-9_])", contract) is None:
        return [
            f"fact '{fact}': observe_path '{path_text}' leaf '{leaf}' is not "
            f"present in the observe host-snapshot contract"
        ]
    return []


def check_adapters_and_readonly(root: Path) -> list[str]:
    errors: list[str] = []
    for source_name, cmake_name in ADAPTERS:
        path = root / source_name
        try:
            raw = path.read_text(encoding="utf-8")
        except OSError as error:
            errors.append(f"adapter '{source_name}' unreadable: {error}")
            continue
        stripped = _strip_cpp_comments(raw)
        if ADAPTER_INCLUDE.search(stripped) is None:
            errors.append(
                f"adapter '{source_name}' does not include a nexigen/tools/host/ header")
        for label, pattern in ADAPTER_DIRECT_PATTERNS:
            if pattern.search(stripped):
                errors.append(
                    f"adapter '{source_name}' contains direct procfs/sysfs access '{label}'")
        cmake_path = root / cmake_name
        try:
            cmake_text = cmake_path.read_text(encoding="utf-8", errors="ignore")
        except OSError as error:
            errors.append(f"tool CMake '{cmake_name}' unreadable: {error}")
            continue
        if re.search(r"\bnexigen_host_facts\b", cmake_text) is None:
            errors.append(f"tool CMake '{cmake_name}' does not link nexigen_host_facts")

    shared_dir = root / "tools/host-facts/src"
    shared_texts: list[tuple[str, str]] = []
    if shared_dir.is_dir():
        for path in sorted(shared_dir.rglob("*")):
            if path.is_file() and path.suffix in SOURCE_SUFFIXES:
                shared_texts.append((
                    path.relative_to(root).as_posix(),
                    _strip_cpp_comments(path.read_text(encoding="utf-8", errors="ignore"))))
    else:
        errors.append("shared layer source directory tools/host-facts/src not found")
    has_read_only = False
    for name, text in shared_texts:
        if "O_RDONLY" in text:
            has_read_only = True
        for label, pattern in MUTATION_PATTERNS:
            if pattern.search(text):
                errors.append(f"shared source '{name}' contains write primitive '{label}'")
    if shared_texts and not has_read_only:
        errors.append("shared layer sources do not declare any read-only open (O_RDONLY)")
    return errors


def check_platform_contract(root: Path, registry: Path, facts_version: int) -> list[str]:
    path = root / DEFAULT_CONTRACTS
    try:
        text = path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read platform-contracts registry: {error}") from error
    rows: list[dict[str, str]] = []
    header_seen = False
    content_seen = False
    errors: list[str] = []
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not content_seen:
            content_seen = True
            if raw != CONTRACTS_HEADER:
                errors.append(
                    f"{DEFAULT_CONTRACTS}:{number}: header must be '{CONTRACTS_HEADER}'")
                return errors
            header_seen = True
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 7:
            errors.append(f"{DEFAULT_CONTRACTS}:{number}: expected 7 tab-separated fields")
            continue
        contract, owner, kind, version, source, marker, adr = cells
        rows.append({
            "number": str(number), "contract": contract, "owner": owner, "kind": kind,
            "version": version, "source": source, "marker": marker, "adr": adr,
        })
    if not content_seen or not header_seen:
        errors.append(f"{DEFAULT_CONTRACTS}: missing platform contracts header")
        return errors
    matches = [row for row in rows if row["contract"] == "host-facts"]
    if not matches:
        errors.append(f"{DEFAULT_CONTRACTS}: missing 'host-facts' row")
        return errors
    if len(matches) > 1:
        errors.append(
            f"{DEFAULT_CONTRACTS}: duplicate 'host-facts' rows at lines "
            f"{', '.join(row['number'] for row in matches)}")
        return errors
    row = matches[0]
    prefix = f"{DEFAULT_CONTRACTS}:{row['number']}: host-facts row"
    if row["kind"] != "host-fact-model":
        errors.append(
            f"{prefix}: kind '{row['kind']}' must be 'host-fact-model'")
    try:
        relative = registry.relative_to(root).as_posix()
    except ValueError:
        relative = DEFAULT_REGISTRY
    if row["source"] != relative:
        errors.append(f"{prefix}: source '{row['source']}' must be '{relative}'")
    if row["version"] != str(facts_version):
        errors.append(
            f"{prefix}: version '{row['version']}' does not match facts_version "
            f"{facts_version}")
    expected_marker = f"facts_version {facts_version}"
    if row["marker"] != expected_marker:
        errors.append(
            f"{prefix}: marker '{row['marker']}' does not match facts_version marker "
            f"'{expected_marker}'")
    return errors


def run_check(root: Path, registry: Path, baseline_path: str | None,
              git_ref: str, report: bool) -> int:
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry}: {error}") from error
    version, rows, errors = parse_registry_full(text)
    catalog, catalog_errors = load_catalog(root)
    errors.extend(catalog_errors)
    sources, source_errors = extract_sources(root)
    errors.extend(source_errors)
    baseline_version, baseline_rows = load_baseline(
        root, baseline_path, git_ref, registry)
    if version is None:
        for message in errors:
            print(message)
        print(f"host-facts: {len(errors)} violation(s)")
        return 1
    errors.extend(compare_baseline(version, rows, baseline_version, baseline_rows))

    # Source references.
    for row in rows:
        fact = str(row["fact"])
        owner = str(row["owner"])
        source = str(row["source"])
        if source == "-":
            continue
        for token in source.split(","):
            if token not in sources:
                errors.append(
                    f"fact '{fact}': unknown source '{token}' (owner {owner})")

    # Bridge metric one-to-one coverage and kind check.
    l1_metrics = {metric: info for metric, info in catalog.items()
                  if info.get("source") == "l1"}
    bridge_seen: dict[str, str] = {}
    for row in rows:
        fact = str(row["fact"])
        mapping = str(row["bridge_metric"])
        owner = str(row["owner"])
        if mapping == "-":
            continue
        row_info = catalog.get(mapping)
        if row_info is None:
            errors.append(
                f"fact '{fact}': bridge_metric '{mapping}' does not resolve to a "
                f"host-metric catalog row (owner {owner})")
            continue
        if row_info.get("source") != "l1":
            errors.append(
                f"fact '{fact}': bridge_metric '{mapping}' is not an l1 metric "
                f"(source '{row_info.get('source')}', owner {owner})")
            continue
        if str(row["kind"]) != row_info.get("kind"):
            errors.append(
                f"fact '{fact}': bridge_metric '{mapping}' kind mismatch "
                f"(registry '{row['kind']}', catalog '{row_info.get('kind')}', owner {owner})")
        if mapping in bridge_seen:
            errors.append(
                f"fact '{fact}': bridge_metric '{mapping}' is already mapped by "
                f"fact '{bridge_seen[mapping]}' (owner {owner})")
        else:
            bridge_seen[mapping] = fact
    for metric in sorted(l1_metrics):
        if metric not in bridge_seen:
            errors.append(
                f"l1 metric '{metric}' has no host-facts registry row mapping "
                f"(unregistered fact, owner {OWNER})")

    # Observe paths.
    contract = observe_contract_text(root)
    for row in rows:
        fact = str(row["fact"])
        path_text = str(row["observe_path"])
        errors.extend(_validate_observe_path(fact, path_text, contract))

    # Adapter structural ownership and read-only shared sources.
    errors.extend(check_adapters_and_readonly(root))

    # Unregistered bridge metric literals emitted by the adapter.
    bridge_source = root / "tools/nexigen-metrics-bridge/src/l1_collector.cpp"
    if bridge_source.is_file():
        stripped = _strip_cpp_comments(bridge_source.read_text(encoding="utf-8", errors="ignore"))
        for literal in sorted(set(BRIDGE_METRIC_LITERAL.findall(stripped))):
            if literal not in bridge_seen:
                errors.append(
                    f"adapter emits bridge metric '{literal}' without a registry row "
                    f"(mapping '{literal}', owner {OWNER})")

    errors.extend(check_platform_contract(root, registry, version))

    bridge_count = sum(1 for row in rows if row["bridge_metric"] != "-")
    observe_count = sum(1 for row in rows if row["observe_path"] != "-")
    if report:
        print(
            f"host-facts: facts={len(rows)} bridge_mappings={bridge_count} "
            f"observe_mappings={observe_count} sources={len(sources)} "
            f"facts_version={version}")
    if errors:
        for message in errors:
            print(message)
        print(f"host-facts: {len(errors)} violation(s)")
        return 1
    print(
        f"host-facts: ok ({len(rows)} fact(s); {bridge_count} bridge mapping(s); "
        f"{observe_count} observe mapping(s); {len(sources)} source(s); "
        f"facts_version {version})")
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
                        help="print fact, mapping and source counts")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"host-facts: root directory not found: {root}", file=sys.stderr)
        return 2
    registry = Path(args.registry) if args.registry else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run_check(root, registry, args.baseline, args.git_ref, args.report)
    except UsageError as error:
        print(f"host-facts: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
