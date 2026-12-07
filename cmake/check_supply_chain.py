#!/usr/bin/env python3
"""Validate the release supply chain: SBOM pins, OSV findings and the ABI report.

The SBOM must list every pinned vendored dependency with a concrete version
(a tag or a commit), no duplicate references and no `unknown` version. The OSV
report must contain no high or critical vulnerability. The ABI report must not
name a removed symbol. Missing OSV/ABI reports are reported as `SKIP` unless
`--require-osv` / `--require-abi` is set.

Usage:
  check_supply_chain.py [--sbom PATH] [--osv PATH] [--abi PATH]
                        [--require-osv] [--require-abi] [--self-test]
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import tempfile
from pathlib import Path

DEFAULT_SBOM = "quality/sbom.cdx.json"
DEFAULT_OSV = "quality/osv.json"
DEFAULT_ABI = "quality/abi-report.txt"
REQUIRED = (
    "nlohmann/json",
    "eclipse-iceoryx/iceoryx2",
    "ocornut/imgui",
    "glfw/glfw",
    "epezent/implot",
    "foxglove/mcap",
)
HIGH = {"high", "critical"}
ABI_BREAK = re.compile(r"\b(removed|ABI break|incompatible)\b", re.IGNORECASE)


def validate_sbom(text: str) -> list[str]:
    errors: list[str] = []
    try:
        document = json.loads(text)
    except json.JSONDecodeError as error:
        return [f"supply-chain: SBOM is not JSON: {error}"]
    if document.get("bomFormat") != "CycloneDX":
        errors.append("supply-chain: SBOM is not CycloneDX")
    components = document.get("components", [])
    by_name = {component.get("name"): component for component in components}
    refs = [component.get("bom-ref") for component in components]
    if len(refs) != len(set(refs)):
        errors.append("supply-chain: duplicate bom-ref")
    for name in REQUIRED:
        component = by_name.get(name)
        if component is None:
            errors.append(f"supply-chain: SBOM is missing vendored dependency {name}")
            continue
        version = component.get("version", "")
        if not version or version == "unknown":
            errors.append(f"supply-chain: {name} has no pinned version")
        if not component.get("hashes") and not component.get("externalReferences"):
            errors.append(f"supply-chain: {name} has neither a hash nor a reference")
    return errors


def cvss_high(score: float) -> bool:
    return score >= 7.0


def validate_osv(text: str) -> list[str]:
    errors: list[str] = []
    try:
        document = json.loads(text)
    except json.JSONDecodeError as error:
        return [f"supply-chain: OSV report is not JSON: {error}"]
    for result in document.get("results", []):
        for package in result.get("packages", []):
            name = package.get("package", {}).get("name", "?")
            for vulnerability in package.get("vulnerabilities", []):
                severity = str(vulnerability.get("database_specific", {}).get("severity", "")).lower()
                high = severity in HIGH
                for entry in vulnerability.get("severity", []):
                    try:
                        if cvss_high(float(entry.get("score", 0))):
                            high = True
                    except (TypeError, ValueError):
                        pass
                if high:
                    errors.append(f"supply-chain: high-severity {vulnerability.get('id', '?')} "
                                  f"in {name}")
    return errors


def validate_abi(text: str) -> list[str]:
    return [f"supply-chain: ABI report: {line.strip()}"
            for line in text.splitlines() if ABI_BREAK.search(line)]


def run(sbom: Path, osv: Path, abi: Path, require_osv: bool, require_abi: bool) -> int:
    errors: list[str] = []
    try:
        errors.extend(validate_sbom(sbom.read_text(encoding="utf-8")))
    except OSError as error:
        print(f"supply-chain: cannot read {sbom}: {error}", file=sys.stderr)
        return 2
    status: dict[str, str] = {"sbom": "FAIL" if errors else "PASS"}
    if osv.is_file():
        osv_errors = validate_osv(osv.read_text(encoding="utf-8"))
        errors.extend(osv_errors)
        status["osv"] = "FAIL" if osv_errors else "PASS"
    else:
        status["osv"] = "SKIP"
        if require_osv:
            errors.append(f"supply-chain: OSV report is required but missing: {osv}")
    if abi.is_file():
        abi_errors = validate_abi(abi.read_text(encoding="utf-8"))
        errors.extend(abi_errors)
        status["abi"] = "FAIL" if abi_errors else "PASS"
    else:
        status["abi"] = "SKIP"
        if require_abi:
            errors.append(f"supply-chain: ABI report is required but missing: {abi}")
    if errors:
        for message in errors:
            print(message)
        print(f"supply-chain: {len(errors)} violation(s)")
        return 1
    print("supply-chain: " + ", ".join(f"{key}={value}" for key, value in status.items()))
    return 0


def self_test() -> int:
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        sbom = root / "sbom.json"
        osv = root / "osv.json"
        abi = root / "abi.txt"
        components = [
            {"name": name, "version": "1.0", "bom-ref": name,
             "externalReferences": [{"type": "distribution", "url": "https://example"}]}
            for name in REQUIRED
        ]
        sbom.write_text(json.dumps({"bomFormat": "CycloneDX", "components": components}),
                        encoding="utf-8")
        if run(sbom, osv, abi, False, False) != 0:
            print("self-test FAILED: a valid SBOM with missing reports failed")
            return 1
        osv.write_text(json.dumps({"results": [{"packages": [{
            "package": {"name": "nlohmann/json"},
            "vulnerabilities": [{"id": "OSV-1",
                                 "database_specific": {"severity": "HIGH"}}]}]}]}),
            encoding="utf-8")
        if run(sbom, osv, abi, True, False) != 1:
            print("self-test FAILED: a planted high-severity finding passed")
            return 1
        osv.write_text(json.dumps({"results": []}), encoding="utf-8")
        abi.write_text("removed symbol: nexigen::core::thing\n", encoding="utf-8")
        if run(sbom, osv, abi, True, True) != 1:
            print("self-test FAILED: a removed symbol passed")
            return 1
        abi.write_text("no ABI changes\n", encoding="utf-8")
        if run(sbom, osv, abi, True, True) != 0:
            print("self-test FAILED: a clean supply chain was rejected")
            return 1
        print("supply-chain self-test: SBOM, planted OSV finding and removed symbol checked")
        return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".")
    parser.add_argument("--sbom", default=DEFAULT_SBOM)
    parser.add_argument("--osv", default=DEFAULT_OSV)
    parser.add_argument("--abi", default=DEFAULT_ABI)
    parser.add_argument("--require-osv", action="store_true")
    parser.add_argument("--require-abi", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    root = Path(args.root).resolve()
    paths = []
    for value in (args.sbom, args.osv, args.abi):
        path = Path(value)
        paths.append(path if path.is_absolute() else root / path)
    return run(*paths, args.require_osv, args.require_abi)


if __name__ == "__main__":
    sys.exit(main())
