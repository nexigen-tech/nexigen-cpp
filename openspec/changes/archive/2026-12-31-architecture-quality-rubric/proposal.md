# Proposal

## Why

Recent architecture-quality reviews mixed enforced gate health with the
warning-only wall-time budgets in `quality/test-cycle-budget.tsv`: ADR 0139 and
ADR 0140 had all enforced gates and matrix cells green, yet the
"Engineering gates & evidence" score was lowered solely because report-only
budget scopes were `OVER`. ADR 0068/0138 explicitly define those budgets as
planning references that never gate a cell, tier, release bar or static gate.
The evaluation rubric itself is not documented in the repository, so this
methodological error can recur and distort architecture decisions. Fix the
rubric now, before a larger test-runtime optimization change, with a tiny
docs-only correction that changes no code or gate.

## What Changes

- Add a concise **Architecture quality evaluation** section to
  `docs/agents/quality-gates.md` documenting:
  - the 14 architecture-quality criteria, the 0–10 scale with thousandths
    precision, before/after/delta reporting and arithmetic-average calculation;
  - the evidence anchors for each criterion and the rule that improvements are
    capped at `10.000`;
  - the separation between the scored **Engineering gates & evidence**
    criterion (enforced static/coverage gates, release-bar, full matrix PASS,
    coverage tiers, traceability/spec/facts and reproducible current evidence)
    and the separate **non-scoring diagnostic** for report-only test-cycle
    budget drift (`report_test_cycle.py` vs `quality/test-cycle-budget.tsv`);
  - that a report-only `OVER` warning must never lower the Engineering gates
    score or the architecture average; wall-time drift is reported alongside
    the score and handled by separate optimization/triage work.
- Add a short correction note that prior reviews which penalized report-only
  budgets are invalid under this rubric; the corrected Engineering gates score
  for ADR 0139/0140 is `10.000` and the 14-criterion average is `10.0000`.
- **No code, test, script, gate, schema, configuration, budget, spec or ADR
  changes.** Existing ADR 0068/0138 and the report-only helper remain the
  authorities for budget semantics.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this change has `.openspec.yaml` `skip_specs: true`. It is a docs-only
correction of the review methodology, not a change to product, test or gate
behavior, so no specification delta is appropriate.

## Impact

- **Performance, latency, memory:** zero runtime impact — no production code,
  test code, binary, layout, allocation or hot path changes (0 ns, 0 bytes).
- **Code/API:** none; public headers, APIs, CMake, tests, quality scripts and
  `quality/test-cycle-budget.tsv` are unchanged.
- **Documentation/gates:** edits only `docs/agents/quality-gates.md` (plus
  change metadata/closeout records); existing docs-link, architecture-docs,
  quality-gates documentation and documentation-integrity gates must stay
  green. No generated numeric-summary values change.
- **Records:** requirements `1 918`, scenarios `5 897`, capabilities `249`,
  ADRs `139`, headers `534` (480 public + 54 detail) and `source_cpp` `276`
  stay unchanged; archiving increments `archived_changes` `431 -> 432` only.
