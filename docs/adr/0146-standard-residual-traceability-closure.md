# ADR 0146: Standard residual traceability closure and closed-standard target policy

- **Status:** Accepted
- **Date:** 2027-01-01
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0091, ADR 0093, ADR 0099, ADR 0128, ADR 0142; `docs/adr/0146-standard-residual-traceability-closure.md`

## Context

At clean `HEAD d9e6a635` (baseline before this change), every critical
capability was already closed at 100 % (ADR 0128) and the 39 baseline standard
zero-floor capabilities were closed at 100 % (ADR 0142), but **14 standard
capabilities were only partially bound and carried 250 residual unbound
scenarios**:

- facts: 18 modules, 534 headers (480 public + 54 `detail/`), 276
  `source_cpp`, 22 CLI tools, 251 capabilities, 1 928 requirements, 5 931
  scenarios, 144 ADRs, 440 archived changes;
- `quality/scenario-map.tsv`: **4 803 / 5 931 = 80.98 %** globally
  (residual 1 128), 251 risk rows (`critical` 103, `standard` 98, `low` 50);
- `tier:standard`: **1 884 / 2 134 = 88.28 %** with 250 unbound scenarios
  across `app/settings` (25), `app/policies` (13),
  `logging/composite-logger` (30), `logging/console-logger` (28),
  `logging/com-logger` (25), `logging/logger-options` (9),
  `logging/config-json` (8), `metrics/snapshot-format` (19),
  `metrics/metrics-settings` (12), `metrics/com-metric-sink` (11),
  `metrics/policy-enums` (11), `metrics/metrics-daemon` (9),
  `tracing/com-trace-sink` (38) and `tracing/tracing-settings` (12);
- `tier:low`: 220 / 1 098 = 20.04 %; `tier:critical`: 100.00 %;
- `quality/ratchet.tsv`: global floor 80.98, `tier:standard` floor/target
  88.28, `tier:low` floor/target 20.03, `tier:critical`
  100.0/100.0/2027-12-31.

The baseline test matrix also contained one `asan-com` failure
(`nexigen_can_client_tests`: full publisher queue reports `BufferFull` and
increments failed count). The test passed 5/5 standalone repeats in
`build-matrix/asan-com` (`ctest -R '^nexigen_can_client_tests$'
--repeat until-fail:5`), so it was triaged as a timing/scheduling flake
without changing assertions, timeouts
or CTest metadata; the fresh sequential eight-cell matrix and both coverage
tiers remain the delivery gate. Report-only `release-nocom` 67/64 and
`asan-nocom` 72/68 over-budget cells are non-scoring diagnostics and were not
weakened.

## Decision

### Close all 250 residual standard scenarios (14 capabilities)

Bind all 250 residual scenarios through assertion-level `@scenario`
annotations in the owning existing suites, with focused tests only where no
existing assertion exercised the scenario's WHEN/THEN. Every one of the 14
capabilities now has `bound == total` and risk floor `100.0`; after the 39
earlier zero-floor capabilities and the 14 residual capabilities, the
`tier:standard` tier is closed at **2 134 / 2 134 = 100.00 %** pre-archive
(and **2 154 / 2 154** after the 20 new guardrail scenarios archive).



Every annotation sits beside a real assertion exercising its WHEN/THEN text;
no requirement or scenario heading was deleted or renamed, and no
pre-existing assertion, check, skip policy, test order, CTest name, command,
timeout, label, resource lock or CLI behavior was weakened or changed.
Annotations in tool-local shell scripts resolve through the registered
`nexigen_metricsd_cli`, `nexigen_metricsd_frames` and
`nexigen_metricsd_smoke` CTest owners; `quality/traceability.tsv` gained those
owners for `metrics/metrics-daemon`, `nexigen_app_tests` for
`logging/composite-logger`, and `nexigen_trace_daemon_tests` for
`tracing/com-trace-sink`.

### Existing-test-first and focused test closure

Normalization of the 250 residual scenarios into behavior families used
existing tests first; focused additions live in existing test executables and
sources wherever possible. Representative focused additions by capability:

- `app/settings` — `test_app_settings_contract_closure` (moved to
  `tests/app/telemetry_core_contract_test.cpp` to keep `app_settings_test.cpp`
  under 1 500 lines) covers aggregate loading, worst status, tracing
  accessor/header boundary, metrics/chrono rendering, identity propagation,
  background-pool JSON round-trip and unrelated environment names; `app/settings`
  loader closure also strengthens `app_settings_test.cpp` (`loader output has
  no from_json`, app-name/identifier rendering).
- `app/policies` — focused atomic-console/telemetry policy checks in
  `policies_test.cpp` / `policies_com_test.cpp` (`Logs go through the console
  logger`, `Metrics and spans use console sinks`, `Hooks run only on the cold
  path`, `Logger policy binds the infrastructure meter`).
