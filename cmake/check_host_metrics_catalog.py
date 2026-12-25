#!/usr/bin/env python3
"""Enforce the versioned host-metric catalog contract (ADR 0105).

Host-observable metric names, kinds, units, sources, label schemas, status and
owners are registered in one strict TSV (`quality/host-metrics.tsv`). This
deterministic, compiler- and build-tree-free gate validates the catalog,
extracts emitted metrics from the production sources of `nexigen-metrics-bridge`
and `nexigen-probe`, compares the emitted set two-way against the registry,
requires a `catalog_version` bump for breaking row changes compared with the
baseline, and synchronizes the registry with the `host-metric-catalog` row in
`quality/platform-contracts.tsv`.

Usage:
  check_host_metrics_catalog.py [--root DIR] [--registry PATH]
                                [--baseline PATH] [--git-ref REF]
                                [--report]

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
from collections import Counter
from pathlib import Path

DEFAULT_REGISTRY = "quality/host-metrics.tsv"
DEFAULT_CONTRACTS = "quality/platform-contracts.tsv"
DEFAULT_GIT_REF = "HEAD"
CATALOG_HEADER = "# metric\tkind\tunit\tsource\tlabels\tstatus\towner"
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
ROW_FIELDS = 7
CONTRACT_FIELDS = 7
CATALOG_VERSION = re.compile(r"^# catalog_version ([1-9][0-9]*)$")
METRIC_NAME = re.compile(r"^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$")
KINDS = frozenset({
    "statistics",
    "observable-counter-u64",
    "observable-counter-double",
    "state",
})
SOURCES = ("l1", "l2", "self", "probe")
LABEL_ORDER = ("source", "entity", "cgroup", "device")
REQUIRED_LABELS = ("source", "entity")
STATUSES = frozenset({"stable", "experimental"})
MODULE_OWNER = re.compile(r"^[a-z][a-z0-9_]*$")

BRIDGE_CATALOG = "tools/nexigen-metrics-bridge/src/metric_catalog.cpp"
PROBE_SRC = "tools/nexigen-probe/src"
BRIDGE_OWNER = "tools/nexigen-metrics-bridge"
PROBE_OWNER = "tools/nexigen-probe"
PROBE_STATE_LITERAL = re.compile(r"^probe\.[a-z0-9_.]+$")
L2_LITERAL = re.compile(r"^(?:pmu|resctrl|ebpf|nvme|gpu)\.[a-z0-9_]+$")
BRIDGE_KIND = {
    "Statistics": "statistics",
    "ObservableCounterU64": "observable-counter-u64",
    "ObservableCounterDouble": "observable-counter-double",
    "State": "state",
}
L1_DESCRIPTOR = re.compile(
    r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*BridgeMetricKind::'
    r'(Statistics|ObservableCounterU64|ObservableCounterDouble|State)'
    r'\s*,\s*(?:true|false)\s*\}')
STRING_LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
PROBE_SOURCE_SUFFIXES = (".cpp", ".hpp", ".h", ".cc", ".cxx", ".inl", ".ipp")


class UsageError(ValueError):
    """Raised for missing roots or unreadable registry/baseline files."""


# ---------------------------------------------------------------------------
# catalog parsing and validation


def _parse_labels(metric: str, text: str) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    if text == "":
        return [], [f"metric '{metric}': labels are empty; required labels source,entity"]
    labels = text.split(",")
    if any(label == "" for label in labels):
        errors.append(f"metric '{metric}': labels contain an empty entry in '{text}'")
    duplicates = sorted({label for label in labels if labels.count(label) > 1})
    if duplicates:
        errors.append(
            f"metric '{metric}': duplicate label(s) {', '.join(duplicates)} in '{text}'")
    unknown = sorted({label for label in labels
                      if label and label not in LABEL_ORDER})
    if unknown:
        errors.append(
            f"metric '{metric}': unknown label(s) {', '.join(unknown)} in '{text}'")
    missing = [label for label in REQUIRED_LABELS if label not in labels]
    if missing:
        errors.append(
            f"metric '{metric}': missing required label(s) "
            f"{', '.join(missing)} in '{text}'")
    if not errors:
        ordered = sorted(labels, key=LABEL_ORDER.index)
        if labels != ordered:
            errors.append(
                f"metric '{metric}': labels '{text}' must follow order "
                f"source,entity,cgroup,device")
    return labels, errors


def _validate_owner(metric: str, owner: str, root: Path) -> list[str]:
    if not owner:
        return [f"metric '{metric}': owner is required"]
    if owner.startswith("/") or "\\" in owner or ".." in owner.split("/"):
        return [f"metric '{metric}': owner '{owner}' must be a relative POSIX path"]
    parts = owner.split("/")
    if any(not part for part in parts):
        return [f"metric '{metric}': owner '{owner}' has an empty path segment"]
    if parts[0] == "tools":
        if len(parts) != 2:
            return [f"metric '{metric}': owner '{owner}' must be a module or tools/<tool>"]
        if not (root / owner).is_dir():
            return [f"metric '{metric}': owner directory not found: {owner}"]
        return []
    if not MODULE_OWNER.fullmatch(owner):
        return [f"metric '{metric}': owner '{owner}' must be a module or tools/<tool>"]
    if not (root / "include" / "nexigen" / owner).is_dir():
        return [
            f"metric '{metric}': owner module directory not found: "
            f"include/nexigen/{owner}"]
    return []


def parse_catalog(text: str, root: Path | None, *, prefix: str,
                  validate_owner_paths: bool) -> tuple[int | None, list[dict[str, object]], list[str]]:
    rows: list[dict[str, object]] = []
    errors: list[str] = []
    version: int | None = None
    content_seen = False
    header_seen = False
    seen_metrics: set[str] = set()
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if not content_seen:
            content_seen = True
            match = CATALOG_VERSION.fullmatch(raw)
            if match is None:
                errors.append(
                    f"{prefix}:{number}: first non-empty line must be "
                    f"'# catalog_version N'")
                return None, rows, errors
            version = int(match.group(1))
            continue
        if not header_seen:
            header_seen = True
            if raw != CATALOG_HEADER:
                errors.append(
                    f"{prefix}:{number}: header must be '{CATALOG_HEADER}'")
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
        metric, kind, unit, source, labels_text, status, owner = cells
        label = metric if metric else f"@{number}"
        row_errors: list[str] = []
        for name, cell in (("metric", metric), ("kind", kind), ("unit", unit),
                           ("source", source), ("labels", labels_text),
                           ("status", status), ("owner", owner)):
            if cell == "":
                row_errors.append(f"metric '{label}': {name} is required")
            elif cell != cell.strip():
                row_errors.append(
                    f"metric '{label}': {name} has surrounding whitespace")
        if metric and not METRIC_NAME.fullmatch(metric):
            row_errors.append(
                f"metric '{metric}': name must match "
                f"^[a-z][a-z0-9_]*(?:\\.[a-z0-9_]+)+$")
        if metric and metric in seen_metrics:
            row_errors.append(f"metric '{metric}': duplicate metric name")
        if kind and kind not in KINDS:
            row_errors.append(f"metric '{label}': unknown kind '{kind}'")
        if unit and any(character.isspace() for character in unit):
            row_errors.append(
                f"metric '{label}': unit '{unit}' must not contain whitespace")
        if source and source not in SOURCES:
            row_errors.append(f"metric '{label}': unknown source '{source}'")
        labels: list[str] = []
        if labels_text:
            labels, label_errors = _parse_labels(label, labels_text)
            row_errors.extend(label_errors)
        if status and status not in STATUSES:
            row_errors.append(f"metric '{label}': unknown status '{status}'")
        if owner and validate_owner_paths and root is not None:
            row_errors.extend(_validate_owner(label, owner, root))
        for message in row_errors:
            errors.append(f"{prefix}:{number}: {message}")
        if not row_errors:
            seen_metrics.add(metric)
            rows.append({
                "number": number,
                "metric": metric,
                "kind": kind,
                "unit": unit,
                "source": source,
                "labels": labels_text,
                "label_list": labels,
                "status": status,
                "owner": owner,
            })
    if not content_seen:
        errors.append(f"{prefix}: missing '# catalog_version N' header")
    elif version is not None and not header_seen:
        errors.append(f"{prefix}: missing catalog header '{CATALOG_HEADER}'")
    return version, rows, errors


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
        version, rows, errors = parse_catalog(
            text, root, prefix="baseline", validate_owner_paths=False)
        if errors:
            raise UsageError("invalid baseline: " + "; ".join(errors))
        return version, rows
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
        return None, []
    version, rows, errors = parse_catalog(
        result.stdout, root, prefix="baseline", validate_owner_paths=False)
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
            f"catalog_version decreased from baseline {baseline_version} to "
            f"{current_version}")
    current = {str(row["metric"]): row for row in rows}
    for old in baseline_rows:
        metric = str(old["metric"])
        new = current.get(metric)
        if new is None:
            if current_version <= baseline_version:
                errors.append(
                    f"metric '{metric}' was removed without increasing "
                    f"catalog_version above baseline {baseline_version} "
                    f"(current {current_version})")
            continue
        changed = [
            field for field in ("kind", "unit", "source", "labels", "status")
            if old[field] != new[field]
        ]
        if changed and current_version <= baseline_version:
            details = ", ".join(
                f"{field} '{old[field]}' -> '{new[field]}'" for field in changed)
            errors.append(
                f"metric '{metric}' changed ({details}) without increasing "
                f"catalog_version above baseline {baseline_version} "
                f"(current {current_version})")
    return errors


# ---------------------------------------------------------------------------
# source extraction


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
                previous_alnum = index > 0 and text[index - 1].isalnum()
                if not previous_alnum:
                    out.append(char)
                    state = "char"
                else:
                    out.append(char)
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


def _string_literals(text: str) -> list[str]:
    return [match.group(1) for match in STRING_LITERAL.finditer(text)]


def _array_block_literals(text: str, name: str) -> list[str] | None:
    index = text.find(name)
    if index < 0:
        return None
    equals = text.find("=", index)
    if equals < 0:
        return None
    end = text.find("};", equals)
    if end < 0:
        return None
    return _string_literals(text[index:end + 1])


def _register_emitted(emitted: dict[str, dict[str, object]], metric: str,
                      source: str, origin: str, errors: list[str],
                      *, kind: str | None = None, unit: str | None = None) -> None:
    existing = emitted.get(metric)
    if existing is not None:
        if existing["source"] != source:
            errors.append(
                f"metric '{metric}' emitted from multiple sources: "
                f"{existing['source']} ({existing['origin']}) and "
                f"{source} ({origin})")
        elif kind is not None and existing.get("kind") is not None and \
                existing["kind"] != kind:
            errors.append(
                f"metric '{metric}' emitted with conflicting kinds "
                f"{existing['kind']} and {kind} in {origin}")
        return
    emitted[metric] = {
        "source": source,
        "origin": origin,
        "kind": kind,
        "unit": unit,
    }


def extract_emitted(root: Path) -> tuple[dict[str, dict[str, object]], list[str]]:
    emitted: dict[str, dict[str, object]] = {}
    errors: list[str] = []
    bridge_path = root / BRIDGE_CATALOG
    try:
        bridge_text = _strip_cpp_comments(
            bridge_path.read_text(encoding="utf-8", errors="ignore"))
    except OSError as error:
        errors.append(f"cannot read bridge metric catalog {BRIDGE_CATALOG}: {error}")
        bridge_text = None
    if bridge_text is not None:
        index = bridge_text.find("kL1Catalog")
        if index < 0:
            errors.append(
                f"{BRIDGE_CATALOG}: missing kL1Catalog descriptor table")
        else:
            end = bridge_text.find("};", index)
            block = bridge_text[index:end + 1] if end >= 0 else bridge_text[index:]
            descriptors = L1_DESCRIPTOR.findall(block)
            if not descriptors:
                errors.append(
                    f"{BRIDGE_CATALOG}: no kL1Catalog descriptors found")
            seen_l1: set[str] = set()
            for metric, unit, kind_name in descriptors:
                if metric in seen_l1:
                    errors.append(
                        f"{BRIDGE_CATALOG}: duplicate kL1Catalog descriptor "
                        f"'{metric}'")
                    continue
                seen_l1.add(metric)
                _register_emitted(
                    emitted, metric, "l1", BRIDGE_CATALOG, errors,
                    kind=BRIDGE_KIND[kind_name], unit=unit)
        self_names = _array_block_literals(bridge_text, "kSelfNames")
        self_suffixes = _array_block_literals(bridge_text, "kSelfSuffixes")
        if self_names is None or not self_names:
            errors.append(
                f"{BRIDGE_CATALOG}: missing or empty kSelfNames table")
        if self_suffixes is None:
            errors.append(
                f"{BRIDGE_CATALOG}: missing kSelfSuffixes table")
        elif self_names is not None and len(self_names) != len(self_suffixes):
            errors.append(
                f"{BRIDGE_CATALOG}: kSelfNames ({len(self_names)}) and "
                f"kSelfSuffixes ({len(self_suffixes)}) length mismatch")
        elif self_names is not None:
            for name, suffix in zip(self_names, self_suffixes):
                if not name.endswith("." + suffix):
                    errors.append(
                        f"{BRIDGE_CATALOG}: self metric '{name}' does not "
                        f"match suffix '{suffix}'")
        if self_names:
            for name in self_names:
                _register_emitted(emitted, name, "self", BRIDGE_CATALOG, errors)
        for literal in _string_literals(bridge_text):
            if PROBE_STATE_LITERAL.fullmatch(literal):
                _register_emitted(
                    emitted, literal, "probe", BRIDGE_CATALOG, errors)

    probe_root = root / PROBE_SRC
    if not probe_root.is_dir():
        errors.append(
            f"probe production source directory not found: {PROBE_SRC}")
    else:
        files = sorted(
            path for path in probe_root.rglob("*")
            if path.is_file() and path.suffix in PROBE_SOURCE_SUFFIXES)
        for path in files:
            relative = path.relative_to(root).as_posix()
            try:
                text = _strip_cpp_comments(
                    path.read_text(encoding="utf-8", errors="ignore"))
            except OSError as error:
                errors.append(f"cannot read probe source {relative}: {error}")
                continue
            for literal in _string_literals(text):
                if L2_LITERAL.fullmatch(literal):
                    _register_emitted(emitted, literal, "l2", relative, errors)
    return emitted, errors


# ---------------------------------------------------------------------------
# platform-contract synchronization


def check_platform_contract(root: Path, registry: Path, catalog_version: int) -> list[str]:
    errors: list[str] = []
    contracts_path = root / DEFAULT_CONTRACTS
    try:
        text = contracts_path.read_text(encoding="utf-8")
    except OSError as error:
        return [
            f"{DEFAULT_CONTRACTS}: cannot read platform-contracts registry: {error}"
        ]
    rows: list[dict[str, str]] = []
    content_seen = False
    header_seen = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "" or (header_seen and raw.startswith("#")):
            continue
        if not content_seen:
            content_seen = True
            if raw != CONTRACTS_HEADER:
                errors.append(
                    f"{DEFAULT_CONTRACTS}:{number}: header must be "
                    f"'{CONTRACTS_HEADER}'")
                return errors
            header_seen = True
            continue
        cells = raw.split("\t")
        if len(cells) != CONTRACT_FIELDS:
            errors.append(
                f"{DEFAULT_CONTRACTS}:{number}: expected {CONTRACT_FIELDS} "
                f"tab-separated fields, got {len(cells)}")
            continue
        contract, owner, kind, version, source, marker, adr = cells
        rows.append({
            "number": str(number),
            "contract": contract,
            "owner": owner,
            "kind": kind,
            "version": version,
            "source": source,
            "marker": marker,
            "adr": adr,
        })
    if not content_seen:
        errors.append(
            f"{DEFAULT_CONTRACTS}: missing platform contracts header")
        return errors
    matches = [row for row in rows if row["contract"] == "host-metric-catalog"]
    if not matches:
        errors.append(
            f"{DEFAULT_CONTRACTS}: missing 'host-metric-catalog' row")
        return errors
    if len(matches) > 1:
        errors.append(
            f"{DEFAULT_CONTRACTS}: duplicate 'host-metric-catalog' rows at "
            f"lines {', '.join(row['number'] for row in matches)}")
        return errors
    row = matches[0]
    prefix = f"{DEFAULT_CONTRACTS}:{row['number']}: host-metric-catalog row"
    if row["kind"] != "metric-catalog":
        errors.append(
            f"{prefix}: kind '{row['kind']}' must be 'metric-catalog'")
    try:
        relative = registry.relative_to(root).as_posix()
    except ValueError:
        relative = DEFAULT_REGISTRY
    if row["source"] != relative:
        errors.append(
            f"{prefix}: source '{row['source']}' must be '{relative}'")
    if row["version"] != str(catalog_version):
        errors.append(
            f"{prefix}: version '{row['version']}' does not match catalog "
            f"catalog_version {catalog_version}")
    expected_marker = f"catalog_version {catalog_version}"
    if row["marker"] != expected_marker:
        errors.append(
            f"{prefix}: marker '{row['marker']}' does not match catalog source "
            f"marker '{expected_marker}'")
    return errors


# ---------------------------------------------------------------------------
# main check


def owner_for_source(source: str) -> str:
    return PROBE_OWNER if source == "l2" else BRIDGE_OWNER


def compare_emitted(rows: list[dict[str, object]],
                    emitted: dict[str, dict[str, object]]) -> list[str]:
    errors: list[str] = []
    by_metric = {str(row["metric"]): row for row in rows}
    for metric in sorted(emitted):
        info = emitted[metric]
        source = str(info["source"])
        origin = str(info["origin"])
        row = by_metric.get(metric)
        if row is None:
            errors.append(
                f"unregistered emitted metric '{metric}' in {origin} "
                f"(source {source}, owner {owner_for_source(source)})")
            continue
        if row["source"] != source:
            errors.append(
                f"metric '{metric}': source mismatch (registered "
                f"'{row['source']}', emitted '{source}' in {origin})")
            continue
        if source == "l1":
            if info.get("kind") != row["kind"]:
                errors.append(
                    f"metric '{metric}': kind mismatch (registered "
                    f"'{row['kind']}', emitted '{info.get('kind')}' in {origin})")
            if info.get("unit") != row["unit"]:
                errors.append(
                    f"metric '{metric}': unit mismatch (registered "
                    f"'{row['unit']}', emitted '{info.get('unit')}' in {origin})")
    for row in rows:
        metric = str(row["metric"])
        if metric not in emitted:
            errors.append(
                f"stale registered metric '{metric}' (row {row['number']}, "
                f"source {row['source']}, owner {row['owner']}): no emitted "
                f"descriptor/name in declared source")
    return errors


def run_check(root: Path, registry: Path, baseline_path: str | None,
              git_ref: str, report: bool) -> int:
    try:
        text = registry.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry}: {error}") from error
    version, rows, errors = parse_catalog(
        text, root, prefix="host-metrics", validate_owner_paths=True)
    baseline_version, baseline_rows = load_baseline(
        root, baseline_path, git_ref, registry)
    if version is not None:
        errors.extend(compare_baseline(
            version, rows, baseline_version, baseline_rows))
        emitted, extraction_errors = extract_emitted(root)
        errors.extend(extraction_errors)
        errors.extend(compare_emitted(rows, emitted))
        errors.extend(check_platform_contract(root, registry, version))
    counts = Counter(str(row["source"]) for row in rows)
    if report:
        for row in rows:
            print(
                f"host-metrics: {row['metric']} kind={row['kind']} "
                f"unit={row['unit']} source={row['source']} "
                f"labels={row['labels']} status={row['status']} "
                f"owner={row['owner']}")
        print(f"host-metrics: metrics={len(rows)} catalog_version={version}")
        for source in SOURCES:
            print(f"host-metrics: source {source}={counts.get(source, 0)}")
    if errors:
        for message in errors:
            print(message)
        print(f"host-metrics: {len(errors)} violation(s)")
        return 1
    summary = " ".join(
        f"{source}={counts.get(source, 0)}" for source in SOURCES)
    print(
        f"host-metrics: ok ({len(rows)} metric(s); "
        f"catalog_version {version}; {summary})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument(
        "--registry", default=None,
        help=f"catalog path relative to root (default: {DEFAULT_REGISTRY})")
    parser.add_argument(
        "--baseline", default=None,
        help="baseline catalog file (default: git show <git-ref>:<registry>)")
    parser.add_argument(
        "--git-ref", default=DEFAULT_GIT_REF,
        help=f"revision holding the accepted baseline (default: {DEFAULT_GIT_REF})")
    parser.add_argument(
        "--report", action="store_true",
        help="print every registered metric and per-source counts")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"host-metrics: root directory not found: {root}", file=sys.stderr)
        return 2
    registry = Path(args.registry) if args.registry else Path(DEFAULT_REGISTRY)
    if not registry.is_absolute():
        registry = root / registry
    try:
        return run_check(root, registry, args.baseline, args.git_ref, args.report)
    except UsageError as error:
        print(f"host-metrics: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
