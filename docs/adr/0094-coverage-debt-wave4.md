# ADR 0094: Coverage debt wave 4 — close baseline gates and raise measured floors

- **Status:** Accepted
- **Date:** 2026-12-23
- **Change:** `coverage-debt-wave4`
- **Decision:** Restore both canonical coverage tiers with behavior tests only
  in existing suites and lock the measured results in `quality/ratchet.tsv`.
  No production code, public API/ABI, header, `src/`, `tools/`, compiled
  target, exclusion-table row, test removal or floor lowering. Raise the nine
  measured rows to the truncated tenths of the final canonical measurements
  (`target = floor`, date `-`, ADR `0094-coverage-debt-wave4.md`):
  - non-COM: `coverage.module core` 97.4 → **97.6**,
    `coverage.branch core` 89.0 → **89.3**, `coverage.module logging`
    96.4 → **97.3**, `coverage.module metrics` 96.4 → **96.6**,
    `coverage.module tracing` 95.4 → **95.8**;
  - COM: `coverage.module.com logging` 96.1 → **96.9**,
    `coverage.module.com metrics` 96.6 → **96.8**,
    `coverage.module.com tracing` 96.9 → **97.1**,
    `coverage.module sm` 97.0 → **97.5**.
- **Gates:** `openspec validate coverage-debt-wave4 --strict`,
  `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `scripts/validate.sh --tier coverage --j 64`,
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com --j 64`,
  targeted `nexigen_{core,logging,metrics,tracing,sm}_tests`,
  `scripts/run-quality-gates.sh`, `python3 cmake/check_architecture_docs.py
  --root .` and `--self-test`, `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/report_test_cycle.py --self-test`,
  `scripts/run-test-matrix.sh -j 64`, and archive-fact checks.

## Context

