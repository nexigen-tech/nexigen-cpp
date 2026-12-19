# Proposal

## Why

The previous close-out hardening made `expected-facts.tsv` presence/schema
mandatory in the normal static gate and made `amendment.md` references exact,
but two soft spots remain:

1. **Active `before` values are not compared in the normal gate.**
   `check_active_changes()` parses an active change's `expected-facts.tsv` but
   does not compare its `before` column against `collect_facts()`. A stale or
   wrong `before` baseline passes `scripts/run-quality-gates.sh`/pre-commit and
   is only caught by the manual close-out command `--check-change-facts`. Since
   `before` is the close-out baseline (the tree state before archive), the
   normal gate can verify it without ambiguities.
2. **Amendment fact matching is still substring-like.** `validate_amendment()`
   only requires each mismatched fact name and its actual number to appear
   somewhere in the file, so prose that mentions both — or an unrelated number
   elsewhere — satisfies the requirement. A structured start-of-line fact entry
   (`<fact>: <actual>` or `<fact> = <actual>`, optional list marker / markdown
   emphasis) makes the contract explicit and machine-checkable while remaining
   backward-compatible with the existing archived amendment line
   `- requirements: **1519**`.

## What Changes

- **Verify active `before` in the normal architecture-docs gate.**
  - `check_active_changes(root, facts)` compares each active change's parsed
    `before` values against computed facts and reports deterministic per-fact
    errors `openspec/changes/<slug>/expected-facts.tsv: <fact>: expected before
    <N>, actual <M>`; missing/malformed file errors stay as they are.
  - `run()` passes its already-computed `facts` dict; `--write` still refuses to
    rewrite fact regions when active-change errors exist. `--show-facts`,
    `--self-test` and `--check-change-facts` modes keep their contracts.
- **Require structured fact entries in `amendment.md`.**
  - Replace the independent "fact name appears" + "actual value appears"
    checks with a line-oriented structured entry check: for each mismatched
    fact, `amendment.md` must contain a line starting (after optional `-`/`*`
    bullet and optional backtick/bold markdown) with the fact name followed by
    `:` or `=` and the actual numeric value (optionally wrapped in backticks or
    markdown bold); prose-only mentions do not count. The error message names
    the missing structured fact entry and its key/value.
  - Keep `Date:`/`Status:`, exact `amendment.md` reference token, overlap
    rejection and file-empty checks unchanged.
- **Tests and docs.**
  - Extend `--self-test`, `tests/quality/architecture_docs_gate_test.py` and
    `tests/quality/architecture_facts_integration_test.py` for active `before`
    mismatch (normal gate and `--write` refusal) and structured vs prose-only
    amendment entries; update fixtures that used the old free-form
    `requirements actual N` sentence.
  - Update `docs/agents/quality-gates.md` Archive facts verification (normal
    gate now checks active `before` equality; structured amendment entry
    syntax), `quality/traceability.tsv` note, `CHANGELOG.md`, and the five
    generated facts regions after archive.
  - Add this change's own `expected-facts.tsv`, verify active before-match and
    archived after-match through `--check-change-facts`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/architecture-facts`: normal gate verifies active `before` equals
  computed facts; archived amendment fact entries must be structured
  start-of-line `<fact>: <actual>` / `<fact> = <actual>` entries rather than
  free prose mentions.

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
  changes; the Python gate stays read-only and stdlib-only.
- **Expected facts after archive:** capabilities 198, requirements 1522, ADRs
  56, modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249,
  `cli_tools` 20 unchanged; `scenarios 4337 → 4339` (+2), `archived_changes
  334 → 335`.
- **Verification:** `openspec validate harden-closeout-checks --strict`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `--self-test`, `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`,
  `python3 cmake/check_docs_links.py --root .`, `scripts/run-quality-gates.sh`,
  `--check-change-facts` active before/archived after, and `--write` refusal
  checks.
