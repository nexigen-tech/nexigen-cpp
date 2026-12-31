# Proposal

## Why

The quality/evidence test suite now dominates full-matrix wall time. After
ADR 0140 the canonical matrix is **8/8 PASS** and both coverage tiers are
within budget (`159.94/185` and `398.09/456`), but all eight matrix cells
exceed the ADR 0138 report-only ceilings (`debug-nocom` 84/66, `debug-com`
280/270, `release-nocom` 84/64, `release-com` 282/262, `tsan-nocom` 118/90,
`tsan-com` 358/309, `asan-nocom` 86/68, `asan-com` 319/312; wall sum 1 611 s).
The test count did not change (`191/341`), `tests/CMakeLists.txt` did not
change, and even nearly untouched COM-free cells slowed sharply, so the
regression is evidence-loop cost and measurement sensitivity rather than ADR
0140 product code.

The largest costs are Python quality tests repeated in every matrix cell:
quality integration tests copy the whole repository into temporary trees
(`architecture_facts_integration_test.py` makes seven full copies per run on
an ext4-like filesystem with no reflink support), and several suite tests spawn
repeated read-only gate subprocesses (`retire_nexigen_hub_test` ~37 s,
`architecture_facts_integration_test` ~34 s, `quick_architecture_hygiene_test`
~30 s, `documentation_integrity_test` ~21 s,
`config_api_gate_selftest` ~21 s). Reducing this cost makes matrix evidence
faster and less noisy without weakening a single test, assertion, scenario or
gate, and lets the wall-time budgets be judged against honest clean
measurements.

## What Changes

- **Test-only performance refactor, preserving the entire test contract:**
  - capture a baseline of per-test durations, matrix-cell walls, coverage walls
    and hotspot costs before editing;
  - reduce full-repository copies in quality integration tests by using
    minimal fixture trees or one reusable temporary snapshot with explicit
    reset between scenarios, keeping every scenario's real gate/runner/CTest/
    hook path exercised;
  - eliminate redundant read-only gate subprocess invocations and repeated
    fixture setup/selp-test copies in the heavy quality tests where the
    scenario does not specifically test CLI/exit-code behavior; keep at least
    one real CLI/subprocess coverage path for each gate contract and all
    negative fail-closed fixtures;
  - reuse test-local read-only data/caches safely (no cross-test mutable
    state), keep Python standard library only and add no dependency.
  - Preserve CTest test names, total test count (`191/341`), labels, timeouts,
    skip set, `@scenario` annotations, assertions, failure fixtures, coverage
    floors, traceability/scenario maps and all quality-gate semantics. No
    production `include/`, `src/`, tool, example, benchmark, schema, API, wire
    or runtime code changes.
- **Clean measurement and budget decision:** after optimization, run the full
  sequential eight-cell matrix (`scripts/run-test-matrix.sh -j 64`) and both
  coverage tiers, plus clean Debug soak reruns where needed. Use
  `python3 cmake/report_test_cycle.py --root .`:
  - if all 10 scopes are `within` the existing ADR 0138 ceilings, keep the
    budget manifest unchanged and record the confirmed clean evidence;
  - if clean stable overruns remain, add a new accepted ADR recording the
    clean measured walls and refresh all ten `quality/test-cycle-budget.tsv`
    rows with `ceil(measured_s * 1.15)`, updating the measurement prose in
    `docs/agents/quality-gates.md`; report-only warning-only semantics and
    non-gating status stay unchanged. Never refresh ceilings from a noisy or
    failing cell and never weaken/delete tests to meet a budget.
- Update `CHANGELOG.md`, docs/evidence and expected-facts/archive closeout
  records for the final measured result; if an ADR or fact changes are
  introduced, record archive-fact corrections per the existing policy.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this change has `.openspec.yaml` `skip_specs: true`. It is a test/tooling
efficiency refactor plus evidence refresh; existing capability behavior
remains unchanged (including `quality/definition-of-done`'s report-only
budget semantics, `quality/architecture-facts` fact gates and
`quality/quality-gates-doc-parity` documentation parity).

## Impact

- **Performance, latency, allocation:** zero production runtime impact (no
  production code, binary, layout, allocation or latency path changes: 0 ns,
  0 bytes); expected reduction in test/evidence wall time and filesystem I/O
  across all eight matrix cells. No new external dependency.
- **Tests/build:** edits only test/quality-support code and, conditionally,
  `quality/test-cycle-budget.tsv` + docs/ADR; CTest names and counts stay
  `191` COM-free / `341` COM with the same named skips; coverage floors and
  traceability floors are unchanged; quality gates remain compiler-free where
  already compiler-free.
- **Evidence/records:** current facts are `18/534/480/54/276/22/249/1918/5897/139/431`;
  no requirements/scenarios/capabilities change; archiving increments
  `archived_changes` `431 -> 432`, plus `adrs` `139 -> 140` only if the
  conditional budget-refresh ADR is introduced; archive fact corrections are
  applied only as required by the repository closeout policy.
