# Design

## Context

Baseline is clean `HEAD b976b2e` (2026-12-21): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 525 requirements, 4 351 scenarios, 69 ADRs, 353 archived changes; no active
changes. All 22 archived changes carrying `expected-facts.tsv` currently pass
`--check-change-facts` (21 via append-only amendments). `quality/architecture-facts`
currently has 8 requirements and 31 scenarios.

Current code shape in `cmake/check_architecture_docs.py`:

- `check_active_changes(root, facts)` scans active `openspec/changes/<slug>`,
  requires a valid `expected-facts.tsv` whose `before` equals computed facts;
- `parse_expected_facts(text, source)` parses the canonical TSV strictly;
- `validate_amendment(change_dir, mismatched)` implements the amendment rules;
- `check_change_facts(root, table, change_dir)` is the selected-change
  read-only comparator used by `--check-change-facts <dir>`;
- `run(root, table, docs, write)` checks active changes, then documents/facts
  regions, and refuses `--write` when active errors exist.

The missing piece is archived-change validation in `run()`: archives are only
checked when someone explicitly invokes `--check-change-facts <dir>`. The
normal shared runner (`scripts/run-quality-gates.sh`), hooks, CTest gate and
`scripts/validate.sh` all call `run()`.

## Goals / Non-Goals

**Goals:**

- Make archived `expected-facts.tsv` drift fail automatically in the normal
  static gate, with the same amendment acceptance rules as `--check-change-facts`.
- Preserve legacy archives without `expected-facts.tsv` (accepted, not an
  error) and keep `--check-change-facts <dir>` behavior byte-compatible.
- Keep `--write` fail-closed for both active and archived change errors.
- Cover the new behavior in self-test, unit/scenario tests and integration
  tests (shared runner + CTest) and document it in the spec delta, ADR 0071
  and quality-gates docs.

**Non-Goals:**

- No change to fact keys, `expected-facts.tsv` grammar, amendment grammar,
  canonical fact collection, docs region format, or `--check-change-facts`
  exit/message contracts.
- No automatic rewriting of amendments or expected-facts; no new CLI flag
  required.
- No change to thresholds, coverage/compile/test-cycle budgets, production
  code, headers, `src/`, `tools/`, CMake targets or dependencies.

## Decisions

### D1. `check_archived_changes(root, facts)` in the default gate

Add a deterministic scanner over directories directly under
`openspec/changes/archive/`:

1. Skip non-directories and archives without `expected-facts.tsv` (legacy
   acceptance preserved).
2. Parse each present `expected-facts.tsv` with `parse_expected_facts` using
   the archive-relative source path
   (`openspec/changes/archive/<date>-<slug>/expected-facts.tsv`). Parser
   errors are returned unchanged (they already name path, row and key) and
   fail closed.
3. Compute `after` mismatches against `facts` for all canonical keys.
4. If no mismatch, the archive passes.
5. If mismatches exist, call `validate_amendment(change_dir, [(key, actual)])`.
   With no amendment errors, the archive passes as amended. Otherwise return
   deterministic errors naming the archive path, each mismatched fact
   (`expected after <want>, actual <actual>`) and each amendment error
   (`amendment.md: <reason>`), matching the existing helper's vocabulary.

Call the scanner in `run()` alongside `check_active_changes`:

- In check mode, append both error lists to the gate's `errors` and fail with
  the existing `architecture-docs: N mismatch(es)` summary (non-zero exit 1).
- In write mode, refuse to rewrite any facts region when either active or
  archived change errors exist; print all change errors and
  `architecture-facts: N mismatch(es)` before returning 1.
- On success, keep the existing `architecture-docs: ok (...)` summary format
  so existing consumers/tests are unaffected; no new success line is required.
- `--check-change-facts <dir>` remains the selected-change read-only
  comparator; its code path is not merged into the scanner so its exact
  exit-2/exit-1/summary behavior stays unchanged.

### D2. Amendment acceptance is reused, not duplicated

`validate_amendment` remains the single authority for `Date:`, `Status:`,
structured `<fact>: <actual>` lines and exact `amendment.md` reference
checks. The archived scanner delegates every mismatch decision to it, so the
normal gate and `--check-change-facts` cannot drift apart. `Date:` and
`Status:` checks, structured-line matching (including underscores/spaces,
bullets, bold/backticks, `:`/`=`) and exact reference token behavior stay
unchanged.