- `logging/composite-logger`, `logging/console-logger`, `logging/com-logger`,
  `logging/config-json`, `logging/logger-options` — focused assertions and
  focused `test_console_spec_closure` / `test_com_logger_spec_closure` blocks
  cover exempt accessors, virtual-dispatch absence, nested composites,
  diagnostics binding, console/COM config JSON round-trips, policy rendering,
  anti-spam fields, daemon scalar/storage-level/CPU-array rejection and
  logger flush/diagnostics behavior.
- `metrics/snapshot-format`, `metrics/metrics-settings`, `metrics/com-metric-sink`,
  `metrics/policy-enums`, `metrics/metrics-daemon` — focused
  `test_snapshot_format_spec_closure` and `test_metrics_settings_spec_closure`
  (in `tests/metrics/serialization_test.cpp`, alongside the moved settings
  block to keep `metric_provider_test.cpp` under 1 500 lines), sink callback
  allocation/notification/rebind/config checks in
  `com_metric_sink_test.cpp` / `com_metric_sink_config_test.cpp`, hot-path
  source checks in `policy_enums_test.cpp`, history flush/config round-trip
  checks, and tool-local metricsd assertions for valid/invalid config,
  notification consumption and idle CPU.
- `tracing/com-trace-sink`, `tracing/tracing-settings` — focused
  `test_trace_sink_spec_closure` in `com_trace_sink_test.cpp` (flush
  durability, publisher identity, reserved tail, distinct source hashes, long
  span-name truncation, stop release) and `test_trace_sink_notification_failure_contract`;
  frame layout/serialization/config and core-only boundary checks in
  `span_frame_test.cpp`; `test_tracing_settings_spec_closure` in
  `tracing_settings_test.cpp` (path loading, defaults, malformed/out-of-range/
  zero values, environment diagnostics and precedence, missing/empty path and
  span-path allocation check); `provider_recording_hot_path` in
  `tracer_provider_test.cpp`; version-two rejection assertion in
  `trace_daemon_test.cpp`.

`metrics/metrics-daemon` also extends the test-only
`tests/tools/metricsd_frames_producer.cpp` with an additive
`--notify-only` mode (old `<service> <count>` CLI unchanged) and adds
`--notify-only`/idle-CPU assertions to `frames_test.sh` / `smoke_test.sh`
without altering CTest names, timeouts, labels or existing checks.

### Spec-drift deltas

Explicit MODIFIED OpenSpec deltas with audit rationale and matching tests
correct spec drift in four residual capabilities; no
requirement or scenario was deleted or renamed:

- `specs/app/settings/spec.md` — supervision settings expose a static
  `Result` `from_json` factory (unknown fields ignored, invalid input rejected
  atomically), not a mutating ADL overload.
- `specs/logging/logger-options/spec.md` — runtime reconfiguration is `set_level`
  plus producer `set_spam_protection_config` (not `set_log_level`), and
  malformed spam-protection JSON is rejected atomically.
- `specs/metrics/snapshot-format/spec.md` — `MetricIdentity` names are bounded
  by `max_name_length` (63); over-long strings are ignored while preserving
  the destination, rather than copied/truncated at 64/65.
- `specs/tracing/tracing-settings/spec.md` — legacy `core_mask` and its
  environment variable are ignored; merge precedence is demonstrated with
  `NEXIGEN_TRACING_MAX_TRACERS` over file `max_tracers`.

### Minimal product defect fix

One residual scenario (`metrics/snapshot-format#Unknown kind leaves payload
untouched`) exposed a real defect: `MetricRecord::from_json` still parsed a
payload object after an unrecognized `kind` string. `src/metrics/snapshot_format.cpp`
was fixed (no header/public-surface change) to skip payload parsing when
`kind` is absent/wrong-typed/unrecognized, and the focused assertion in
`tests/metrics/serialization_test.cpp` pins it. No production
`include/nexigen/` header changed; public headers remain 480 / 534.

### Closed-standard target policy

`cmake/gen_scenario_map.py` now implements a closed-standard predicate:
`tier:standard` may record target `100.0` only when the standard tier has
`total > 0`, every standard capability has `bound == total` and risk floor
`100.0`, measured share is `100.00 %`, and the ratchet floor is `100.0`.
Incomplete standard tiers and `tier:low` still reject target `100.0`;
`tier:critical` keeps floor/target `100.0` dated `2027-12-31`.
`--update-floors` records floor/target `100.0` (date `-`) for a closed
standard tier, preserves critical target/date, raises stale floors without
lowering any floor, is atomic/no-write on errors, and is idempotent.
Self-test fixtures and `traceability_risk_test.py` /
`standard_scenario_traceability_test.py` / `traceability_floor_ratchet_test.py`
cover closed acceptance, incomplete-standard rejection, low-tier rejection and
closed transition/idempotence.

