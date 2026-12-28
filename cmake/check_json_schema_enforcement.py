#!/usr/bin/env python3
"""Enforce JSON schema profile/normalizer declarations and consumed validation.

Validates the declarative profile registry and generated profile outputs,
scans owner production parser translation units for consumed generated
validator results and structured diagnostics fields, rejects legacy
hand-coded parser normalization/allow-empty special cases, and verifies
`parser-partial` field coverage and probe fixtures for every config schema.
Build-free: reads only the repository tree.

Usage:
  check_json_schema_enforcement.py [--root DIR] [--registry PATH]
      [--profiles PATH] [--probes PATH] [--report]

Exit codes: 0 clean, 1 violation, 2 usage or read error.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import json_contract_compiler as compiler  # noqa: E402
import json_contract_guard as guard  # noqa: E402
import json_contract_model as model  # noqa: E402
from json_schema_engine import (  # noqa: E402
    DEFAULT_PROFILES,
    DEFAULT_REGISTRY,
    PROFILES_HEADER,
    PROFILES_VERSION,
    UsageError,
    _profile_tokens,
    collect_property_paths,
    load_checked_schema,
    load_profile_schemas,
    load_profiles,
    parse_catalog,
)

PROBES_PATH = "tests/contracts/fixtures/field-coverage-probes.tsv"
COVERAGE_MANIFEST_PATH = "quality/json-schema-field-coverage.tsv"
PRODUCTION_MANIFEST_PATH = model.PRODUCTION_MANIFEST_PATH
PROFILE_CONTRACT_ID = "json-schema-profiles"
PROFILE_CONTRACT_KIND = "json-schema-profiles"
PROFILE_CONTRACT_OWNER = "tools/nexigen-observe"
PROFILE_CONTRACT_SOURCE = "quality/json-schema-profiles.tsv"
PLATFORM_CONTRACTS_PATH = "quality/platform-contracts.tsv"
CONTRACTS_HEADER = "# contract\towner\tkind\tversion\tsource\tmarker\tadr"
ADR_ACCEPTED = re.compile(
    r"(?im)^\s*[-*]?\s*\*{0,2}Status:?\*{0,2}\s*Accepted\b")
FORBIDDEN_LEGACY_NAMES = (
    "normalize_manifest_dependency_state",
    "normalize_manifest_dependency_states",
    "normalize_manifest_startup_dependencies",
    "normalize_manifest_app_dependencies",
    "normalized_manifest_dependency_states",
    "manifest_has_required_schema_shape",
    "normalize_dependency_state",
    "normalize_startup_dependencies",
    "normalize_app_dependencies",
    "normalize_arxml_dependency_states",
    "empty_session_root",
)


def _strip_comments(text: str) -> str:
    def blank(match: re.Match[str]) -> str:
        return re.sub(r"[^\n]", " ", match.group(0))

    pattern = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)
    return pattern.sub(blank, text)


def _matching_paren(text: str, open_index: int) -> int:
    depth = 0
    in_string: str | None = None
    escaped = False
    for index in range(open_index, len(text)):
        char = text[index]
        if in_string is not None:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == in_string:
                in_string = None
            continue
        if char in ('"', "'"):
            in_string = char
            continue
        if char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
            if depth == 0:
                return index
    return len(text) - 1


def _qualifier_prefix(prefix: str) -> str:
    reduced = prefix
    while True:
        updated = re.sub(r"[A-Za-z_][A-Za-z0-9_]*\s*::\s*$", "", reduced)
        if updated == reduced:
            return reduced
        reduced = updated


def _production_sources(root: Path) -> list[Path]:
    files: list[Path] = []
    src = root / "src"
    if src.is_dir():
        files.extend(path for path in src.rglob("*.cpp")
                     if "generated" not in path.parts)
    tools = root / "tools"
    if tools.is_dir():
        for tool in sorted(p for p in tools.iterdir() if p.is_dir()):
            tool_src = tool / "src"
            if tool_src.is_dir():
                files.extend(path for path in tool_src.rglob("*.cpp")
                             if "generated" not in path.parts)
    return sorted(set(files))


def _owner_parser_sources(root: Path, owner: str) -> list[Path]:
    if owner.startswith("tools/"):
        base = root / owner / "src"
    else:
        base = root / "src" / owner
    if not base.is_dir():
        return []
    return sorted(path for path in base.rglob("*.cpp")
                  if "generated" not in path.parts)


def _validator_context_errors(relative: str, code: str, symbol: str,
                              only_start: int | None = None) -> list[str]:
    errors: list[str] = []
    pattern = re.compile(r"\b" + re.escape(symbol) + r"\s*\(")
    for match in pattern.finditer(code):
        if only_start is not None and match.start() != only_start:
            continue
        start = match.start()
        open_index = match.end() - 1
        end = _matching_paren(code, open_index)
        before = _qualifier_prefix(code[max(0, start - 400):start])
        stripped = before.rstrip()
        what = f"{relative}: call to {symbol}"
        if re.search(r"static_cast\s*<\s*void\s*>\s*\(\s*$", stripped):
            errors.append(f"{what}: result cast to void (ignored)")
            continue
        if re.search(r"\(\s*void\s*\)\s*$", stripped):
            errors.append(f"{what}: result cast to void (ignored)")
            continue
        if re.search(r"\[\[\s*maybe_unused\s*\]\]", before):
            errors.append(f"{what}: result marked [[maybe_unused]] (ignored)")
            continue
        if re.search(r"\breturn\s*$", stripped):
            continue
        if stripped.endswith("!"):
            continue
        if re.search(r"=\s*$", stripped):
            lhs = stripped[:-1].rstrip()
            lhs = re.sub(r"^.*[;{}]", "", lhs).strip()
            identifiers = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", lhs)
            variable = identifiers[-1] if identifiers else ""
            if not variable or variable in ("return", "const", "bool", "auto"):
                errors.append(f"{what}: assignment target is not a named result")
                continue
            later = code[end + 1:]
            uses = [m for m in re.finditer(r"\b" + re.escape(variable) + r"\b", later)]
            meaningful = False
            for use in uses:
                context = later[max(0, use.start() - 24):use.end() + 8]
                if re.search(r"\(\s*void\s*\)\s*" + re.escape(variable), context):
                    continue
                if re.search(r"\b" + re.escape(variable) + r"\s*=", context) and \
                        "==" not in context and "!=" not in context:
                    continue
                meaningful = True
                break
            if not meaningful:
                errors.append(
                    f"{what}: result assigned to unused variable '{variable}'")
            continue
        if re.search(r"\bif\s*\(\s*$", stripped):
            errors.append(f"{what}: result used as positive condition (not negated)")
            continue
        if stripped.endswith(("&&", "||", ",")):
            continue
        last = stripped[-1] if stripped else ""
        if not stripped or last in ";{}":
            errors.append(f"{what}: result discarded as a bare call")
            continue
        if stripped.endswith("("):
            continue
        errors.append(f"{what}: result discarded or used in unsupported expression")
    return errors


def _partial_failure_errors(relative: str, code: str, symbol: str,
                            only_start: int | None = None) -> list[str]:
    if not re.search(r"\b" + re.escape(symbol) + r"\s*\(", code):
        return []
    if "failure.path" in code and "failure.keyword" in code:
        return []
    errors: list[str] = []
    pattern = re.compile(r"\b" + re.escape(symbol) + r"\s*\(")
    for match in pattern.finditer(code):
        if only_start is not None and match.start() != only_start:
            continue
        start = match.start()
        open_index = match.end() - 1
        end = _matching_paren(code, open_index)
        before = _qualifier_prefix(code[max(0, start - 400):start]).rstrip()
        after = code[end + 1:].lstrip()
        if after.startswith(")"):
            after = after[1:].lstrip()
        returns_directly = False
        if re.search(r"\bif\s*\(\s*!", before) and before.endswith("!"):
            if after.startswith("{"):
                body = after[1:].lstrip()
                returns_directly = body.startswith("return")
            else:
                returns_directly = after.startswith("return")
        if returns_directly:
            continue
        errors.append(
            f"{relative}: partial validator {symbol} failure branch lacks "
            "failure.path/failure.keyword diagnostics")
    return errors


def _locally_defined_symbols(sources: dict[Path, str],
                             symbols: list[str]) -> set[str]:
    defined: set[str] = set()
    for code in sources.values():
        for symbol in symbols:
            for match in re.finditer(r"\b" + re.escape(symbol) + r"\s*\(", code):
                prefix = code[max(0, match.start() - 200):match.start()]
                last_sep = max(prefix.rfind(";"), prefix.rfind("{"), prefix.rfind("}"))
                segment = prefix[last_sep + 1:] if last_sep >= 0 else prefix
                if any(token in segment for token in ("(", "=", "!", "return", "if ")):
                    continue
                if segment.rstrip().endswith("::") or not segment.strip():
                    continue
                defined.add(symbol)
                break
    return defined


def _is_qualified_generated(code: str, start: int) -> bool:
    prefix = code[max(0, start - 80):start]
    return re.search(r"generated_json_schema\s*::\s*$", prefix) is not None


def _profile_contract_errors(root: Path, profiles_version: int) -> tuple[list[str], str]:
    """Synchronize the profile registry with its platform-contract row and ADR."""
    errors: list[str] = []
    registry_path = root / PLATFORM_CONTRACTS_PATH
    try:
        text = registry_path.read_text(encoding="utf-8")
    except OSError as error:
        return ([f"platform-contracts: cannot read {PLATFORM_CONTRACTS_PATH}: {error}"], "")
    header_seen = False
    first_content = True
    rows: dict[str, dict[str, str]] = {}
    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if first_content:
            first_content = False
            if raw != CONTRACTS_HEADER:
                errors.append(
                    f"platform-contracts:{number}: first non-empty line must be "
                    f"'{CONTRACTS_HEADER}'")
                return errors, ""
            header_seen = True
            continue
        if raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 7:
            errors.append(
                f"platform-contracts:{number}: expected 7 tab-separated fields, "
                f"got {len(cells)}")
            continue
        contract, owner, kind, version, source, marker, adr = cells
        if any(cell != cell.strip() for cell in cells):
            errors.append(
                f"platform-contracts:{number}: contract '{contract}': row has "
                "surrounding whitespace")
            continue
        if not contract:
            errors.append(
                f"platform-contracts:{number}: contract id is required")
            continue
        if contract in rows:
            errors.append(
                f"platform-contracts:{number}: duplicate row for contract "
                f"'{contract}'")
            continue
        rows[contract] = {
            "number": str(number),
            "contract": contract,
            "owner": owner,
            "kind": kind,
            "version": version,
            "source": source,
            "marker": marker,
            "adr": adr,
        }
    if first_content or not header_seen:
        errors.append(
            f"platform-contracts: missing registry header '{CONTRACTS_HEADER}'")
    matches = [row for row in rows.values()
               if row["contract"] == PROFILE_CONTRACT_ID]
    if not matches:
        errors.append(
            f"platform-contracts: missing '{PROFILE_CONTRACT_ID}' contract row in "
            f"{PLATFORM_CONTRACTS_PATH}")
        return errors, ""
    row = matches[0]
    line = row["number"]
    if row["owner"] != PROFILE_CONTRACT_OWNER:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': owner "
            f"'{row['owner']}' must be '{PROFILE_CONTRACT_OWNER}'")
    if row["kind"] != PROFILE_CONTRACT_KIND:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': kind "
            f"'{row['kind']}' must be '{PROFILE_CONTRACT_KIND}'")
    if row["source"] != PROFILE_CONTRACT_SOURCE:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': source "
            f"'{row['source']}' must be '{PROFILE_CONTRACT_SOURCE}'")
    expected_marker = f"schema_profiles {profiles_version}"
    if row["marker"] != expected_marker:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': marker "
            f"'{row['marker']}' does not match source profile version "
            f"(expected '{expected_marker}' in {PROFILE_CONTRACT_SOURCE})")
    try:
        row_version = int(row["version"])
    except ValueError:
        row_version = -1
    if row_version != profiles_version:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': version "
            f"'{row['version']}' does not match {PROFILE_CONTRACT_SOURCE} version "
            f"{profiles_version}")
    adr = row["adr"]
    adr_path = root / "docs" / "adr" / adr
    if not adr or not adr_path.is_file():
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': adr "
            f"'{adr}' not found under docs/adr/")
        return errors, adr
    adr_text = adr_path.read_text(encoding="utf-8", errors="ignore")
    if ADR_ACCEPTED.search(adr_text) is None:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': adr "
            f"'{adr}' is not Accepted")
    if "platform-contracts" not in adr_text:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': adr "
            f"'{adr}' does not mention platform-contracts")
    if PROFILE_CONTRACT_ID not in adr_text:
        errors.append(
            f"platform-contracts:{line}: contract '{PROFILE_CONTRACT_ID}': adr "
            f"'{adr}' does not mention '{PROFILE_CONTRACT_ID}'")
    return errors, adr


def _semantic_profile_rows(rows: list[dict[str, object]]
                           ) -> dict[tuple[str, str], tuple[str, list[str], list[str]]]:
    return {
        (str(row["schema"]), str(row["profile"])): (
            str(row["required"]),
            sorted(str(token) for token in row["allow_empty"]),
            sorted(str(token) for token in row["lowercase"]),
        )
        for row in rows
    }


def _parse_profiles_baseline(text: str
                             ) -> tuple[int | None,
                                        dict[tuple[str, str],
                                             tuple[str, list[str], list[str]]],
                                        list[str]]:
    version: int | None = None
    rows: dict[tuple[str, str], tuple[str, list[str], list[str]]] = {}
    errors: list[str] = []
    seen_version = False
    seen_header = False
    for number, raw in enumerate(text.splitlines(), start=1):
        if not seen_version:
            if raw.strip() == "":
                continue
            match = PROFILES_VERSION.fullmatch(raw)
            if match is None or int(match.group(1)) <= 0:
                return None, rows, [
                    f"profiles-baseline:{number}: first non-empty line must be "
                    "'# schema_profiles N'"]
            version = int(match.group(1))
            seen_version = True
            continue
        if not seen_header:
            if raw.strip() == "":
                continue
            if raw != PROFILES_HEADER:
                return version, rows, [
                    f"profiles-baseline:{number}: header must be '{PROFILES_HEADER}'"]
            seen_header = True
            continue
        if raw.strip() == "" or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            errors.append(
                f"profiles-baseline:{number}: expected 5 tab-separated fields, "
                f"got {len(cells)}")
            continue
        schema_id, profile, required, allow_empty, lowercase = cells
        if any(cell == "" or cell != cell.strip() for cell in cells):
            errors.append(
                f"profiles-baseline:{number}: empty or whitespace-padded field")
            continue
        if required not in ("enforced", "relaxed"):
            errors.append(
                f"profiles-baseline:{number}: invalid required '{required}'")
            continue
        allow_tokens, allow_error = _profile_tokens(allow_empty)
        lower_tokens, lower_error = _profile_tokens(lowercase)
        if allow_error or lower_error:
            errors.append(
                f"profiles-baseline:{number}: invalid profile tokens")
            continue
        key = (schema_id, profile)
        if key in rows:
            errors.append(
                f"profiles-baseline:{number}: duplicate row for "
                f"({schema_id}, {profile})")
            continue
        rows[key] = (required, sorted(allow_tokens), sorted(lower_tokens))
    if not seen_version:
        errors.append("profiles-baseline: missing '# schema_profiles N' header")
    elif not seen_header:
        errors.append(f"profiles-baseline: missing header '{PROFILES_HEADER}'")
    return version, rows, errors


def _load_profiles_baseline(root: Path, baseline_path: str | None,
                            git_ref: str
                            ) -> tuple[dict[tuple[str, str],
                                             tuple[str, list[str], list[str]]],
                                       int | None]:
    """Load a baseline profile map; an absent git baseline skips comparison."""
    if baseline_path:
        path = Path(baseline_path)
        if not path.is_absolute():
            path = root / path
        try:
            text = path.read_text(encoding="utf-8")
        except OSError as error:
            raise UsageError(f"cannot read baseline {path}: {error}") from error
        version, rows, errors = _parse_profiles_baseline(text)
        if errors:
            raise UsageError("invalid profiles baseline: " + "; ".join(errors))
        return rows, version
    result = subprocess.run(
        ["git", "-C", str(root), "show",
         f"{git_ref}:{PROFILE_CONTRACT_SOURCE}"],
        capture_output=True, text=True,
    )
    if result.returncode != 0:
        return {}, None
    version, rows, errors = _parse_profiles_baseline(result.stdout)
    if errors:
        return {}, None
    return rows, version


def _compare_profiles_baseline(
        profiles_version: int,
        profile_rows: list[dict[str, object]],
        baseline_rows: dict[tuple[str, str], tuple[str, list[str], list[str]]],
        baseline_version: int | None) -> list[str]:
    if baseline_version is None:
        return []
    errors: list[str] = []
    if profiles_version < baseline_version:
        errors.append(
            f"{PROFILE_CONTRACT_SOURCE}: version decreased from "
            f"{baseline_version} to {profiles_version}; profile changes require "
            "a version bump")
        return errors
    current = _semantic_profile_rows(profile_rows)
    if current == baseline_rows:
        return errors
    changed = sorted(set(current) | set(baseline_rows))
    changed_rows = [
        key for key in changed if current.get(key) != baseline_rows.get(key)]
    detail = ", ".join(f"{schema}/{profile}" for schema, profile in changed_rows)
    if profiles_version <= baseline_version:
        errors.append(
            f"{PROFILE_CONTRACT_SOURCE}: semantic profile change(s) ({detail}) "
            f"require version greater than baseline {baseline_version} "
            f"(got {profiles_version}) and a new ADR-backed "
            f"'{PROFILE_CONTRACT_ID}' contract row")
    return errors


def _config_coverage_errors(root: Path, catalog_rows: list[dict[str, object]],
                            schemas: dict[str, dict[str, object]],
                            probes_path: Path) -> list[str]:
    errors: list[str] = []
    probes: dict[str, dict[str, str]] = {}
    try:
        probe_lines = probes_path.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        raise UsageError(f"cannot read probe registry {probes_path}: {error}") from error
    for raw in probe_lines:
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 5:
            continue
        probe, schema_id, direction, test_target, fixture = cells
        probes[probe] = {
            "schema": schema_id,
            "direction": direction,
            "test_target": test_target,
            "fixture": fixture,
        }
    manifest_path = root / COVERAGE_MANIFEST_PATH
    try:
        manifest_lines = manifest_path.read_text(encoding="utf-8").splitlines()
    except OSError as error:
        raise UsageError(f"cannot read field-coverage manifest {manifest_path}: {error}") from error
    coverage: dict[tuple[str, str, str], str] = {}
    for raw in manifest_lines:
        if not raw.strip() or raw.startswith("#"):
            continue
        cells = raw.split("\t")
        if len(cells) != 4:
            continue
        schema_id, path, direction, probe = cells
        coverage[(schema_id, path, direction)] = probe
    configs = [row for row in catalog_rows if str(row["kind"]) == "config"]
    for row in configs:
        schema_id = str(row["schema"])
        schema = schemas.get(schema_id)
        if schema is None:
            continue
        paths = collect_property_paths(schema)
        schema_probes = sorted(
            probe for probe, entry in probes.items()
            if entry["schema"] == schema_id and entry["direction"] == "parser-partial")
        if not schema_probes:
            errors.append(
                f"schema '{schema_id}': missing parser-partial probe in coverage probe registry")
        for probe in schema_probes:
            fixture = probes[probe]["fixture"]
            fixture_path = root / "tests" / "contracts" / "fixtures" / fixture
            if not fixture_path.is_file():
                errors.append(
                    f"schema '{schema_id}': probe '{probe}' fixture is missing "
                    f"({fixture_path.relative_to(root).as_posix()})")
        for path in paths:
            probe = coverage.get((schema_id, path, "parser-partial"))
            if probe is None:
                errors.append(
                    f"schema '{schema_id}': property path '{path}' is missing "
                    "parser-partial coverage")
                continue
            entry = probes.get(probe)
            if entry is None:
                errors.append(
                    f"schema '{schema_id}': path '{path}' parser-partial probe "
                    f"'{probe}' is not registered")
            elif (entry["schema"] != schema_id or
                  entry["direction"] != "parser-partial"):
                errors.append(
                    f"schema '{schema_id}': path '{path}' parser-partial probe "
                    f"'{probe}' schema/direction mismatch")
    return errors


def _generated_output_errors(root: Path, compiled: list[dict[str, object]]
                             ) -> tuple[list[str], int, int]:
    errors: list[str] = []
    validators = 0
    normalizers = 0
    manifest_path = root / PRODUCTION_MANIFEST_PATH
    committed_rows: dict[tuple[str, str, str], list[str]] = {}
    if not manifest_path.is_file():
        errors.append(f"generated production manifest {PRODUCTION_MANIFEST_PATH}: missing")
    else:
        text = manifest_path.read_text(encoding="utf-8", errors="replace")
        lines = text.splitlines()
        if len(lines) < 2 or lines[0] != model.PRODUCTION_MANIFEST_VERSION_HEADER:
            errors.append(
                f"generated production manifest {PRODUCTION_MANIFEST_PATH}: "
                "malformed version header (expected '# production_descriptors 3')")
        elif lines[1] != model.PRODUCTION_MANIFEST_HEADER:
            errors.append(
                f"generated production manifest {PRODUCTION_MANIFEST_PATH}: "
                "malformed column header")
        committed_rows = guard._production_manifest_rows(text)
    headers: dict[str, str] = {}
    sources: dict[str, str] = {}
    for descriptor in model._config_descriptors(compiled):
        schema_id = str(descriptor["schema"])
        owner = model.production_owner(descriptor)
        header_path = model.production_header_path(owner)
        source_path = model.production_unit_path(owner)
        if header_path not in headers:
            actual = root / header_path
            if not actual.is_file():
                headers[header_path] = ""
                errors.append(
                    f"owner '{owner}': missing generated production header {header_path}")
            else:
                headers[header_path] = actual.read_text(encoding="utf-8", errors="replace")
        if source_path not in sources:
            actual = root / source_path
            if not actual.is_file():
                sources[source_path] = ""
                errors.append(
                    f"owner '{owner}': missing generated production source {source_path}")
            else:
                sources[source_path] = actual.read_text(encoding="utf-8", errors="replace")
        header_text = headers[header_path]
        source_text = sources[source_path]
        base_symbol = model.production_symbol(schema_id)
        validators += 1
        if header_text and f"{base_symbol}(" not in header_text:
            errors.append(
                f"schema '{schema_id}': generated owner header {header_path} is missing "
                f"validator symbol '{base_symbol}'")
        if source_text and f"{base_symbol}(" not in source_text:
            errors.append(
                f"schema '{schema_id}': generated owner source {source_path} is missing "
                f"validator definition '{base_symbol}'")
        profiles = descriptor.get("profiles", [])
        if not profiles:
            errors.append(
                f"schema '{schema_id}': owner header {header_path} has no generated "
                "profile descriptors")
        for profile in profiles:
            profile_name = str(profile["profile"])
            validator_symbol = str(profile["validator_symbol"])
            normalizer_symbol = profile.get("normalizer_symbol")
            validators += 1
            if header_text and f"{validator_symbol}(" not in header_text:
                errors.append(
                    f"schema '{schema_id}' profile '{profile_name}': generated owner "
                    f"header {header_path} is missing validator symbol '{validator_symbol}'")
            if source_text and f"{validator_symbol}(" not in source_text:
                errors.append(
                    f"schema '{schema_id}' profile '{profile_name}': generated owner "
                    f"source {source_path} is missing validator definition "
                    f"'{validator_symbol}'")
            if normalizer_symbol:
                normalizers += 1
                if header_text and f"{normalizer_symbol}(" not in header_text:
                    errors.append(
                        f"schema '{schema_id}' profile '{profile_name}': generated owner "
                        f"header {header_path} is missing normalizer symbol "
                        f"'{normalizer_symbol}'")
                if source_text and f"{normalizer_symbol}(" not in source_text:
                    errors.append(
                        f"schema '{schema_id}' profile '{profile_name}': generated owner "
                        f"source {source_path} is missing normalizer definition "
                        f"'{normalizer_symbol}'")
            if manifest_path.is_file():
                key = (owner, schema_id, profile_name)
                row = committed_rows.get(key)
                if row is None:
                    errors.append(
                        f"schema '{schema_id}' profile '{profile_name}': missing production "
                        f"manifest row in {PRODUCTION_MANIFEST_PATH}")
                else:
                    if row[6] != validator_symbol:
                        errors.append(
                            f"schema '{schema_id}' profile '{profile_name}': production "
                            f"manifest validator symbol '{row[6]}' does not match "
                            f"'{validator_symbol}'")
                    expected_normalizer = str(normalizer_symbol or "-")
                    if row[7] != expected_normalizer:
                        errors.append(
                            f"schema '{schema_id}' profile '{profile_name}': production "
                            f"manifest normalizer symbol '{row[7]}' does not match "
                            f"'{expected_normalizer}'")
                    if row[4] != header_path:
                        errors.append(
                            f"schema '{schema_id}' profile '{profile_name}': production "
                            f"manifest header '{row[4]}' does not match '{header_path}'")
                    if row[5] != source_path:
                        errors.append(
                            f"schema '{schema_id}' profile '{profile_name}': production "
                            f"manifest source '{row[5]}' does not match '{source_path}'")
    return errors, validators, normalizers


def run_check(root: Path, registry: str | None, profiles: str | None,
              probes: str | None, report: bool,
              baseline_path: str | None = None,
              git_ref: str = "HEAD") -> int:
    registry_path = Path(registry) if registry else Path(DEFAULT_REGISTRY)
    if not registry_path.is_absolute():
        registry_path = root / registry_path
    profiles_path = Path(profiles) if profiles else Path(DEFAULT_PROFILES)
    if not profiles_path.is_absolute():
        profiles_path = root / profiles_path
    probes_path = Path(probes) if probes else Path(PROBES_PATH)
    if not probes_path.is_absolute():
        probes_path = root / probes_path
    try:
        catalog_text = registry_path.read_text(encoding="utf-8")
    except OSError as error:
        raise UsageError(f"cannot read registry {registry_path}: {error}") from error
    if not profiles_path.is_file():
        raise UsageError(f"cannot read profiles {profiles_path}")
    version, catalog_rows, errors = parse_catalog(catalog_text, root, check_tree=True)
    if version is None and errors:
        for message in errors:
            print(message)
        print(f"json-schema-enforcement: {len(errors)} violation(s)")
        return 1
    errors = list(errors)
    schemas: dict[str, dict[str, object]] = {}
    if not errors:
        schemas, schema_errors = load_profile_schemas(root, catalog_rows)
        errors.extend(schema_errors)
    profiles_version: int | None = None
    profile_adr = ""
    profile_rows: list[dict[str, object]] = []
    if not errors:
        profiles_version, profile_rows, profile_errors = load_profiles(
            root, str(profiles_path), catalog_rows, schemas)
        errors.extend(profile_errors)
    if not errors and profiles_version is not None:
        contract_errors, profile_adr = _profile_contract_errors(
            root, profiles_version)
        errors.extend(contract_errors)
    baseline_rows: dict[tuple[str, str],
                        tuple[str, list[str], list[str]]] = {}
    baseline_version: int | None = None
    if not errors and profiles_version is not None:
        baseline_rows, baseline_version = _load_profiles_baseline(
            root, baseline_path, git_ref)
        errors.extend(_compare_profiles_baseline(
            profiles_version, profile_rows, baseline_rows, baseline_version))
    if not errors:
        seen_keys: set[tuple[str, str]] = set()
        for row in profile_rows:
            key = (str(row["schema"]), str(row["profile"]))
            if key in seen_keys:
                errors.append(
                    f"schema '{key[0]}' profile '{key[1]}': duplicate profile declaration")
            seen_keys.add(key)

    compiled: list[dict[str, object]] = []
    if not errors:
        compiled, compile_errors = compiler.compile_contracts(
            root, str(registry_path), str(profiles_path))
        errors.extend(compile_errors)
    if errors:
        for message in errors:
            print(message)
        print(f"json-schema-enforcement: {len(errors)} violation(s)")
        return 1

    config_descriptors = model._config_descriptors(compiled)
    descriptor_by_schema = {str(d["schema"]): d for d in config_descriptors}
    errors.extend(_config_coverage_errors(root, catalog_rows, schemas, probes_path))
    generated_errors, validators_checked, normalizers_checked = (
        _generated_output_errors(root, compiled))
    errors.extend(generated_errors)

    all_sources = _production_sources(root)
    source_texts: dict[Path, str] = {}
    for path in all_sources:
        try:
            source_texts[path] = _strip_comments(
                path.read_text(encoding="utf-8", errors="replace"))
        except OSError as error:
            raise UsageError(f"cannot read source {path}: {error}") from error

    # Reject legacy ad-hoc normalization/allow-empty helpers everywhere in
    # production parser translation units.
    for path, code in source_texts.items():
        relative = path.relative_to(root).as_posix()
        for legacy in FORBIDDEN_LEGACY_NAMES:
            if re.search(r"\b" + re.escape(legacy) + r"\b", code):
                errors.append(
                    f"{relative}: legacy parser special-case helper '{legacy}' is forbidden")

    # Collect owner parser sources per config schema (catalog owner plus the
    # mirror/production owner that loads the schema).
    owner_sources_by_schema: dict[str, list[Path]] = {}
    owner_file_pairs: set[tuple[str, Path]] = set()
    for row in catalog_rows:
        if str(row["kind"]) != "config":
            continue
        schema_id = str(row["schema"])
        descriptor = descriptor_by_schema.get(schema_id)
        owners = {str(row["owner"])}
        if descriptor is not None:
            owners.add(model.production_owner(descriptor))
        candidates: set[Path] = set()
        for owner in sorted(owners):
            for path in _owner_parser_sources(root, owner):
                candidates.add(path)
                owner_file_pairs.add((schema_id, path))
        owner_sources_by_schema[schema_id] = sorted(candidates)

    # Known validator symbols: base full validator plus every profile symbol.
    validator_symbols_by_schema: dict[str, list[str]] = {}
    normalizer_symbols: list[tuple[str, str, str]] = []
    for descriptor in config_descriptors:
        schema_id = str(descriptor["schema"])
        symbols = [model.production_symbol(schema_id)]
        for profile in descriptor.get("profiles", []):
            symbols.append(str(profile["validator_symbol"]))
            if profile.get("normalizer_symbol"):
                normalizer_symbols.append(
                    (schema_id, str(profile["profile"]),
                     str(profile["normalizer_symbol"])))
        validator_symbols_by_schema[schema_id] = sorted(set(symbols), key=len, reverse=True)

    all_symbols = sorted({symbol for symbols in validator_symbols_by_schema.values()
                          for symbol in symbols}, key=len, reverse=True)
    symbol_pattern = re.compile(r"\b(" + "|".join(
        re.escape(symbol) for symbol in all_symbols) + r")\s*\(")
    locally_defined = _locally_defined_symbols(source_texts, all_symbols)

    scanned_files: set[str] = set()
    for path, code in source_texts.items():
        relative = path.relative_to(root).as_posix()
        for match in symbol_pattern.finditer(code):
            symbol = match.group(1)
            if symbol in locally_defined and not _is_qualified_generated(code, match.start()):
                continue
            errors.extend(_validator_context_errors(relative, code, symbol, match.start()))
            if symbol.endswith("_partial"):
                errors.extend(_partial_failure_errors(relative, code, symbol, match.start()))
            scanned_files.add(relative)

    # Every config schema needs a consumed generated validator in its owner
    # parser sources, and declared normalizers/allow-empty profile validators
    # must be referenced where declared.
    for descriptor in config_descriptors:
        schema_id = str(descriptor["schema"])
        candidate_texts = [
            (path, source_texts.get(path, ""))
            for path in owner_sources_by_schema.get(schema_id, [])
            if path in source_texts
        ]
        combined = "\n".join(code for _path, code in candidate_texts)
        symbols = validator_symbols_by_schema.get(schema_id, [])
        referenced = [symbol for symbol in symbols
                      if re.search(r"\b" + re.escape(symbol) + r"\s*\(", combined)]
        if not referenced:
            owner_list = ", ".join(
                path.relative_to(root).as_posix() for _p, _c in candidate_texts) or "-"
            errors.append(
                f"schema '{schema_id}': owner parser sources ({owner_list}) do not "
                "reference a generated validator")
        for profile in descriptor.get("profiles", []):
            profile_name = str(profile["profile"])
            normalizer = profile.get("normalizer_symbol")
            validator_symbol = str(profile["validator_symbol"])
            if normalizer:
                normalizer_pattern = r"\b" + re.escape(str(normalizer)) + r"\s*\("
                if not re.search(normalizer_pattern, combined):
                    errors.append(
                        f"schema '{schema_id}' profile '{profile_name}': owner parser "
                        f"sources do not call generated normalizer '{normalizer}'")
            if (profile.get("lowercase") or profile.get("allow_empty")) and not normalizer:
                if not re.search(r"\b" + re.escape(validator_symbol) + r"\s*\(", combined):
                    errors.append(
                        f"schema '{schema_id}' profile '{profile_name}': owner parser "
                        f"sources do not call generated profile validator "
                        f"'{validator_symbol}'")

    for owner in sorted({model.production_owner(d)
                         for d in config_descriptors}):
        for path in _owner_parser_sources(root, owner):
            if path in source_texts:
                owner_file_pairs.add(("", path))

    if report:
        print(
            f"json-schema-enforcement: profiles={len(profile_rows)} "
            f"config_schemas={len(config_descriptors)} "
            f"owner_parser_files={len(scanned_files)} "
            f"validators_checked={validators_checked} "
            f"normalizers_checked={normalizers_checked}")
        print(
            f"json-schema-enforcement: profile_version={profiles_version} "
            f"profile_contract={PROFILE_CONTRACT_ID} adr={profile_adr} "
            f"baseline_version={baseline_version}")
        for row in sorted(profile_rows, key=lambda item: (
                str(item["schema"]), str(item["profile"]))):
            allow_empty = ",".join(row["allow_empty"]) or "-"
            lowercase = ",".join(row["lowercase"]) or "-"
            print(
                f"json-schema-enforcement: schema={row['schema']} "
                f"profile={row['profile']} required={row['required']} "
                f"allow_empty={allow_empty} lowercase={lowercase}")
    if errors:
        for message in errors:
            print(message)
        print(f"json-schema-enforcement: {len(errors)} violation(s)")
        return 1
    print(
        f"json-schema-enforcement: ok ({len(profile_rows)} profile(s); "
        f"{len(config_descriptors)} config schema(s); "
        f"{len(scanned_files)} parser source(s); "
        f"{validators_checked} validator(s); "
        f"{normalizers_checked} normalizer(s); "
        f"profile_version={profiles_version}; "
        f"profile_contract={PROFILE_CONTRACT_ID})")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".", help="repository root (default: .)")
    parser.add_argument("--registry", default=None,
                        help="schema catalog path relative to root")
    parser.add_argument("--profiles", default=None,
                        help="profile registry path relative to root")
    parser.add_argument("--probes", default=None,
                        help="coverage probe registry path relative to root")
    parser.add_argument("--baseline", default=None,
                        help="baseline profile registry file "
                             "(default: git show <git-ref>:<profiles>)")
    parser.add_argument("--git-ref", default="HEAD",
                        help="revision holding the accepted profile baseline "
                             "(default: HEAD)")
    parser.add_argument("--report", action="store_true",
                        help="print profile/parser inventory")
    args = parser.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"json-schema-enforcement: root directory not found: {root}", file=sys.stderr)
        return 2
    try:
        return run_check(root, args.registry, args.profiles, args.probes, args.report,
                         args.baseline, args.git_ref)
    except (OSError, UsageError, ValueError) as error:
        print(f"json-schema-enforcement: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
