# Proposal

## Why

The canonical coverage floors became red on the current baseline after recent
suite/tracing/settings work: `scripts/validate.sh --tier coverage --j 64`
failed on `core` (97.1 % < 97.4 %, branch 88.9 % < 89.0 %), `logging`
(96.1 %), `metrics` (95.9 %) and `tracing` (94.3 %), and
`scripts/validate.sh --tier coverage-com --j 64` additionally failed on `sm`
(94.5 % < 97.0 %) and the COM `logging`/`metrics`/`tracing` floors. This is
quality debt left by production/test changes merged after the floors were last
raised; it is independent of the archived `ratchet-traceability-floors` change.

Baseline (fresh full sequential runs before this change):

| Module | Non-COM measured | Floor | COM measured | Floor |
|---|---:|---:|---:|---:|
| `core` | 1 004 / 1 034 = 97.1 % (br 544/612 = 88.9 %) | 97.4 | 1 004 / 1 034 = 97.1 % (br 88.9 %) | 97.4 |
| `logging` | 2 069 / 2 153 = 96.1 % | 96.4 | 2 255 / 2 355 = 95.8 % | 96.1 |
| `metrics` | 3 181 / 3 318 = 95.9 % | 96.4 | 3 246 / 3 379 = 96.1 % | 96.6 |
| `tracing` | 2 052 / 2 176 = 94.3 % | 95.4 | 2 441 / 2 547 = 95.8 % | 96.9 |
| `sm` | not built | — | 1 287 / 1 362 = 94.5 % | 97.0 |

The fix is focused behavior tests in existing suites and honest ratchet floors,
without production changes, exclusions, floor lowering or test removal.

## What Changes

- Add deterministic tests in existing C++ suites only:
  - `tests/core/core_test.cpp`: `settings_io` empty parse, non-string sink
    diagnostic, missing sink lookup and sink field name edges.
  - `tests/logging/settings_test.cpp` + `tests/logging/main.cpp`: malformed
    nested sink/throttle/legacy-alias cases, non-string/over-long service names,
    invalid provider field, legacy alias precedence, diagnostics rendering and
    explicit `check_capacity` overflow (including `max_producer_threads`).
  - `tests/metrics/metric_provider_test.cpp`: `Iceoryx2MetricSinkSettings`
    round-trip/hostile JSON, non-object sink/throttle/file/iceoryx2 diagnostics
    and legacy alias precedence.
  - `tests/tracing/tracing_settings_test.cpp`: `Iceoryx2TraceSinkSettings`
    round-trip/hostile JSON, non-object document/sinks/file/iceoryx2/legacy
    sink cases, invalid fields, unknown sink kind, diagnostics rendering and
    deprecated rotation aliases.
  - `tests/sm/sm_test.cpp`: `StartRequirement`/`FunctionGroup` diagnostics and
    JSON guards, invalid start guard validation, `LsmTransition`/`LsmOnState`
    malformed JSON, `LightweightStateMachineConfig` `on_state` parse guards.
- Raise only the measured floors in `quality/ratchet.tsv` to the truncated
  tenths of the final canonical measurements, with `target = floor`, date `-`
  and ADR `0094-coverage-debt-wave4.md`; never lower any row:
  - non-COM: `core` 97.4 → **97.6**, branch `core` 89.0 → **89.3**,
    `logging` 96.4 → **97.3**, `metrics` 96.4 → **96.6**, `tracing`
    95.4 → **95.8**;
  - COM: `logging` 96.1 → **96.9**, `metrics` 96.6 → **96.8**,
    `tracing` 96.9 → **97.1**, `sm` 97.0 → **97.5**.
- Record ADR 0094, update the coverage note in `quality/traceability.tsv`,
  active coverage documentation/overviews and `CHANGELOG.md`, and archive the
  change (`skip_specs: true`; no spec delta).

## Capabilities

### Modified Capabilities

None. Tests, measured floors and records only; `.openspec.yaml` sets
`skip_specs: true`.

## Impact

- **Performance/latency/memory:** none; tests and metadata only, no
  `include/`, `src/`, `tools/`, examples or benchmarks edit.
- **Tests:** existing `tests/core/core_test.cpp`, `tests/logging/{main,settings_test}.cpp`,
  `tests/metrics/metric_provider_test.cpp`,
  `tests/tracing/tracing_settings_test.cpp`, `tests/sm/sm_test.cpp`; no new
  compiled target, test removal or assertion weakening.
- **Ratchet/docs:** `quality/ratchet.tsv` (9 measured rows),
  `quality/traceability.tsv` note, `docs/adr/0094-coverage-debt-wave4.md` and
  `docs/adr/README.md`, `docs/agents/quality-gates.md`, architecture/overview
  docs and `CHANGELOG.md`, generated facts/amendments.
- **Gates:** canonical `scripts/validate.sh --tier coverage --j 64` and
  `--tier coverage-com --j 64`, targeted suites, quality tests and gates,
  full matrix, archive fact checks.

Post-archive fact corrections are recorded in amendment.md