### Floors and risk registry

- `quality/traceability-risk.tsv`: the 14 residual standard rows move to floor
  `100.0` with current `N/N scenarios bound` reasons referencing
  `standard residual closure (ADR 0146)` (totals 32, 26, 34, 14, 33, 37, 18,
  28, 11, 31, 19, 22, 43, 33). No row was removed, re-tiered or lowered.
- `quality/ratchet.tsv`: `--update-floors` raises the stale global floor to
  85.19 (share 85.20), modules `app` 92.59, `tracing` 97.72, `metrics` 95.93,
  `logging` 100.0 (other module floors unchanged), `tier:standard`
  100.0/100.0/`-`, keeps `tier:critical` 100.0/100.0/2027-12-31 and
  `tier:low` 20.03/20.03/`-`. No floor was lowered; the 39 earlier standard
  zero-floor rows are unchanged.
- The new capability's 22 guardrail scenarios stay provisional before archive;
  post-archive they add 20 standard scenarios (`tier:standard` 2 154/2 154) and
  2 low `quality/definition-of-done` scenarios, with `--update-floors` run
  again at archive closeout.

### Guardrails, fixtures and records

Add `quality/standard-residual-traceability` (5 requirements / 20 scenarios)
and a `quality/definition-of-done` delta (1 requirement / 2 scenarios);
`tests/quality/standard_residual_traceability_test.py` (≤1 500 lines, 22
`@scenario` annotations, both Python CTest branches as
`nexigen_standard_residual_traceability_test`, `LABELS "quality"`, timeout
300, `SKIP_RETURN_CODE 77` fallback) proves repository closure, risk reasons,
closed-target allow/reject rules, duplicate/unresolved/stale/lowered fixtures,
read-only behavior, update-floor transition/idempotence and self-test coverage.
Existing quality fixtures were updated for the closed standard state, `adrs`
145 and the 5 053 bound map total (pre-archive); generated facts and summary
regions are refreshed with `check_architecture_docs.py --write` and
`check_quality_gates_docs.py --write`.

Rejected alternatives:

- *Delete/rename scenarios or weaken assertions to reach 100 %*: rejected;
  it would falsify the contract instead of providing evidence.
- *Accept target 100 % for any standard tier once measured is high*: rejected;
  a partial standard tier must fail closed on target 100 %, only a genuinely
  closed tier may record it.
- *Weaken or lower any floor/budget to hide residual debt*: rejected; floors
  and risk tiers only remain equal or rise, and test-size ceilings stay 0.
- *Force `-j 8` or skip the sequential matrix/coverage tiers*: rejected; local
  builds stay `-j 64` sequential and the fresh eight-cell matrix plus both
  coverage tiers remain required evidence.

## Closure audit

Full assertion-level semantic audit results for the 14 baseline residual
standard capabilities are in the table below; every `@scenario` annotation was
placed immediately beside an assertion exercising its WHEN/THEN.

| Capability | Total | Residual bound | Existing-test annotations | Focused-test scenarios |
|---|---:|---:|---:|---:|
| `app/policies` | 32 | 13 | 9 | 4 |
| `app/settings` | 26 | 25 | 13 | 12 |
| `logging/composite-logger` | 34 | 30 | 24 | 6 |
| `logging/config-json` | 14 | 8 | 5 | 3 |
| `logging/console-logger` | 33 | 28 | 20 | 8 |
| `logging/com-logger` | 37 | 25 | 16 | 9 |
| `logging/logger-options` | 18 | 9 | 7 | 2 |
| `metrics/com-metric-sink` | 28 | 11 | 5 | 6 |
| `metrics/metrics-daemon` | 11 | 9 | 2 | 7 |
| `metrics/metrics-settings` | 31 | 12 | 1 | 11 |
| `metrics/policy-enums` | 19 | 11 | 9 | 2 |
| `metrics/snapshot-format` | 22 | 19 | 6 | 13 |
| `tracing/com-trace-sink` | 43 | 38 | 25 | 13 |
| `tracing/tracing-settings` | 33 | 12 | 5 | 7 |
| **Total** | **381** | **250** | **147** | **103** |

Every annotation sits beside a real assertion exercising its WHEN/THEN text.
Focused tests were added only where no existing assertion covered the scenario
and are listed above; no scenario is bound without evidence and no requirement
or scenario was deleted or renamed to inflate the share. Audit source checks:
`metrics/snapshot-format#MetricIdentity names are bounded`,
`logging/logger-options#Spam protection JSON round-trips`,
`app/settings#Hostile JSON leaves settings unchanged` and
`tracing/tracing-settings#Environment overrides the file` are covered by the
matching tests and explicit MODIFIED deltas.

