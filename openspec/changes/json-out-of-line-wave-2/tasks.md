# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and the headless tree with every viewer disabled.

## 1. Baseline

- [x] 1.1 Record in the ADR draft: the per-module table (`tracing` 24/20, `metrics` 18/16, `synchro` 15/15, `app` 16/14), the eight keepers with their reason, the current share 50.9 % (290 of 570) and direct 155, and the two simulated outcomes (46.7 % conservative, 40.5 % with the `enum_traits` switch); verify each number reproduces with the wave analysis.
- [x] 1.2 List the expected non-listable headers with their carrier (`app` settings and policy family → `contracts/app_state.hpp`; `metrics` sink/frame configs → `hw/can/can_message.hpp`) and record the list in the ADR draft so the wave's audits compare against it.

## 2. tracing (20 converted, 4 keepers)

- [x] 2.1 Convert `tracing`'s 20 non-template pairs: declare with `json_fwd`, switch each header from `enum_traits` to `enum_engine` where it only needs names, define the pairs in `src/tracing/*_json.cpp`; verify the tracing suite, the span/JSON round trips and the latency gate pass.
- [x] 2.2 Add the converted headers to `cmake/json-free-headers.txt` where the closure allows (except those reaching a keeper), and lower `json_direct_carriers` by the module's converted count; verify both gates pass and the four keepers (`composite_trace_sink`, `scoped_span`, `tracer`, `tracer_provider`) are the only direct carriers left in the module.

## 3. metrics (16 converted, 2 keepers)

- [x] 3.1 Convert `metrics`'s 16 pairs into `src/metrics/*_json.cpp` with the same rules; verify the metrics suite, the allocation-trap tests, the histogram/snapshot JSON round trips and the exporter behaviour pass.
- [x] 3.2 Add the eligible headers to the JSON-free list and lower the direct-carrier ceiling; verify only `instrument_helpers` and `metric_provider` remain as direct carriers in the module and the gates pass.

## 4. synchro (15 converted, no keepers)

- [x] 4.1 Convert `synchro`'s 15 pairs into `src/synchro/*_json.cpp`; verify the synchro suite, the phase-continuity behaviour and the JSON round trips pass.
- [x] 4.2 Add all 15 to the JSON-free list (the module has no keeper) and lower the ceiling; verify the module has no direct parser include left and both gates pass.

## 5. app (14 converted, 2 keepers)

- [x] 5.1 Convert `app`'s 14 pairs into `src/app/*_json.cpp`; verify the app suite, the application examples and the supervision JSON behaviour pass.
- [x] 5.2 Add the eligible headers to the JSON-free list, record the settings/policy family as non-listable with the `contracts/app_state.hpp` carrier, and verify only `policies/iceoryx2_policy` and `telemetry_layout` remain as direct carriers in the module.

## 6. Measure, and set the ceilings from the result

- [x] 6.1 Measure `json_reach_share` and `json_direct_carriers` after the four commits (expected 40.5 %, 90) and set both ceilings to the measured values in `quality/build-budget.tsv`; verify the budget gate prints the new values and fails when either rises.
- [x] 6.2 Run the coverage gate; verify every new unit is scored in its module and the floors (`tracing` 95.3, `metrics` 95.8, `synchro` 95.0, `app` 96.7 and their branch floors) hold without lowering; add a round-trip test only where a line is uncovered.
- [x] 6.3 Re-point `cmake/header-cost-sample.txt` at the two heaviest converted headers of this wave, re-run the measurement and record the medians in the ADR; verify they fall into the 0.1–0.6 s band.
- [x] 6.4 Build the installed package and compile one consumer per module that calls a converted pair; verify it links against the prefix and `tests/packaging/smoke_test.sh` passes.

## 7. Record and close

- [x] 7.1 Write the ADR (next free number) with the baseline, the per-module commits, the measured result versus the projection, the non-listable table and the reason the 40 % milestone moved one wave earlier; verify the ADR names the gates so the traceability check accepts it.
- [x] 7.2 Update `TODO.md` (waves 3–4 with the remaining counts and the measured ladder), `CHANGELOG.md`, and `docs/agents/quality-gates.md` if the ladder table is quoted there; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 7.3 Run `openspec validate json-out-of-line-wave-2 --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green and the installed header count unchanged (no new public headers).

## Workflow follow-up

- Archive the change after review; it sets `skip_specs: true`, so archiving only records the history.
- Open wave 3 (`hw`, `recorder`, `logging`, `hub`, `phm`, `contracts`) next; `contracts` becomes a compiled library in that wave.
