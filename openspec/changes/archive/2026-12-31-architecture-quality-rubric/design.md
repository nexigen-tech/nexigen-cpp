# Design

## Context

See `proposal.md` – Why. The repository has no tracked description of the
architecture-quality scoring rubric used in reviews, while
`quality/test-cycle-budget.tsv` and `cmake/report_test_cycle.py` already have
an explicit non-gating contract in ADR 0068/0138 and
`openspec/specs/quality/definition-of-done/spec.md`: overruns are reported
warnings with exit status 0 and never fail a matrix cell, coverage tier, static
gate or release bar. The recent drop of the Engineering gates score was caused
only by treating those report-only overruns as a scored penalty.

## Goals / Non-Goals

**Goals:**

- Record one durable, repeatable interpretation of the 14 architecture-quality
  criteria and their 0–10 scoring mechanics in the existing quality-gates
  reference.
- Make the boundary between scored enforcement evidence and report-only
  wall-time diagnostics explicit, so future reviews cannot silently penalize
  non-gating planning data.
- Keep the change strictly docs-only: no production/test code, scripts, gate
  manifests, schemas, configs, budgets, specs, or ADRs.

**Non-Goals:**

- Do not create an automated scoring tool or generate a scoreboard artifact;
  scores remain evidence-based review judgments.
- Do not change `quality/test-cycle-budget.tsv`, `report_test_cycle.py`, the
  release bar, matrix runner, CTest scheduling or any gate threshold.
- Do not add a new ADR, capability or spec delta; the existing ADR 0068/0138
  semantics are the authority for report-only budgets.
- Do not retroactively edit historical ADRs, archived changes or CHANGELOG
  entries; the correction is recorded as a rubric rule/note and in this
  change's own record.

## Decisions

### D1 — Put the rubric in the existing gate/evidence reference

Add an "Architecture quality evaluation" section to
`docs/agents/quality-gates.md`. That document already owns the gate catalog,
report-only budget contract, release-bar and evidence conventions, and is
covered by docs-link, architecture-docs and quality-gates doc-parity tests.
Editing it avoids a new active document that must be linked/allowlisted and
avoids adding a generated-summary owner or ADR/facts churn. Alternatives
rejected: a standalone `docs/agents/architecture-quality.md` (new navigation
surface for a small rubric), an ADR (changes ADR facts/ledger and implies a
durable gate decision where existing ADR 0068/0138 already decide the budget
semantics), or putting scores into `quality/` (no automated scoring tool).

### D2 — Define the 14 criteria and scoring mechanics explicitly

The section documents the review rubric:

1. module boundaries and cohesion;
2. dependency direction and acyclicity;
3. public API and encapsulation;
4. transport/backend replaceability;
5. vocabulary and naming consistency;
6. configuration and external-contract discipline;
7. error handling and diagnostics;
8. observability embedding;
9. real-time, concurrency and allocation discipline;
10. testability, coverage and traceability;
11. build and header-surface efficiency;
12. documentation and ADR/spec coherence;
13. engineering gates and evidence;
14. maintainability and evolution.

Scores use a 0–10 scale shown to three decimals (thousandths), with
before/after/delta values and an arithmetic mean; gains are capped at `10.000`
(the ceiling does not create artificial `+` deltas). Criteria are anchored to
observable repository evidence (gates, reports, specs, counts, metrics) rather
than taste; a change with no evidence of a criterion changing reports `0.000`.
Scores are review conclusions, not gate outputs.

### D3 — Separate scored enforcement evidence from report-only budget drift

Criterion 13 ("Engineering gates & evidence") is scored only from enforced
evidence: static gates, coverage floors, release-bar verdicts, full-matrix
PASS and complete per-cell results, traceability/spec/fact gates and
reproducible current evidence. Report-only wall-time budget status is reported
as a separate, non-scoring diagnostic line:

```text
enforced evidence:      PASS / FAIL (scored in criterion 13)
test-cycle budgets:     within / OVER (diagnostic only, never scored)
```

An `OVER` in `report_test_cycle.py` must never lower criterion 13 or the
average; wall-time drift is handled by a separate optimization/triage change
and remains visibly reported. The section includes a one-line correction note
withdrawing prior reviews that penalized report-only budgets after ADR
0139/0140 and recording the corrected `10.000` Engineering gates score and
`10.0000` 14-criterion average for that state.

### D4 — No layout, concurrency or gate changes

No concurrent/atomic component, `alignas(64)` layout, cache-line cell,
per-thread shard sizing or `std::memory_order` choice is touched. The change
is documentation-only, with zero runtime, allocation or gate behavior change.

## Risks / Trade-offs

- [Manual review scores could drift between reviewers] → anchor each criterion
  to named repository evidence and require before/after evidence notes plus the
  explicit cap/average formula in the documented rubric.
- [Future authors might still mix report-only budgets into the score] → state
  the non-scoring diagnostic rule directly beside the criterion list and the
  report-only budget section; cite ADR 0068/0138 as authorities.
- [Docs-only edit could disturb quality-gates doc parity or link checks] →
  keep generated summary markers and existing numeric prose untouched; run
  `check_docs_links.py`, `check_quality_gates_docs.py`,
  `check_architecture_docs.py` and `tests/quality/quality_gates_docs_gate_test.py`.
- [A tracked score snapshot would go stale] → document the method and the
  historical correction note only, not a mutable scoreboard.

## Migration Plan

1. Insert the rubric section in `docs/agents/quality-gates.md` without
   touching generated regions or existing numeric facts.
2. Run docs/links/gate parity checks and `openspec validate
   architecture-quality-rubric --strict`; archive the docs-only change and
   record its required `expected-facts.tsv` (`archived_changes` increments by
   one; all other facts unchanged).
3. Rollback is a single docs revert; no runtime state, migration or gate
   rollback is involved.

## Open Questions

None.