### D3. Static-gate integration and docs

Because `scripts/run-quality-gates.sh` already runs
`python3 cmake/check_architecture_docs.py` (and hooks, CTest
`nexigen_architecture_docs_gate` and `scripts/validate.sh` call the same
default `run()`), no new runner step is needed; only the header comment of
`scripts/run-quality-gates.sh` is updated to say active/archived change facts
are checked. Update `docs/agents/quality-gates.md`:

- Architecture documentation parity: note archived `expected-facts.tsv`
  validation in the default gate.
- Archive facts verification: normal architecture-docs check now enforces
  active `before` AND archived `after`/amendment records; legacy archives
  without `expected-facts.tsv` remain accepted; `--check-change-facts <dir>`
  stays the read-only selected-change comparator; `--write` refuses while
  active or archived drift exists.
- Item 7 (Successor archive check): remove the claim that the fast ladder
  deliberately does not invoke archived checks; state that successor
  amendments must be added in the same commit and are now caught by the
  normal static gate (hooks/CI/CTest/validate) before commit/push.

### D4. Tests and self-test

- `cmake/check_architecture_docs.py --self-test`: add direct scenarios for
  `check_archived_changes` on the synthetic tree: legacy archive accepted;
  matching `after` accepted; stale archive without amendment rejected with
  path/fact/amendment reason; valid amendment accepted; malformed archived
  `expected-facts.tsv` rejected naming path/row.
- `tests/quality/architecture_docs_gate_test.py`: add `run_gate()` scenarios:
  stale archived change without amendment fails (path, expected/actual,
  amendment reason); valid archived amendment passes; malformed archived
  expected-facts fails; `--write` refuses and leaves documents unchanged while
  an archived change is stale; existing legacy-archive acceptance test stays.
- `tests/quality/architecture_facts_integration_test.py`: add an entrypoint
  scenario on a temporary copy of the tree: a stale archived change makes
  `scripts/run-quality-gates.sh` and the CTest gate command fail on the same
  archive path/fact; adding a valid amendment/reference makes them pass.
- Keep `check_architecture_docs.py --self-test` output style and all existing
  rank/facts/metadata/edge/active-change scenarios green.

### D5. Spec delta and ADR

Add `openspec/changes/enforce-archived-facts/specs/quality/architecture-facts/spec.md`
with `## ADDED Requirements`:

- `Requirement: Archived changes with expected-facts are verified in static gates`
  and five scenarios:
  1. `Stale archived change without amendment fails the static gate`
  2. `Valid amendment passes the static gate`
  3. `Legacy archive without expected-facts remains accepted`
  4. `Malformed archived expected-facts fails closed`
  5. `Write mode refuses while archived facts drift`

Existing requirements/scenarios are unchanged. Add
`docs/adr/0071-archive-facts-static-gate.md` (Accepted, 2026-12-21) recording
the 21-archive incident, the decision to enforce archives in the default gate,
reused amendment validation, rejected alternatives (keep disciplinary rule,
CI-only step, checking legacy archives without expected-facts, auto-writing
amendments) and consequences. Update `quality/traceability.tsv`
`quality/architecture-facts` note/tests and `CHANGELOG.md`.

## Verification

- `openspec validate enforce-archived-facts --strict`;
  `openspec validate --archived --strict` (353 passed / 0 failed before
  archive).
- `python3 cmake/check_architecture_docs.py --self-test`.
- `python3 tests/quality/architecture_docs_gate_test.py`.
- `python3 tests/quality/architecture_facts_integration_test.py`.
- `python3 cmake/check_architecture_docs.py --root .` and
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts`
  on every archived change with `expected-facts.tsv` (22 archives, 0
  failures).
- `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci`, affected
  suites, canonical coverage tiers sequentially with `-j 64`, and full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- Archive: `graphify update .`, archive the change, run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements **1525 → 1526**, scenarios
  **4351 → 4356**, ADRs **69 → 70**, archived changes **353 → 354**. Run
  `--check-change-facts` on the archived change and affected predecessor
  archives per quality-gates item 7; add append-only amendments in the same
  commit if their after-values moved (expected: the new archive raises
  `requirements`, `scenarios`, `adrs`, `archived_changes` for prior archives
  with `expected-facts.tsv`; the normal gate will fail until those amendments
  are present).
