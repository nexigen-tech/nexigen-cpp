#!/usr/bin/env bash
# Generate the release supply-chain artifacts (change quality-9-5, D11).
#
# Usage:
#   scripts/run-release-artifacts.sh [output-dir]
#
# Produces:
#   <out>/sbom.cdx.json   CycloneDX SBOM from the FetchContent pins
#   <out>/osv.json        osv-scanner report when the tool is installed
#
# The ABI report is produced separately by run-abi-check.sh.
set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/quality}"
mkdir -p "$OUT"

cd "$ROOT" || exit 1
python3 cmake/gen_sbom.py --root "$ROOT" --output "$OUT/sbom.cdx.json" || exit 1

if command -v osv-scanner >/dev/null 2>&1; then
    # osv-scanner exits non-zero when it finds vulnerabilities; keep the report.
    osv-scanner --sbom="$OUT/sbom.cdx.json" --format=json > "$OUT/osv.json" 2>"$OUT/osv.stderr" || true
    if [ ! -s "$OUT/osv.json" ]; then
        echo "supply-chain: osv-scanner produced no JSON report" >&2
        rm -f "$OUT/osv.json"
    fi
else
    echo "supply-chain: osv-scanner not installed; OSV report skipped" >&2
fi

required=()
if [ -f "$OUT/osv.json" ]; then
    required+=(--require-osv)
fi
if [ -f "$OUT/abi-report.txt" ]; then
    required+=(--require-abi)
fi
python3 cmake/check_supply_chain.py --root "$ROOT" \
    --sbom "$OUT/sbom.cdx.json" --osv "$OUT/osv.json" --abi "$OUT/abi-report.txt" \
    "${required[@]}"
