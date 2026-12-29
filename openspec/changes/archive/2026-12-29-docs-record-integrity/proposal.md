# Proposal

## Why

After the `retire-nexigen-hub` closeout the architecture documentation criterion
is strong but has concrete record-integrity defects left:

- the archived
  `openspec/changes/archive/2026-12-29-retire-nexigen-hub/expected-facts.tsv`
  has its `before` column rewritten to post-change values
  (`18/534/480/54/274/22/247/1903/5840/132/423` instead of the true baseline
  `19/548/494/54/283/23/250/1942/5956/131/423`), so the archived record no
  longer shows the removal delta;
- `quality/archive-fact-corrections.tsv` grew by 184 rows for one change
  (92 `retire-nexigen-hub-preflight` rows followed by 92 final
  `retire-nexigen-hub` rows); the preflight rows have a `successor` that names
  no active or archived change and are superseded;
- active quality prose and registries still hold pre-ADR-0133 numbers:
  `TODO.md` reports `9 из 10` test-cycle scopes `OVER` with wall sum `1652 s`
  (actual post-hub: 5/10 and `1213 s`), and `quality/traceability-risk.tsv` /
  `quality/traceability.tsv` reasons still call `494` public / `548` total
  headers current (actual `480` / `534`).

These are documentation/specification/ADR accuracy issues, not runtime
architecture changes. Fixing them removes the residual documentation debt
without touching any production code, public API, schema, budget or floor.

## What Changes

- **Restore the archived baseline for `retire-nexigen-hub`.**
  - Restore `expected-facts.tsv` `before` values in
    `openspec/changes/archive/2026-12-29-retire-nexigen-hub/` to the original
    pre-change baseline (`modules 19`, `headers_total 548`, `headers_public 494`,
    `headers_detail 54`, `source_cpp 283`, `cli_tools 23`, `capabilities 250`,
    `requirements 1942`, `scenarios 5956`, `adrs 131`, `archived_changes 423`);
    keep the actual post-archive `after` values
    (`18/534/480/54/274/22/247/1903/5840/132/424`).
  - Record the one-time ADR-backed repair in ADR 0134 and add an explicit guard
    test; all other archived files stay byte-identical.
- **Clean and harden the archive-fact corrections ledger.**
  - Remove the 92 superseded `retire-nexigen-hub-preflight` rows from
    `quality/archive-fact-corrections.tsv` (894 data rows → **802**), retaining
    the 92 final `retire-nexigen-hub` rows and all earlier history.
  - Validate in `cmake/archive_fact_corrections.py` that every ledger row's
    `successor` resolves to an active change directory under
    `openspec/changes/<slug>` or an archived change name (exact or
    `-<successor>` suffix); reject unknown/preflight successors in parser and
    fixture tests while keeping exact-duplicate rejection and latest-row
    precedence. `cmake/record_archive_fact_corrections.py` keeps the same
    successor rule at write time.
- **Synchronize active quality prose and risk notes to post-hub truth.**
  - Update `TODO.md` residual-risk wording to the current test-cycle evidence
    (5/10 scopes `OVER`, matrix wall sum `1213 s`, current over-budget scopes),
    keep the 48-header header-cost note, and include ADR 0133 in the residual
    section context.
  - Update `quality/traceability-risk.tsv` reasons for
    `quality/public-surface-compression`,
    `quality/public-surface-retirement` and
    `quality/public-surface-exception-closure` from current `494/548` to
    `480/534`, and update the `quality/public-surface` note in
    `quality/traceability.tsv` from `at-most-494` to `at-most-480`.
  - Update `docs/agents/quality-gates.md` archive-facts/ledger prose (successor
    resolution, 802 rows, retired baseline repair) and the ADR 0134/README/
    architecture-rules/CHANGELOG/config entries.
- **Add capability, ADR and tests.**
  - Add `quality/documentation-integrity` (5 requirements / 20 scenarios) and
    `tests/quality/documentation_integrity_test.py` (≤500 lines, 20
    `@scenario` annotations, both Python CTest branches), covering restored
    baseline facts, ledger cleanup/successor validation, active prose/risk/TODO
    truth, ADR/spec/docs updates and final verification.
  - Add ADR `0134-documentation-record-integrity.md` (Accepted, 2026-12-29)
    recording the baseline repair, preflight row cleanup, successor-resolution
    rule, active-prose synchronization, alternatives and verification; update
    `docs/adr/README.md`, `AGENTS.md`, `openspec/config.yaml` and
    `CHANGELOG.md`.
  - Update `quality/tooling-closeout-efficiency` spec delta for successor
    resolution and ledger cleanup; update active tests/fixtures for the 802-row
    ledger and new capability facts. After archive: facts update only
    capabilities `247 → 248`, requirements `1903 → 1908`, scenarios
    `5840 → 5860`, ADRs `132 → 133`, archived changes `424 → 425`; all
    structural facts stay 18 modules / 534 headers (480 public + 54 detail) /
    274 `source_cpp` / 22 CLI.

## Capabilities

### New Capabilities

- `quality/documentation-integrity`: restored archived expected-facts baseline,
  ledger successor-resolution and preflight cleanup, active quality prose/risk
  registry truth, ADR/spec synchronization and documentation verification
  (5 requirements / 20 scenarios).

### Modified Capabilities

- `quality/tooling-closeout-efficiency`: archived-fact ledger rows require a
  successor that resolves to an active or archived change; superseded
  unresolvable preflight snapshots are removed and rejected, while append-only
  history, exact-duplicate rejection and latest-row precedence stay enforced.

## Impact

- **Performance/latency/memory:** none — no production C++ header, source
  unit, target, runtime library, COM service, observer, schema or binary
  changes; zero latency impact (0 ns), zero hot-path allocation and zero
  memory-layout changes.
- **Documentation/records:** repairs one archived `expected-facts.tsv` baseline
  and removes 92 superseded ledger rows (894 → 802); synchronizes TODO, risk
  notes and traceability notes with post-hub values; adds ADR 0134 and the
  documentation-integrity capability/test. Active docs and historical records
  stay otherwise frozen.
- **Tooling/tests:** extends `cmake/archive_fact_corrections.py` successor
  validation and updates its tests plus existing quality tests expecting the
  old ledger row count/content; adds one Python CTest per configuration branch;
  no production build/config/API/schema/contract/budget/floor change.
- **Facts/specs:** new capability adds 1 capability / 5 requirements / 20
  scenarios / 1 ADR / 1 archived change (247→248, 1903→1908, 5840→5860,
  132→133, 424→425); modules 18, headers 534 (480 public + 54 detail),
  `source_cpp` 274, CLI 22, build budgets/ratchets/risk floor values otherwise
  unchanged (risk row count 247→248 with the standard-tier capability).
- **Gates:** `openspec validate docs-record-integrity --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  architecture-docs/archive-fact/ratchet/traceability/docs/summary gates,
  targeted Python quality tests and the sequential `-j 64` matrix/coverage
  verification remain the acceptance bar.
