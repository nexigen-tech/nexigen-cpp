#!/usr/bin/env python3
"""Validate the definitions-support registry (ADR 0051).

`cmake/definitions-support.tsv` is the single declaration of installed
`detail/` exceptions and allowed cross-module `detail/` includes. The strict
five-column TSV is validated against the source tree:

* the first non-empty line is `# header<TAB>com_mode<TAB>owner<TAB>adr<TAB>reason`;
* blank lines and full-line `#` comments are ignored;
* every data row has exactly five tab-separated fields;
* `header` is `nexigen/<owner>/detail/...hpp` under `include/` and exists;
* `com_mode` is `both` or `com_only`;
* `owner` matches the module segment of `header`;
* `adr` is slash-separated `NNNN` tokens naming existing `docs/adr/NNNN-*.md`;
* `reason` is non-empty;
* duplicate headers are rejected.

The loader fails closed: unreadable/missing manifests and invalid rows return
errors and the gate exits non-zero instead of using an empty allowlist.

Usage:
  check_definitions_support.py [--root DIR] [--manifest PATH] [--self-test]
"""

from __future__ import annotations

import argparse
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_MANIFEST = "cmake/definitions-support.tsv"
MANIFEST_HEADER = "# header\tcom_mode\towner\tadr\treason"
COM_MODES = ("both", "com_only")
ADR_TOKEN = re.compile(r"^[0-9]{4}$")
ROW_FIELDS = 5


def _validate_header_path(header: str, owner: str, root: Path) -> list[str]:
    errors: list[str] = []
    if not header:
        return ["header is required"]
    parts = header.split("/")
    if header.startswith("/") or "\\" in header or ".." in parts:
        errors.append(f"header '{header}' must be a relative path without '..'")
        return errors
    if not header.startswith("nexigen/") or not header.endswith(".hpp") \
            or "/detail/" not in header:
        errors.append(f"header '{header}' must match nexigen/<owner>/detail/...hpp")
    else:
        detail_parts = parts
        if len(detail_parts) < 4 or detail_parts[0] != "nexigen" \
                or detail_parts[2] != "detail" \
                or any(not part or part == "." for part in detail_parts):
            errors.append(f"header '{header}' must match nexigen/<owner>/detail/...hpp")
    if len(parts) >= 2 and parts[1] != owner:
        errors.append(f"header '{header}' module '{parts[1]}' does not match owner "
                      f"'{owner}'")
    if not (root / "include" / header).is_file():
        errors.append(f"header file not found: include/{header}")
    return errors


def _validate_adr(adr: str, root: Path) -> list[str]:
    errors: list[str] = []
    if not adr:
        return ["adr is required"]
    for token in adr.split("/"):
        if not ADR_TOKEN.match(token):
            errors.append(f"adr token '{token}' must be four digits (NNNN)")
            continue
        if not list((root / "docs" / "adr").glob(f"{token}-*.md")):
            errors.append(f"adr '{token}' has no docs/adr/{token}-*.md file")
    return errors


def parse_manifest(text: str, root: Path) -> tuple[list[dict[str, str]], list[str]]:
    """Parse and validate manifest text against `root`."""
    rows: list[dict[str, str]] = []
    errors: list[str] = []
    seen: set[str] = set()
    first_content = True
    header_seen = False

    for number, raw in enumerate(text.splitlines(), start=1):
        if raw.strip() == "":
            continue
        if first_content:
            first_content = False
            if raw.strip() != MANIFEST_HEADER:
                errors.append(
                    f"definitions-support:{number}: first non-empty line must be "
                    f"'{MANIFEST_HEADER}'")
                continue
            header_seen = True
            continue
        if raw.startswith("#") or not header_seen:
            continue

        cells = [cell.strip() for cell in raw.split("\t")]
        if len(cells) != ROW_FIELDS:
            errors.append(f"definitions-support:{number}: expected {ROW_FIELDS} "
                          f"tab-separated fields, got {len(cells)}")
            continue
        header, com_mode, owner, adr, reason = cells
        row_errors: list[str] = []
        if not owner:
            row_errors.append("owner is required")
        row_errors.extend(_validate_header_path(header, owner, root))
        if com_mode not in COM_MODES:
            row_errors.append(f"unknown com_mode '{com_mode}' (expected both or com_only)")
        if not adr:
            row_errors.append("adr is required")
        else:
            row_errors.extend(_validate_adr(adr, root))
        if not reason:
            row_errors.append("reason is required")
        if header and header in seen:
            row_errors.append(f"duplicate header '{header}'")
        for message in row_errors:
            errors.append(f"definitions-support:{number}: {message}")
        if not row_errors:
            seen.add(header)
            rows.append({
                "header": header,
                "com_mode": com_mode,
                "owner": owner,
                "adr": adr,
                "reason": reason,
            })

    if first_content:
        errors.append(f"definitions-support: missing manifest header "
                      f"'{MANIFEST_HEADER}'")
    return rows, errors


def _resolve_manifest(root: Path, path: str | Path | None) -> Path:
    if path is None:
        return root / DEFAULT_MANIFEST
    manifest = Path(path)
    if not manifest.is_absolute():
        manifest = root / manifest
    return manifest


