# Proposal

## Why

`--check-change-facts` made close-out facts verification mechanical, but two
gaps remain:

1. **Presence/schema is still opt-in.** The static ladder (`scripts/run-quality-gates.sh`,
   git hooks, CTest, `scripts/validate.sh`) runs
   `python3 cmake/check_architecture_docs.py --root .` but never checks active
   change directories for `expected-facts.tsv`. An active change can omit the
   file (or carry a malformed one) until someone manually invokes
   `--check-change-facts`. `docs/agents/quality-gates.md` says every active
   change MUST carry it, but nothing enforces it.
2. **Amendment reference matching is a substring.** `validate_amendment()` uses
   `"amendment.md" in text`, so `old-amendment.md` or `amendment.md.bak`
   falsely satisfies the reference requirement.

## What Changes

- **Enforce active-change `expected-facts.tsv` in the normal architecture-docs
  check.**
  - Add `check_active_changes(root)` in `cmake/check_architecture_docs.py`:
    iterate immediate subdirectories of `openspec/changes/` (excluding
    `archive`), require `expected-facts.tsv`, and parse it with the existing
    strict schema (`# fact<TAB>before<TAB>after`, all 11 canonical facts);
    missing/malformed files produce errors with the full change-relative path
    (`openspec/changes/<slug>/expected-facts.tsv:<line>: ...`).
  - Wire it into `run()` (the normal check/`--write` path used by
    `scripts/run-quality-gates.sh`, `.githooks/*`, CTest
    `nexigen_architecture_docs_gate` and `scripts/validate.sh`). Archived
    changes without `expected-facts.tsv` remain accepted; `--show-facts`,
    `--self-test` and `--check-change-facts` modes keep their current behavior.
  - This makes pre-commit/pre-push/CI fail when an active change omits or breaks
    the close-out facts record; no new script/CTest name is needed.
- **Require an exact `amendment.md` filename/path reference in
  `validate_amendment()`.** Replace the substring test with a token regex that
  matches `amendment.md` (optionally prefixed by path components such as
  `./amendment.md` or `dir/amendment.md`) and rejects longer names like
  `old-amendment.md` or `amendment.md.bak`. Update the self-test/fixture tests
  and the regular-expression contract in `docs/agents/quality-gates.md`.
- **Tests and docs.**
  - Extend `cmake/check_architecture_docs.py --self-test`,
    `tests/quality/architecture_docs_gate_test.py` (active change missing/
    malformed expected-facts fails normal gate; valid active + legacy archive
    passes; exact vs substring amendment references) and
    `tests/quality/architecture_facts_integration_test.py` (shared static
    runner fails on an active change directory without `expected-facts.tsv`).
  - Update `docs/agents/quality-gates.md` (`Archive facts verification`:
    normal check enforces active `expected-facts.tsv`; fast ladder doesn't run
    phase comparison; exact amendment reference rule), `quality/traceability.tsv`
    note for `quality/architecture-facts`, and `CHANGELOG.md`.
  - Add this change's own `expected-facts.tsv` and verify it with active and
    archived `--check-change-facts` runs.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/architecture-facts`: normal gate enforces a valid
  `expected-facts.tsv` for every active change directory; archived legacy
  changes remain accepted; amendment references must be exact `amendment.md`
  filename/path tokens, not substrings.

## Impact

- **Files:** `cmake/check_architecture_docs.py`,
  `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/architecture_facts_integration_test.py`,
  `docs/agents/quality-gates.md`, `quality/traceability.tsv`, `CHANGELOG.md`,
  this change's `expected-facts.tsv` and
  `specs/quality/architecture-facts/spec.md` delta, and the five generated
  facts regions after archive.
- **Runtime / latency / memory:** none. No C++ source, public header, CMake
  target, threshold, coverage floor, `.doc` binary or production behavior
  changes; the Python check stays read-only and stdlib-only.
- **Expected facts after archive:** capabilities 198, ADRs 56, modules 19,
  headers 620 (567 public + 53 detail), `source_cpp` 249, `cli_tools` 20
  unchanged; requirements `1521 → 1522` (+1), scenarios `4333 → 4337` (+4),
  archived changes `333 → 334`.
- **Verification:** `openspec validate enforce-change-closure --strict`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `--self-test`, `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, and `--check-change-facts` active before /
  archived after this change.
