# Proposal

## Why

`cmake/check_docs_links.py` currently scans `docs/articles/*.md` with a
non-recursive glob and does not scan `docs/safety/` at all. The repository has
two active Markdown files outside that coverage:

- `docs/articles/hw/can.md` — nested article; not scanned because
  `articles.glob("*.md")` only covers the top level;
- `docs/safety/traceability.md` — safety matrix documentation; only its table
  structure is checked by `cmake/check_safety_traceability.py`, not its
  Markdown links, backticked paths or forbidden legacy tokens.

Both files currently produce zero findings under the gate's rules (manual full
scan of both with the current parser/allowlist). The gap is therefore a
coverage hole, not a latent content break: future drift in either file would go
undetected. The fix is small and keeps the gate's rules unchanged.

## What Changes

- **Make article scanning recursive and include safety docs.**
  - `active_documents()` uses `rglob("*.md")` for `docs/articles/` (covers
    `docs/articles/hw/can.md` and future nested articles) and adds
    `docs/safety/**/*.md` (covers `docs/safety/traceability.md` and future safety
    Markdown); `docs/safety/rs-safety-r24-11.tsv` remains a data file owned by
    the safety gate, not Markdown.
  - Do not recurse the whole `docs/` tree: `docs/specs` is a symlink to
    `../openspec/specs` and whole-tree recursion would duplicate/cycle spec
    scanning; continue explicit subtree selection (`docs/*.md`, `docs/agents`,
    `docs/articles/**`, `docs/safety/**`) plus `openspec/specs/**`.
  - Update the module docstring and `docs/agents/quality-gates.md` scope text
    (`docs/articles/**/*.md`, `docs/safety/**/*.md`).
- **Extend regression tests.**
  - `cmake/check_docs_links.py --self-test`: clean fixture includes a nested
    article and a safety document; add failure cases for broken link, missing
    backticked path and legacy token in both scopes.
  - `tests/quality/docs_drift_gate_test.py`: add nested article and safety
    baseline files and dedicated tests for link/path/token failures, clean pass
    and read-only behavior; keep existing 32 tests green.
- **Update the docs-drift spec and traceability.** Modify the `quality/docs-drift`
  requirement "Active prose documentation is checked for link and path drift"
  to name `docs/articles/**/*.md` and `docs/safety/**/*.md`, adding one scenario
  for nested article/safety scope; update the `quality/docs-drift` traceability
  note in `quality/traceability.tsv`.
- **Record expected facts and close out through the new helper.** Add
  `expected-facts.tsv` for this change (`scenarios 4332 → 4333`,
  `archived_changes 332 → 333`, all other facts unchanged), run
  `--check-change-facts` before and after archive, refresh the five facts
  regions with `--write`, and record the change in `CHANGELOG.md`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/docs-drift`: active prose scope covers `docs/articles/**/*.md`
  recursively and `docs/safety/**/*.md`; the existing link/path/token checks
  apply unchanged.

## Impact

- **Files:** `cmake/check_docs_links.py`,
  `tests/quality/docs_drift_gate_test.py`, `docs/agents/quality-gates.md`,
  `quality/traceability.tsv`, `CHANGELOG.md`, the new change's
  `expected-facts.tsv` and `specs/quality/docs-drift/spec.md` delta, and the
  five generated facts regions after archive.
- **Runtime / latency / memory:** none. No C++ source, public header, CMake
  target, threshold, coverage floor or `.doc` binary changes; the gate remains
  stdlib-only and read-only.
- **Expected facts after archive:** `scenarios 4332 → 4333`,
  `archived_changes 332 → 333`; capabilities 198, requirements 1521, ADRs 56,
  modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249 and
  `cli_tools` 20 unchanged. Active-document count becomes **277** (was 275:
  + `docs/articles/hw/can.md` and `docs/safety/traceability.md`).
- **Verification:** `openspec validate docs-drift-recursive-safety --strict`,
  `python3 cmake/check_docs_links.py --root .` (expect 277 active documents),
  `--self-test`, `python3 tests/quality/docs_drift_gate_test.py`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `scripts/run-quality-gates.sh`, and `--check-change-facts` active/archived
  for this change.
