# Design

## Context

See `proposal.md` — Why. On clean `HEAD 2e8da5e1` the tree has 603 headers
(549 public + 54 detail), 42 closure-budget rows, two public headers over
1 000 lines (`tracing/tracer_provider.hpp` 1 157, `metrics/exponential_histogram.hpp`
1 146), and 67 ratchet gates. Rule 7.2 names the ~1 000-line threshold but no
gate enforces it; `producer.hpp` 935 → 1 198 proved the gap.

The gate must remain build-free and deterministic like the other fast static
checks. Existing authorities are kept distinct:

- `cmake/public-surface.tsv` governs unbacked public headers;
- `cmake/header-closure-budget.tsv` governs transitive project-include closure;
- `quality/build-budget.tsv` governs aggregate public header count, ratio, JSON
  reach and closure-over-50 count;
- `quality/header-cost.tsv` and the release bar hold sampled timing evidence
  (corroborating only, ADR 0060).

This change adds a per-header source-size budget and reuses the closure gate
for the cost ceiling of the same oversized headers.

## Goals / Non-Goals

**Goals:**

- Fail closed when any header under `include/nexigen/` exceeds 1 000 lines
  without an explicit shrink-only budget row.
- Record the two existing oversized headers as a dated baseline with line
  ceilings and closure budgets; forbid growth or silent new rows.
- Keep the gate deterministic, compiler-free and self-tested, wired into the
  shared quality-gate runner and CTest in both Python-present and Python-absent
  configurations.
- Add one requirement with 6 scenarios to `quality/header-cost` and annotate
  them in the new test; raise only the global scenario floor after archive.

**Non-Goals:**

- No split of `tracer_provider.hpp` or `exponential_histogram.hpp` in this
  change; they stay explicitly budgeted debt with a `2027-03-31` deadline.
- No timing gate, no new build-budget metric row, no public-surface/closure
  ceiling lowering, no new public or detail header, no production code/API/CMake
  target change.
- No scanner-root or `detail/` exemption: every `*.hpp` under `include/nexigen/`
  is checked, including `detail/` headers.

## Decisions

### D1. Registry and shrink-only semantics

`cmake/header-size-budget.tsv` has four tab-separated fields plus a row-count
cap:

```tsv
# header	budget	deadline	reason
# ceiling	2
tracing/tracer_provider.hpp	1157	2027-03-31	...
metrics/exponential_histogram.hpp	1146	2027-03-31	...
```

Paths are relative to `include/nexigen/`, matching
`cmake/header-closure-budget.tsv`. The threshold is a constant `1 000` lines
(`> 1 000` triggers); the budget is an exact shrink-only ceiling, not a slack
allowance:

- a header above 1 000 lines without a row fails naming the header and count;
- a listed header whose measured count exceeds its budget fails naming header,
  measured count and budget;
- a listed header whose measured count is below its budget but still above
  1 000 fails until the budget is lowered to the measured count in the same
  change (mirrors the build-budget shrink-only rule);
- a listed header whose measured count is 1 000 or below is stale and fails
  until the row is removed and `# ceiling` is lowered;
- a missing file, duplicate row, malformed budget/deadline, expired deadline,
  or a row count different from `# ceiling` fails (a new row requires raising
  the ceiling, a reviewed edit with an ADR reason);
- every listed header must have a row in `cmake/header-closure-budget.tsv`
  (the deterministic cost ceiling).

`cmake/check_header_size.py` parses the registry itself (no dependency on a
build tree or PyYAML) and validates paths stay under `include/nexigen/` and
end in `.hpp`. It reports measured counts with `--report` for reviewers.

### D2. Cost side and existing gates

Add the two oversized headers to `cmake/header-closure-budget.tsv` with their
measured closure counts (`tracing/tracer_provider.hpp` 34,
`metrics/exponential_histogram.hpp` 23), so cost ceilings exist for the same
debt. `check_header_closure.py` already enforces those rows; no timing or
compiler gate is added. `check_build_budget.py` and the release-bar
`header-cost` row remain unchanged (deterministic graph metrics decide;
sampled timing corroborates, ADR 0060).

