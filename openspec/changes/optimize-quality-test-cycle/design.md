# Design

## Context

See `proposal.md` – Why. Current baseline evidence (2026-12-31, ADR 0140
state): matrix `8/8 PASS` with `191` COM-free / `341` COM tests and only
existing named skips, coverage CTest walls `159.94/185` and `398.09/456`
within budget, matrix walls `84/280/84/282/118/358/86/319 s` (sum `1 611 s`)
against the ADR 0138 report-only ceilings `66/270/64/262/90/309/68/312 s`.
The filesystem for build/test trees is ext4-like without reflink support;
hardlinking mutable fixture files would risk mutating the source tree. The
dominant per-cell Python costs from `LastTest.log` are
`nexigen_retire_nexigen_hub_test` (~37 s),
`nexigen_architecture_facts_integration_test` (~34 s; seven full-tree
`shutil.copytree` calls), `nexigen_quick_architecture_hygiene_test` (~30 s),
`nexigen_documentation_integrity_test` (~21 s) and
`nexigen_config_api_gate_selftest` (~21 s), repeated in every cell. No CTest
names/counts or `tests/CMakeLists.txt` scheduling changed in ADR 0140.

Constraints: no production code/contract changes; all test names, counts,
`@scenario` bindings, assertions, negative fail-closed fixtures, timeouts,
labels, skips, coverage/traceability floors and quality-gate semantics stay
unchanged; Python standard library only; no test may become a timing assertion;
budgets stay report-only.

## Goals / Non-Goals

**Goals:**

- Make quality-test evidence faster and less I/O-sensitive by removing
  provably redundant full-tree copies and redundant read-only gate subprocess
  calls while preserving every test's contract and fail-closed behavior.
- Re-establish trustworthy test-cycle evidence with a clean post-optimization
  matrix/coverage measurement, and either demonstrate `10/10 within` against
  ADR 0138 ceilings or, only if stable clean overruns remain, refresh the
  report-only manifest through a new accepted ADR.

**Non-Goals:**

- Do not delete, skip, merge, rename, retime or weaken any test/scenario, and
  do not reduce matrix coverage or CTest counts in any cell.
- Do not change production code, public headers, API, wire/schema/config
  contracts, gates, thresholds, coverage floors or traceability/ratchet rows.
- Do not refresh budgets before optimizing, and never refresh from a single
  noisy/loaded run or a failing cell.
- Do not add third-party helpers or make quality tests depend on build trees.

## Decisions

### D1 — Profile first, then change only proven hotspots

Capture per-test durations from `build-matrix/*/Testing/Temporary/LastTest.log`,
cell walls from `build-matrix/test-matrix-summary.tsv` and budget status from
`report_test_cycle.py`. Change only quality tests with measured >5 s runtime
or full-tree copy/repeated-subprocess patterns; do not churn fast tests just for
style. Keep the baseline comparison in `CHANGELOG.md`/change evidence.

### D2 — Minimal/reused repository fixtures instead of repeated full copies

Introduce a small stdlib-only test helper under `tests/quality/` (e.g.
`quality_test_support.py`) when more than one test needs the same copy/setup
behavior. It should:

- copy only the repository subtrees a gate-under-test actually reads, using an
  explicit allowlist (for example, the facts gate needs headers/sources/specs/
  docs-adr/archive data it computes, not tools/examples/build trees), or
  prepare one reusable temporary snapshot per test class with explicit backup/
  restore of files a scenario mutates;
- keep every temp tree isolated per test process and never write through to the
  repository (no hardlinks to mutable source files; no symlinks that can write
  back);
- preserve the real gate entrypoint/runner/CTest/pre-commit hook path where a
  scenario asserts it, including `git init`/commit fixtures where required;
- not alter test names, scenario annotations, assertions, timeouts or
  enumeration order.

Primary target: `architecture_facts_integration_test.py` currently calls
`copy_repo` seven times; replace repeated full copies with minimal or reusable
snapshots while preserving its shared-runner, CTest-command, hook-blocking and
fact-mismatch scenarios.

### D3 — Remove redundant read-only gate subprocesses without losing CLI coverage

In `quick_architecture_hygiene_test.py`, `retire_nexigen_hub_test.py`,
`documentation_integrity_test.py`, `config_api_gate_test.py` and similar slow
suite tests:

- memoize read-only repository-root gate results by exact script/args within a
  test process (module/class cache only; never cache results for mutated temp
  fixtures);
- import read-only gate helpers directly where the scenario checks a pure
  parser/facts/registry condition, avoiding a fresh Python interpreter startup;
- retain at least one real CLI/subprocess assertion per gate entrypoint and
  keep every negative/fail-closed fixture as a real failure path;
- reduce repeated full `copytree` setup in `config_api_gate_test.py` to the
  minimal fixture inputs genuinely needed by the config-api gate.

If a test mutates repository files through a gate, do not cache that call; use
fresh fixture state. Keep assertions semantically identical and do not turn
tests into wall-clock assertions.

### D4 — Clean measurement and conditional budget refresh

After optimization run targeted quality tests, then one clean sequential
`scripts/run-test-matrix.sh -j 64` and both coverage tiers; clear stale
iceoryx2 service state before measurement and run at least two clean Debug
soak repeats (COM-free and COM) if single-run walls are near or above a
ceiling. Evaluate with `python3 cmake/report_test_cycle.py --root .`:

- if all 10 scopes are `within` and repeatable, leave
  `quality/test-cycle-budget.tsv` unchanged and record confirmed evidence in
  `docs/agents/quality-gates.md`/`CHANGELOG.md` (add a dated current-measurement
  sentence without rewriting historical ADR 0138 prose);
- if stable clean measurements still exceed ceilings, add the next accepted ADR
  (expected `0141-<slug>.md`, verify number at execution), set all ten budget
  rows to `ceil(measured_s * 1.15)` with that ADR, update the budget/evidence
  prose in `docs/agents/quality-gates.md`, and record archive-fact corrections
  as required. Report-only warning-only semantics and non-gating behavior stay
  unchanged; no wall-time threshold is introduced.

Never update budgets from a single noisy run or while a cell fails, and never
compensate by deleting/weakening tests.

### D5 — Scope and safety invariants

Only `tests/quality/**` (and helper files), optional docs/ADR/budget records
from D4 and `CHANGELOG.md` change. Production `include/`, `src/`, tools,
examples, benchmarks, schemas, specs and target/CTest registration remain
untouched; test counts stay `191/341`, skips unchanged, coverage/traceability
floors unchanged. No concurrent/atomic component, `alignas(64)` layout,
per-thread shard sizing or `std::memory_order` is touched.

## Risks / Trade-offs

- [Minimal fixtures stop exercising real repository layout/gates] → copy every
  file the gate actually reads and keep at least one full/real entrypoint
  scenario per gate contract; verify all negative fixtures still fail closed.
- [Caching mutable gate output hides state leaks or causes order dependence] →
  cache only immutable repository-root read-only results keyed by exact
  arguments; never cache fixture-mutating calls; run individual tests and the
  full suite in different orders before accepting.
- [Host/IO noise misleads budget refresh] → clean state, sequential run,
  Debug soak repeats, compare per-test times and walls; only refresh after
  stable clean `OVER` evidence.
- [Test optimization accidentally changes coverage/traceability] → keep every
  test/scenario and annotation; run static quality gates, traceability/risk,
  scenario-map and coverage-tier checks; review diff to ensure test-only scope.
- [Conditional ADR adds facts/ledger churn] → add only if D4 clean evidence
  requires new ceilings; follow archive-fact-corrections workflow and verify
  all docs/facts gates.

## Migration Plan

1. Capture baseline and profile hotspots; add shared fixture helper only if
   useful; optimize the copy-heavy integration test first and measure.
2. Optimize repeated-subprocess/setup hotspots incrementally, running affected
   tests and static quality gates after each step.
3. Run clean eight-cell matrix and coverage tiers; inspect per-test and cell
   walls; repeat clean Debug soak if needed.
4. Apply the D4 branch (keep budgets if within; otherwise new ADR + refreshed
   budgets + docs/evidence + archive corrections). Write CHANGELOG entry and
   closeout facts.
5. Rollback: revert test-helper/test-file changes and (if created) the ADR/budget
   commit; no production runtime/state or schema rollback is involved.

## Open Questions

None — the budget refresh is a deterministic post-measurement branch, not an
unresolved design choice.