def load_manifest(root: str | Path, path: str | Path | None = None
                  ) -> tuple[list[dict[str, str]], list[str]]:
    """Load the registry under `root`, returning (rows, errors) and failing closed."""
    root_path = Path(root)
    manifest = _resolve_manifest(root_path, path)
    try:
        text = manifest.read_text(encoding="utf-8")
    except OSError as error:
        return [], [f"definitions-support: cannot read manifest {manifest}: {error}"]
    return parse_manifest(text, root_path)


def allowed_for_com(rows: list[dict[str, str]], com_enabled: bool) -> set[str]:
    """Headers allowed by the COM mode: `both` always, `com_only` only with COM."""
    allowed: set[str] = set()
    for row in rows:
        if row["com_mode"] == "both" or (com_enabled and row["com_mode"] == "com_only"):
            allowed.add(row["header"])
    return allowed


def _write_fixture(root: Path) -> None:
    for header in (
        "nexigen/app/detail/foo.hpp",
        "nexigen/app/detail/bar.hpp",
        "nexigen/metrics/detail/meter.hpp",
    ):
        path = root / "include" / header
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n", encoding="utf-8")
    adr_dir = root / "docs" / "adr"
    adr_dir.mkdir(parents=True, exist_ok=True)
    (adr_dir / "0010-test.md").write_text("# ADR\n", encoding="utf-8")
    (adr_dir / "0050-meter.md").write_text("# ADR\n", encoding="utf-8")


VALID_SELF_TEST_MANIFEST = (
    "# header\tcom_mode\towner\tadr\treason\n"
    "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo support\n"
    "nexigen/app/detail/bar.hpp\tcom_only\tapp\t0010/0050\tbar support\n"
    "nexigen/metrics/detail/meter.hpp\tboth\tmetrics\t0050\tmeter support\n"
)


def self_test() -> int:
    failures: list[str] = []
    with tempfile.TemporaryDirectory(prefix="nexigen-definitions-support-self-test-") as tmp:
        root = Path(tmp)
        _write_fixture(root)
        rows, errors = load_manifest(root, path=_write(root, VALID_SELF_TEST_MANIFEST))
        if errors:
            failures.append(f"valid manifest rejected: {errors}")
        elif len(rows) != 3:
            failures.append(f"valid manifest loaded {len(rows)} rows, expected 3")
        else:
            if allowed_for_com(rows, False) != {
                    "nexigen/app/detail/foo.hpp", "nexigen/metrics/detail/meter.hpp"}:
                failures.append("COM-free selection did not return only both rows")
            if allowed_for_com(rows, True) != {
                    "nexigen/app/detail/foo.hpp", "nexigen/app/detail/bar.hpp",
                    "nexigen/metrics/detail/meter.hpp"}:
                failures.append("COM selection did not return all rows")

        cases = {
            "missing manifest": None,
            "missing header": "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\n",
            "wrong field count": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\tfoo\n"),
            "duplicate row": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tone\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\ttwo\n"),
            "unknown mode": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tcom\tapp\t0010\tfoo\n"),
            "missing file": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/missing.hpp\tboth\tapp\t0010\tfoo\n"),
            "owner mismatch": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tmetrics\t0010\tfoo\n"),
            "bad adr token": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t10\tfoo\n"),
            "missing adr file": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0099\tfoo\n"),
            "missing reason": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\t\n"),
            "bad header path": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "../include/nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\n"),
            "inline comment": (
                "# header\tcom_mode\towner\tadr\treason\n"
                "nexigen/app/detail/foo.hpp\tboth\tapp\t0010\tfoo\t# comment\n"),
        }
        for name, content in cases.items():
            if content is None:
                rows, errors = load_manifest(root, path=root / "missing.tsv")
            else:
                rows, errors = load_manifest(root, path=_write(root, content))
            if not errors:
                failures.append(f"case '{name}' was accepted")

    if failures:
        for failure in failures:
            print(f"definitions-support self-test: FAILED: {failure}")
        return 1
    print("definitions-support self-test: valid parse, mode selection and rejection "
          "cases checked")
    return 0


def _write(root: Path, text: str) -> Path:
    path = root / "manifest.tsv"
    path.write_text(text, encoding="utf-8")
    return path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--manifest", default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    manifest = _resolve_manifest(root, args.manifest)
    if not manifest.is_file():
        print(f"definitions-support: manifest not found: {manifest}")
        return 2
    try:
        text = manifest.read_text(encoding="utf-8")
    except OSError as error:
        print(f"definitions-support: cannot read manifest {manifest}: {error}")
        return 2
    rows, errors = parse_manifest(text, root)
    if errors:
        for message in errors:
            print(message)
        print(f"definitions-support: {len(errors)} error(s)")
        return 1
    both = sum(1 for row in rows if row["com_mode"] == "both")
    com_only = len(rows) - both
    print(f"definitions-support: ok ({len(rows)} headers: {both} both, "
          f"{com_only} com_only)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
