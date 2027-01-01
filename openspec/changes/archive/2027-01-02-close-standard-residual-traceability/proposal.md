# Proposal

## Why

Critical traceability is closed at 100 % and the 39 baseline standard
zero-floor capabilities are closed at 658/658 (ADR 0128/0142), but **14
standard-tier capabilities still carry 250 unbound scenarios**. They are
behavior-bearing contracts (tracing sinks, logger implementations, app
settings/policies, metrics snapshot/settings/sinks/policy enums, log daemon/
CLI/options), not low-risk tooling. Closing them lifts the existing corpus to
**5 053 / 5 931 = 85.20 %** globally and **2 134 / 2 134 = 100.00 %** for
`tier:standard`.

The work must be more than annotation: the standard zero closure audit found
14 drifted specs, so the residual 250 require an assertion-level semantic
audit. It also forces an explicit policy decision: today
`cmake/gen_scenario_map.py` rejects target `100.0` for `tier:standard`/`low`
(ADR 0091), which conflicts with recording a genuinely complete standard tier.

Baseline on clean `HEAD d9e6a635`: 18 modules, 534 headers (480 public + 54
`detail/`), 276 `src/` `.cpp`, 22 CLI tools, 251 capabilities, 1,928
requirements, 5,931 scenarios, 144 ADRs, 440 archived changes; ledger 3,134
rows; `header_ratio` ceiling `0.8617594254937163` (480/557); traceability
`4 803 / 5 931 = 80.98 %` (critical 100 %, standard 1 884 / 2 134 = 88.28 %,
low 220 / 1 098 = 20.04 %), residual 1 128. Baseline matrix evidence currently
has `asan-com` FAIL on `nexigen_can_client_tests` (a timing-sensitive CAN
queue-full test) and report-only `release-nocom`/`asan-nocom` OVER warnings;
the closure must not claim green matrix evidence until those are triaged and a
fresh all-PASS matrix is recorded.

## What Changes

- **Close the 14 residual standard capabilities (250 scenarios)**:
  `tracing/com-trace-sink` (38), `logging/composite-logger` (30),
  `logging/console-logger` (28), `logging/com-logger` (25), `app/settings` (25),
  `metrics/snapshot-format` (19), `app/policies` (13),
  `tracing/tracing-settings` (12), `metrics/metrics-settings` (12),
  `metrics/com-metric-sink` (11), `metrics/policy-enums` (11),
  `logging/logger-options` (9), `metrics/metrics-daemon` (9),
  `logging/config-json` (8).
- **Semantic audit + existing-test-first binding:** audit every WHEN/THEN
  against the actual assertion; annotate existing tests first, add focused
  tests in existing sources/executables only for real gaps; record the
  per-capability existing-vs-focused audit in ADR 0146; add explicit reviewed
  MODIFIED spec deltas where a spec has drifted; fix any real product defect
  minimally with a focused test and ADR record; never delete/rename/weaken
  requirements, scenarios, assertions, skips, CTest metadata or CLI behavior.
- **Explicit closed-standard target decision (implemented in policy/specs):**
  modify `cmake/gen_scenario_map.py` so `tier:standard` target `100.0` is
  accepted **only when the standard tier is actually closed** (floor `100.0`,
  every standard capability has `bound == total` and floor `100.0`, measured
  share `100.00 %`); an incomplete standard tier and `tier:low` still reject
  target `100.0`, and critical keeps floor/target `100.0` dated `2027-12-31`.
  Update `--update-floors` to record floor `= target = 100.0` for a closed
  standard tier (idempotently) while leaving partial standard/low floor-only
  and critical target/date untouched; update self-tests, fixtures and docs.
  Update the existing `quality/standard-scenario-traceability` requirement and
  add the closed-target requirement to `quality/definition-of-done`.
- **Floors, risk rows and guardrails:** raise all 14 standard capability risk
  rows to floor `100.0` with current `N/N` reasons referencing ADR 0146; add
  new capability `quality/standard-residual-traceability` (5 requirements /
  20 scenarios) and `quality/definition-of-done` residual/closed-target
  requirement (1 requirement / 2 scenarios); add closure fixture
  `tests/quality/standard_residual_traceability_test.py` (22 `@scenario`
  annotations, ≤1 500 lines, both Python CTest branches) proving repository
  closure, closed-target allow/reject rules, semantic evidence and fail-closed
  fixtures; update existing scenario-map/risk/floor/soundness/quality-gates
  tests and fixtures without weakening gates.
- **Docs/records:** ADR 0146, ADR index, CHANGELOG, active
  architecture/quality-gates/README/project docs, generated facts/quality
  summary and archive-fact corrections ledger. Existing corpus after 250
  bindings: global `5 053 / 5 931 = 85.20 %`, standard `100.00 %`, low
  `20.04 %`; post-archive with the 22 new guardrail scenarios: capabilities
  `251 -> 252`, requirements `1 928 -> 1 934`, scenarios `5 931 -> 5 953`,
  ADRs `144 -> 145`, archived changes `440 -> 441`, global
  `5 075 / 5 953 = 85.25 %`, standard `2 154 / 2 154 = 100.00 %`, low
  `222 / 1 100 = 20.18 %`.
- **Out of scope:** no low-tier residual closure (878 scenarios remain), no
  re-tiering of capabilities, no new public/installed header/module/schema/
  contract, no CTest name changes beyond the new quality fixture registration,
  no floor lowering, no budget/threshold relaxation.

## Capabilities

### New Capabilities

- `quality/standard-residual-traceability`: closure of the 14 residual
  standard capabilities (250 scenarios), assertion-level semantic audit and
  spec-drift resolution, closed-standard target rule, and residual floor/
  evidence policy.

### Modified Capabilities

- `quality/standard-scenario-traceability`: update the closure/ratchet
  requirement to distinguish incomplete standard/low targets (still below
  100 %) from a genuinely closed standard tier (target `100.0` permitted when
  all standard capabilities are 100 % bound).
- `quality/definition-of-done`: add the requirement that residual standard
  binding and the closed-standard target are complete, defended by gates and
  fixtures.

## Impact

- **Performance/latency/memory:** zero production hot-path, latency,
  allocation or runtime-behavior impact (`0 ns`, `0 bytes`) for the
  traceability work. Test-only Python checks add no runtime dependency;
  if the semantic audit finds a real product defect, only a minimal fix with
  focused test is allowed and must be recorded in ADR 0146. No public API,
  header, schema, contract or build budget changes.
- **Code/tests:** annotations/focused tests in existing `app`, `logging`,
  `metrics` and `tracing` suites; new Python closure/fixture test; updates to
  `cmake/gen_scenario_map.py`, existing quality self-tests/fixtures and
  `tests/CMakeLists.txt`; optional explicit MODIFIED spec deltas for drifted
  capabilities.
- **Policy/registries:** `quality/traceability-risk.tsv`,
  `quality/scenario-map.tsv`, `quality/ratchet.tsv`, generated quality-gates
  summary, ADR 0146 + index, CHANGELOG and active facts/docs. No production
  `include/`/`src/` change is planned; any real defect fix would be documented
  separately in ADR 0146.
