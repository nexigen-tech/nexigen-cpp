# ADR 0064: Scenario traceability wave 1 — truthful annotations and staged module floors

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `scenario-traceability-wave1`
- **Decision:** Bind the seven selected wave-1 capabilities with truthful
  `@scenario` annotations in existing tests only, extend the scenario-map gate
  with staged module-scoped `traceability.scenario` floors, and raise the global
  and module floors to the measured wave-1 shares without lowering any existing
  row.
- **Gates:** `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (and `--root .` map
  regeneration), `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  scenario-traceability-wave1 --strict`, affected suite binaries/scripts,
  canonical coverage tiers (`--tier coverage` / `--tier coverage-com`) and the
  full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

### Baseline

Baseline facts on the current tree (2026-12-20, after `coverage-debt-wave3` and
the restored active change): 19 modules, 620 headers (567 public + 53 detail),
249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 524 requirements, 4 348
scenarios, 62 ADRs, 341 archived changes. `quality/scenario-map.tsv` held 9
bound scenario rows (0.21 %, floor 0.15): `core/result` 6/24 and
`canopen/decoders` 3/9. The main `quality/definition-of-done` spec already
carried the five-scenario requirement from the premature archive; the module
floor enforcement and the wave-1 bindings were still required.

Only two capabilities were partially started:

| Capability | Baseline bound / scenarios |
|---|---:|
| `core/result` | 6 / 24 |
| `canopen/decoders` | 3 / 9 |

## Decision

### D1. Truthful wave-1 bindings

The wave binds the complete scenario set of seven capabilities (164 additions,
173 total / 4 348 scenarios = **3.98 %**):

| Capability | Total | Baseline | Added | Final |
|---|---:|---:|---:|---:|
| `core/result` (complete) | 24 | 6 | 18 | 24 |
| `canopen/decoders` (complete) | 9 | 3 | 6 | 9 |
| `exec/instance-lifecycle` | 15 | 0 | 15 | 15 |
| `synchro/generator` | 34 | 0 | 34 | 34 |
| `synchro/consumer` | 38 | 0 | 38 | 38 |
| `synchro/protocol` | 26 | 0 | 26 | 26 |
| `hw/can/transport` | 27 | 0 | 27 | 27 |
| **Total** | **173** | **9** | **164** | **173** |

Per-module measured shares and ratchet floors (share truncated down to two
decimals; target 100.0 dated 2027-03-31 except complete `synchro` target=floor
100.0 dateless):

| Module | Bound / scenarios | Measured share | Floor |
|---|---:|---:|---:|
| `-` (global) | 173 / 4 348 | 3.98 % (3.9788 %) | 3.97 |
| `core` | 24 / 278 | 8.63 % (8.6330 %) | 8.63 |
| `canopen` | 9 / 111 | 8.10 % (8.1081 %) | 8.10 |
| `exec` | 15 / 459 | 3.26 % (3.2680 %) | 3.26 |
| `hw` | 27 / 370 | 7.29 % (7.2973 %) | 7.29 |
| `synchro` | 98 / 98 | 100.0 % | 100.0 |

Residual unbound scenarios are 4 175 of 4 348. No production code, header,
public API, runtime behavior, module rank, target, coverage exclusion or
capability-binding row was changed.

Annotation-to-test mapping (exact headings come from
`openspec/specs/<capability>/spec.md`; every annotation is adjacent to a real
assertion or test check):

- **`core/result` (24)** — `tests/core/core_test.cpp` (23):
  `test_result` (`Enumerators are available and distinct`, `Throttle rejection
  is distinguishable from queue rejection`, `Resource pool exhaustion is
  distinguishable from queue rejection`, `Naming allocates nothing`,
  `Constructing and reading a success/failure`, `Successful status`, `Failed
  status carries the code`, `Return-by-value of a result is allocation-free`),
  compile-time static assertions (`Name of a known code is resolvable at compile
  time`, `Success is representable`, `Conflict is distinguishable from
  NotInitialized`, `Conflict has stable value and naming`, `ResourceExhausted
  has stable value and naming`, `Existing error values are stable`, `Default
  error type`), `test_error_code_vocabulary` (`Every enumerator name parses`,
  `Bogus name is rejected`, `Round-trip every error code`, `Invalid JSON input
  does not terminate`, `Error code formats by name`, `Conflict formats by
  name`, `SecurityError round-trips`) and `tests/logging/logger_core_test.cpp`
  (`Error code formats inside a log call`, drained file record contains
  `failed: SystemError`).
- **`canopen/decoders` (9)** — `tests/canopen/decode_golden_test.cpp` (2:
  `Fixture frames decode identically`, `Text and JSON rendering is unchanged`),
  `tests/canopen/decode_main.cpp` (1: `Decode tests run without a viewer`),
  `tests/canopen/decode_test.cpp` (6: `test_decode_layer_surface` checks target
  wiring, viewer-free CMake/includes, CLI link, viewer directory contents,
  reindex pass use of public decode types and coverage module mapping).
- **`exec/instance-lifecycle` (15)** — `tests/exec/execution_manager_test.cpp`
  (12: resource metadata field names, tick serialization, start round-trip,
  hostile JSON, settings root/sink paths, start layout, resource presence,
  normal zero exit, environment identity layout, no-residual result, SIGKILL
  metadata, `Directory layout is created on start`) and
  `tests/exec/app_suite_test.cpp` (3: `Four settings files are written`,
  `Separate artifact root moves runtime streams`, `Artifact root relocates
  sink paths`). Focused assertions were added for normal zero exit, tick and
  identity JSON names, settings path coverage, expected top-level layout
  entries and artifact settings paths.
- **`synchro/generator` (34)** — `tests/synchro/generator_test.cpp` (29):
  lifecycle/creation/compilation non-copy assertions, invalid/rate/config and
  metric failure checks, start rejection, stop interruption/wake, publication
  both times, hybrid wait sleep/spin, EINTR grid, wake/send failure,
  overrun/skip/warning/slot counter, restart epoch/sequence/cycle, faulted
  restart, one producer thread, state gauge, jitter histogram and
  `test_overrun_crosses_cycle_boundary`; `tests/synchro/integration_test.cpp`
  (2: steady-state allocation-free path, harvester-safe metrics);
  compile-surface probes `synchro_declaration_only.cpp` (2) and
  `synchro_with_support.cpp` (1) for declaration lightness, COM-only support
  registry and installed-support creation.
- **`synchro/consumer` (38)** — `tests/synchro/consumer_test.cpp` (23):
  attachment/drain/exclusive set, handler registration/dispatch order and
  phase aliases, latency formulas, late drop/deliver policy, forward skip and
  phase-count resync, transport gap/overrun, 17th consumer, lock gauge, watchdog,
  loss counters, mixed anomaly counters, concurrent harvest safety; plus
  `tests/synchro/runner_test.cpp` (4: runner drain, watchdog timeout check, stop
  wake, one-channel ownership), `tests/synchro/schedule_tracker_test.cpp` (3:
  epoch/backward resync and duplicate non-skip), `tests/synchro/integration_test.cpp`
  (4: restart resync, handler allocation-free, 17-consumer boundary, separate
  runner channels), `tests/synchro/protocol_test.cpp` (1: context serialization),
  and compile-surface probes `synchro_declaration_only.cpp` (2) /
  `synchro_with_support.cpp` (1) for consumer/runner declaration lightness and
  COM-only support.
- **`synchro/protocol` (26)** — `tests/synchro/protocol_test.cpp` (10: payload
  layout/identity/diagnostics, channel config validation/serialization,
  enum/state/start/late-policy round-trips with formatter, statistics and
  error/model/OS-cause checks) plus `tests/synchro/schedule_tracker_test.cpp`
  (5: absolute grid drift, next-cycle/auto-aligned future start, exact/aligned
  future targets, past reject/realign), `tests/synchro/generator_test.cpp` (7:
  state exclusivity, channel validation, minimum phase period, transport/matrix
  failure causes, state timing/restart), `tests/synchro/consumer_test.cpp` (3:
  lock state transitions and drop/deliver policies), and
  `tests/synchro/integration_test.cpp` (1: cycle zero/epoch resync).
- **`hw/can/transport` (27)** — `tests/hw/can/can_bridge_test.cpp` (21):
  packet admission/order/rejection, FD/error/empty/oversized validation,
  virtual driver rollback/mismatch rejection, new receiver stream/status tests
  (all driver kinds, heartbeat, receive header identity/time, hardware metadata,
  packet order, status heartbeat, bus-off prompt state), publisher transmit
  header identity, loss callback and virtual message-count accounting;
  `tests/hw/can/can_vocabulary_test.cpp` (4: service derivation, invalid names,
  duplicate channel rejection, channel status service binding);
  `tests/hw/can/can_transport_test.cpp` (1: configured batch/status limits);
  `tests/hw/can/can_virtual_e2e.sh` (1: missing `--app-id` diagnostic and
  non-zero exit).

No-false-binding rule: an annotation is placed only next to a deterministic
assertion that verifies the exact heading; when the existing suite lacked such
an assertion a focused test/check was added in the same existing suite/binary.
No comment-only annotations, no bulk binding, no production instrumentation and
no capability/test mapping weakening were used. Every new test keeps test CCN
within the 15 hard threshold (target ≤ 12); helper functions were split where
needed.

### D2. Generator and ratchet enforcement

`cmake/gen_scenario_map.py` now:

- scans every `Scenario:` heading in `openspec/specs/<capability>/spec.md`
  preserving the authoritative heading count (duplicates within a capability
  still count toward the scenario total and module denominator);
- accepts multi-segment capability paths (`hw/can/transport`) in
  `@scenario` annotations;
- parses all `traceability.scenario` rows from `quality/ratchet.tsv` into
  `scope -> (floor, target, target_date)`; a missing/duplicate/malformed row
  fails, the global scope `-` is required, non-`-` scopes must name a module
  present in the specs (unknown/zero-scenario scopes fail), every target must
  stay 100 %, and target > floor requires a target date;
- computes global and per-module bound shares from the same parsed specs and
  fails below either floor with the scope/module, measured share and floor; a
  module with a complete set may use target=floor=100 with a dateless row;
- validates `--self-test` fixtures for global/module floor pass/fail, unknown
  scope, target mismatch, dateless complete rows, dated target rows, unknown
  scenario, unknown capability and valid staged rows;
- registers the CTest quality entry `nexigen_scenario_map_selftest` invoking
  `python3 cmake/gen_scenario_map.py --self-test`.

`quality/ratchet.tsv` raises the existing global row
`traceability.scenario\t-\t3.97\t100.0\t2027-03-31\t0064...` and adds the five
module rows `core 8.63`, `canopen 8.10`, `exec 3.26`, `hw 7.29` (target 100,
dated 2027-03-31) and `synchro 100.0 / 100.0 / -`. No existing value was
lowered. `quality/scenario-map.tsv` was regenerated with the unchanged schema
and 173 data rows (header + 173).

### D3. Ratchet, spec and documentation

- The change keeps its `quality/definition-of-done` delta modifying
  `Capabilities are bound to tests and scenario binding ratchets` with the
  five scenarios, including `Per-module staged floor falls`.
- `docs/agents/quality-gates.md` documents the staged module rows/current
  shares and failure wording; `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md` and paired `docs/project-overview-rus.md`
  (+ regenerated `.doc`) carry `173 / 4 348 = 3.98 %` and the staged module
  floors; `quality/traceability.tsv` records the scenario-map self-test and
  note, and `CHANGELOG.md` records the wave.

## Alternatives rejected

- **Bulk-annotate all 4 348 scenarios or claim coverage without assertions** —
  rejected: comments would claim behavior not checked, diluting traceability and
  hiding real gaps. Wave 1 is deliberately limited to seven capabilities with
  real assertions.
- **Single global floor only** — rejected: one subsystem's annotations could
  mask a regression or stalled wave elsewhere; staged module floors make each
  adopted module monotonic independently.
- **Automatic source parsing to infer annotations** — rejected: annotation
  placement next to a checking assertion is a review responsibility and cannot
  be guessed from method names.
- **Lower/delete an existing floor or add an allowlist** — rejected: no row was
  lowered and no exception list was added.

## Residual debt and next waves

4 175 of 4 348 scenarios remain unbound after this wave. Next-wave candidates
(separate changes, same mechanism): `com/publish-subscribe` 73,
`app/runtime` 37, `app/application` 72, `exec/process-supervision` 78,
remaining `hw/can` capabilities and the remaining `core`/`exec` capabilities.
Do not bulk-annotate in one wave; reuse the module-floor ratchet and truthful
binding rule.

## Verification evidence

Targeted verification in `build-asan-com` (Debug/ASan, COM-enabled):
`nexigen_core_tests`, `nexigen_canopen_decode_tests`, `nexigen_exec_tests`,
`nexigen_app_suite_tests`, `nexigen_synchro_tests`,
`nexigen_synchro_declaration_only_probe`,
`nexigen_synchro_with_support_probe`, `nexigen_hw_can_tests`,
`nexigen_hw_can_bridge_tests`, `nexigen_hw_can_transport_tests`,
`nexigen_logging_tests` and `nexigen_scenario_map_selftest`; all pass.
`python3 cmake/gen_scenario_map.py --root . --check` reports 173 bound
scenarios / 3.98 % with global scope `-` share 3.98 % floor 3.97 and module
shares within every floor; `check_ratchet.py --root .` accepts all six
`traceability.scenario` rows plus the existing ratchet rows (no lowering);
`check_traceability.py --root .` accepts capability binding; `openspec
validate scenario-traceability-wave1 --strict` passes. Canonical coverage tiers
were run sequentially with `-j 64`: `scripts/validate.sh --tier coverage`
(non-COM) passed 50/50 tests, **26 961 / 27 883 = 96.7 %** lines (branch
15 272 / 17 645 = 86.6 %, Test time 252.23 s); `NEXIGEN_ICEORYX2_SOURCE_DIR=...
scripts/validate.sh --tier coverage-com` (COM viewer-enabled) passed 156/156
tests, **47 126 / 49 384 = 95.4 %** lines (branch 25 350 / 30 114 = 84.2 %,
Test time 426.51 s); all existing product/existing floors stayed green with no
coverage-ratchet or exclusion edits. The full sequential eight-cell
`NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64` passed all
eight cells with zero failures and only existing named skips: `debug-nocom`
134 total / 132 passed / 0 failed / 2 skipped (`can_vcan_smoke`,
`nexigen_install_surface_test`), wall 133 s; `debug-com` 241/240/0/1
(`can_vcan_smoke`), 288 s; `release-nocom` 134/132/0/2, 105 s; `release-com`
241/240/0/1, 290 s; `tsan-nocom` 134/132/0/2, 214 s; `tsan-com` 241/240/0/1,
399 s; `asan-nocom` 134/132/0/2, 162 s; `asan-com` 241/240/0/1, 466 s. No
generated logs are committed.