## Verification

- `python3 cmake/gen_scenario_map.py --root . --check`: 5 053 / 5 931 =
  85.20 % globally (floor 85.19), `tier:standard` 2 134 / 2 134 = 100.00 %
  closed, `tier:critical` 100.00 %, `tier:low` 20.04 %, zero capabilities
  below floor, zero map errors; 22 active-delta guardrail annotations
  provisional until archive.
- `python3 cmake/check_traceability.py --root .`: 251 capabilities bound;
  `python3 cmake/check_ratchet.py --root .`: 68 gates accepted, 251 risk
  floors accepted.
- `python3 cmake/gen_scenario_map.py --root . --self-test`,
  `python3 tests/quality/standard_residual_traceability_test.py`,
  `traceability_risk_test.py`, `traceability_floor_ratchet_test.py`,
  `scenario_map_soundness_test.py`, `standard_scenario_traceability_test.py`
  and `quality_gates_docs_gate_test.py` pass.
- `scripts/run-quality-gates.sh`, `python3 cmake/check_test_size.py --root .`
  and static gates pass; `openspec validate close-standard-residual-traceability
  --strict` and `openspec validate --specs --strict` pass.
- `expected-facts.tsv` records computed `before` facts with ADR 0146 present
  (`adrs` 145) and expects `archived_changes` 440 → 441, `capabilities` 251 →
  252, `requirements` 1 928 → 1 934 and `scenarios` 5 931 → 5 953 at archive;
  the baseline before ADR 0146 was `adrs` 144 (overall ADR count 144 → 145).
- `scripts/validate.sh --tier ci --j 64`: static gates and clang-format clean
  (1 322 files); debug/Release/ASan/TSan builds and CTest green on the final
  sequential run (debug 194 tests, Release/ASan/TSan 194 tests each with the
  existing skips only). Transient timing-sensitive failures seen during
  parallel CTest (`nexigen_app_suite_tests` JSON write-event wait and
  `nexigen_metrics_tests` latency medians under load, plus the baseline
  `asan-com` CAN client queue-full check) passed standalone and on the final
  green run; no assertion, threshold, timeout or metadata was changed.
- `scripts/run-test-matrix.sh -j 64`: all 8/8 cells PASS sequentially —
  `debug-nocom` 192/194 passed (2 existing skips, 75 s), `debug-com` 343/344
  (1 skip, 256 s), `release-nocom` 192/194 (81 s), `release-com` 343/344
  (271 s), `tsan-nocom` 192/194 (114 s), `tsan-com` 343/344 (343 s),
  `asan-nocom` 192/194 (82 s), `asan-com` 343/344 (299 s); matrix wall sum
  1 521 s, zero failures, only existing `can_vcan_smoke` and
  `nexigen_install_surface_test` skips.
- `scripts/validate.sh --tier coverage --j 64` and `--tier coverage-com --j 64`
  (with `NEXIGEN_ICEORYX2_SOURCE_DIR` pointing at the local iceoryx2 clone)
  both report `VALIDATION GREEN` with all coverage floors met; the initial
  coverage-com configure failure from a corrupt local `_deps` checkout was an
  environment-only retry, not a repository change.
- Explicit probe configure/build with `-DNEXIGEN_BUILD_PROBE=ON
  -DNEXIGEN_BUILD_TOOLS=ON` succeeds; the 11 targeted host-facts/probe/probe-
  protocol/JSON-conformance tests pass (6 probe tests + build-contract).
- Archive closeout (2027-01-02): synced all seven delta specs to the main
  specs, archived the change as `2027-01-02-close-standard-residual-traceability`,
  added guardrail risk/traceability rows and 109 archive-fact correction rows
  (3 243 → 3 352), and ratcheted post-archive floors to global `85.25 %`
  (5 075 / 5 953 = 85.25 %), closed `tier:standard` `100.0/100.0`
  (2 154 / 2 154 = 100.00 %), `tier:low` `20.18 %` (222 / 1 100 = 20.18 %),
  and `quality/definition-of-done` `36.78`; post-archive facts are
  18/534/480/54/276/22/252/1 934/5 953/145/441.
- Post-archive verification (2027-01-02): `openspec validate --specs
  --strict` passes 252 specs and `openspec validate --archived --strict`
  passes 441 archived changes; `scripts/run-quality-gates.sh`, the updated
  closure/risk/scenario/documentation quality fixtures, `--tier coverage`
  (217 s) and `--tier coverage-com` (500 s) are green; the sequential
  eight-cell matrix passes 8/8 (wall sum 1 579 s; debug/release/TSan/ASan
  COM-free 192/194 each and COM 343/344 each, zero failures, only existing
  skips).