On the baseline after `ratchet-traceability-floors` (19 modules, 608 headers
(553 public + 55 detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 565 requirements, 4 507 scenarios, 92 ADRs, 377 archived changes), both
canonical coverage tiers were red before this change:

| Module | Non-COM before | Floor | COM before | Floor |
|---|---:|---:|---:|---:|
| `core` | 1 004 / 1 034 = 97.1 % (br 544/612 = 88.9 %) | 97.4 | 1 004 / 1 034 = 97.1 % (br 88.9 %) | 97.4 |
| `logging` | 2 069 / 2 153 = 96.1 % | 96.4 | 2 255 / 2 355 = 95.8 % | 96.1 |
| `metrics` | 3 181 / 3 318 = 95.9 % | 96.4 | 3 246 / 3 379 = 96.1 % | 96.6 |
| `tracing` | 2 052 / 2 176 = 94.3 % | 95.4 | 2 441 / 2 547 = 95.8 % | 96.9 |
| `sm` | not built | — | 1 287 / 1 362 = 94.5 % | 97.0 |

The gaps were uncovered error/JSON-formatting branches in the settings
loaders, `settings_io`, and `sm` manifest/LSM JSON readers. This change is
independent of the archived `ratchet-traceability-floors` change and does not
edit it.

## What Changed

Existing suites only:

- `tests/core/core_test.cpp`: `test_settings_io_wave4_edges` covers empty
  `parse_u64`, non-string `read_sink_string` diagnostic, missing `find_sink`
  and `sink_field`.
- `tests/logging/settings_test.cpp` + `tests/logging/main.cpp`:
  `test_logging_settings_wave4_rejections` covers non-object nested containers,
  malformed throttle/legacy aliases, non-string/over-long service names,
  diagnostics rendering and explicit `check_capacity` overflow including
  `max_producer_threads`.
- `tests/metrics/metric_provider_test.cpp`:
  `test_wave4_metrics_sink_settings_edges` covers
  `Iceoryx2MetricSinkSettings` round-trip/hostile JSON and malformed metrics
  settings/legacy branches.
- `tests/tracing/tracing_settings_test.cpp`:
  `test_tracing_settings_wave4_edges` covers `Iceoryx2TraceSinkSettings`
  round-trip/hostile JSON and malformed tracing settings/legacy branches.
- `tests/sm/sm_test.cpp`: `test_json_validation_wave4` covers start-requirement
  diagnostics/JSON guards, invalid start guards, LSM transition/on-state
  hostile JSON and `on_state` parse guards.

No production/header/source/tool/CMake target changes and no exclusions.
`quality/scenario-map.tsv` was regenerated only to refresh source line
numbers shifted by the added tests; capability/scenario counts are unchanged.

## Final Measurements

| Scope | Before | After | Final floor |
|---|---:|---:|---:|
| non-COM total | 27 494 / 28 489 = 96.5 % | **27 600 / 28 501 = 96.8 %** | unchanged 95.0 |
| non-COM `core` | 1 004 / 1 034 = 97.1 % | **1 010 / 1 034 = 97.7 %** | **97.6** |
| non-COM `core` branch | 544 / 612 = 88.9 % | **547 / 612 = 89.4 %** | **89.3** |
| non-COM `logging` | 2 069 / 2 153 = 96.1 % | **2 097 / 2 153 = 97.4 %** | **97.3** |
| non-COM `metrics` | 3 181 / 3 318 = 95.9 % | **3 213 / 3 324 = 96.7 %** | **96.6** |
| non-COM `tracing` | 2 052 / 2 176 = 94.3 % | **2 092 / 2 182 = 95.9 %** | **95.8** |
| COM total | 48 181 / 50 519 = 95.4 % | **48 327 / 50 530 = 95.6 %** | unchanged 95.2 |
| COM `core` | 1 004 / 1 034 = 97.1 % | **1 010 / 1 034 = 97.7 %** | **97.6** |
| COM `core` branch | 544 / 612 = 88.9 % | **547 / 612 = 89.4 %** | **89.3** |
| COM `logging` | 2 255 / 2 355 = 95.8 % | **2 283 / 2 355 = 96.9 %** | **96.9** |
| COM `metrics` | 3 246 / 3 379 = 96.1 % | **3 279 / 3 385 = 96.9 %** | **96.8** |
| COM `tracing` | 2 441 / 2 547 = 95.8 % | **2 481 / 2 553 = 97.2 %** | **97.1** |
| COM `sm` | 1 287 / 1 362 = 94.5 % | **1 328 / 1 362 = 97.5 %** | **97.5** |

The `metrics`/`tracing` compiled header line totals grow slightly because the
new tests instantiate their formatter/header template lines; floors use
truncated measured tenths so each stays at or below the measured fraction.
Canonical runs: 51/51 tests non-COM (185.50 s CTest, 212 s coverage step,
2 excluded files / 3 lines, 1 test-only file / 1 328 lines), 158/158 tests COM
(335.63 s CTest, 400 s coverage step, 7 excluded files / 14 lines, 29 test-only
files / 8 629 lines). `quality/ratchet.tsv` remains at 70 rows, no exclusions
added, no row lowered.

## Rejected Alternatives

- **Lower or remove failing floors.** Rejected: hides regression and violates
  the shrink-only ratchet.
- **Add coverage exclusions or denominator tricks.** Rejected: all uncovered
  branches are reachable and behavior-testable; exclusions require reasons and
  would erode the scored product set.
- **Raise thresholds without tests.** Rejected: floors must reflect measured
  behavior, not desired numbers.
- **Production test hooks or weak assertion-only tests.** Rejected: tests stay
  in existing suites and assert documented contracts.

## Verification

- `scripts/validate.sh --tier coverage --j 64` and
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com --j 64`
  both `VALIDATION GREEN` with the measurements above.
- Targeted runs of `nexigen_{core,logging,metrics,tracing,sm}_tests` pass in
  Debug non-COM and COM builds; clang-format clean.
- `python3 cmake/check_ratchet.py --root .` accepts all gates with ADR 0094;
  `scripts/run-quality-gates.sh` green; `openspec validate --specs --strict`
  198/0; archive facts and `--check-change-facts` verified.
- Canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` passed
  all eight cells with zero failures and only the existing named skips
  (`can_vcan_smoke` in COM cells; `nexigen_install_surface_test` in non-COM),
  including Debug/Release/TSan/ASan x COM/non-COM.
- Facts after archive: 19 modules, 608 headers (553 public + 55 detail), 253
  `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 565 requirements, 4 507
  scenarios, 93 ADRs, 378 archived changes.
