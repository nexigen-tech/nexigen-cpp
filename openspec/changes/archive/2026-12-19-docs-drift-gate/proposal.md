# Proposal

## Why

The `docs-desync-sync` change corrected the active documentation and validated it with a one-off path, link and legacy-token audit, but nothing prevents that drift from returning in later commits. The repository already runs fast whole-tree static gates on every commit and in CI, so the same allowlist and audit rules should become a mechanical gate instead of a manual convention.

## What Changes

- Add `cmake/check_docs_links.py` with a data-driven allowlist (`cmake/docs-drift-allowlist.txt`) and a `--root`/`--self-test` CLI.
- Audit active documentation (`README.md`, `TODO.md`, `GLOSSARY*.md`, active `docs/*.md`, and `docs/agents/*.md`) while excluding historical records (`docs/adr/**`, `openspec/changes/archive/**`, `docs/project-analysis.md`, `docs/code-analysis-2026-11-03.md`, `docs/header-compilation-audit.md`, closed `TODO.md` entries).
- Check local Markdown link targets relative to the document, backticked source/header/script/CMake/doc paths, and forbidden legacy tokens from the documentation-sync name mapping, with allowlist entries for runtime-generated artifacts, external dependencies, historical files and canonical/legacy manifest keys.
- Wire the gate into `scripts/run-quality-gates.sh` and CTest (`nexigen_docs_links_gate`/`nexigen_docs_links_gate_selftest`), with fixture tests in `tests/quality/docs_drift_gate_test.py`.
- Update the quality-gate documentation, static-depth descriptions, traceability binding and generated architecture facts affected by the new capability.

## Capabilities

### New Capabilities

- `quality/docs-drift`: the mechanical active-documentation drift gate: audited scope, link/path/forbidden-token checks, data allowlist, deterministic diagnostics, and fixture/static-gate wiring.

### Modified Capabilities

None.

## Impact

- New files: `cmake/check_docs_links.py`, `cmake/docs-drift-allowlist.txt`, `tests/quality/docs_drift_gate_test.py`.
- Modified files: `scripts/run-quality-gates.sh`, `tests/CMakeLists.txt`, `docs/agents/quality-gates.md`, `quality/traceability.tsv`, and the static-depth gate descriptions/generated facts in the architecture and overview documents.
- Runtime/latency/memory impact: none. No production C++, public header, target, link edge, runtime path or heap allocation changes; the new Python check runs only in developer/CI static gates.