### D3. Wiring and tests

- Add `check_header_size` to the manifest in
  `cmake/quality_gate_runner.py` (so `scripts/run-quality-gates.sh` and hooks
  run it alongside `check_header_closure`), without changing the release bar's
  twelve gates.
- Register `nexigen_header_size_gate` (runs
  `cmake/check_header_size.py --root .`) and
  `nexigen_header_size_gate_selftest` (runs
  `tests/quality/header_size_gate_test.py`) in both the Python-present and
  Python-absent branches of `tests/CMakeLists.txt`; the absent branch uses the
  existing skip-return-77 pattern. No compiled target.
- `tests/quality/header_size_gate_test.py` creates temporary fixture trees and
  invokes the gate script; it never writes to the repository. It covers the 6
  spec scenarios with exact `# @scenario quality/header-cost#<heading>`
  annotations beside the assertions: missing row, growth over budget,
  shrink-below-budget lowering, stale/expired row, row count above ceiling, and
  missing closure-budget row. The annotations are provisional until archive.

### D4. Spec delta, ratchet and records

Add one ADDED requirement to `quality/header-cost`:

`Header source size is budgeted and shrink-only` with 6 scenarios (requirement
body under 500 characters). Existing requirements and scenarios stay
byte-identical. After archive: requirements 1 533 → 1 534, scenarios 4 381 →
4 387, map 1 472 → **1 478 / 4 387 = 33.69 %** (floor **33.69**, residual
2 909), 67 gates unchanged (global floor 33.59 → 33.69 in closeout; module
floors unchanged). Add ADR **0089** (Accepted, 2026-12-22) with the baseline,
threshold/registry semantics, closure rows, rejected alternatives (waiving
without a gate, splitting the two headers in this change, a timing gate,
raising public-surface/closure budgets) and verification; update
`docs/adr/README.md`, `docs/agents/quality-gates.md`,
`docs/agents/architecture-rules.md` refinement log, `CHANGELOG.md`, generated
facts and append-only archive amendments (`requirements: 1534`,
`scenarios: 4387`, `adrs: 88`, `archived_changes: 372`). If ADR 0089 is added
before archive, rebase `expected-facts.tsv` `before` `adrs` 87 → 88 (after
stays 88).

## Risks / Trade-offs

- **Strict shrink-only budget churn** — a listed header whose line count moves
  below its ceiling requires updating the budget in the same change. This is
  deliberate (matching `public_headers`/`header_ratio`); diagnostics name the
  new count and tell the author to lower the ceiling.
- **Threshold placement** — the rule is exact `> 1 000` lines; headers at
  exactly 1 000 pass. Self-tests pin both sides of the boundary.
- **Baseline rows become stale** — splitting `tracer_provider.hpp` or
  `exponential_histogram.hpp` later must remove the row and lower `# ceiling`;
  the gate fails on stale rows so the baseline cannot silently outlive the
  debt.
- **Gate complexity** — the gate is a single small Python module plus fixtures;
  it reuses `header_graph`/TSV conventions and has no compiler dependency. Keep
  diagnostics deterministic and run `scripts/run-quality-gates.sh` before heavy
  validation.
- **Scenario floor movement** — the 6 new scenarios are annotated in the new
  test so the bound count rises with the scenario count; apply the global
  floor bump only in archive closeout after the delta merges, keeping the
  pre-archive map at 1 472 / 4 381 = 33.60 % and floor 33.59.

## Migration / Rollout

No runtime or API migration. Implement the registry + gate + closure rows +
tests, verify pre-archive gates with map 1 472 / 4 381 and floor 33.59, then
archive the change (merging the `quality/header-cost` delta), regenerate the
map to 1 478 rows, raise only the global floor to 33.69, refresh facts/amendments
and run final gates. Rollback is a revert of the tooling/spec/docs commit; no
production binary or build target changes.
