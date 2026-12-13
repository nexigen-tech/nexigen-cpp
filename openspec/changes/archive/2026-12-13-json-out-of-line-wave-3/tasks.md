# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "Both configurations" means
`build-release-com` (COM on) and a `NEXIGEN_ENABLE_COM=OFF` tree; "all trees" adds
`build-verify`, `build-asan-com`, `build-tsan-com`, `build-verify-clang`.

## 1. Baseline and audits

- [x] 1.1 Record in the ADR draft: the six-module table (hw 11, recorder 10, logging 10, hub 10, phm 9, contracts 10 — all convertible, no keepers), the current 41.8 % / 90, the two projections (38.2 % conservative, 22.3 % refined) and the wave-2 non-listable set with its carriers; verify the numbers reproduce with the wave analysis.
- [x] 1.2 Capture the contracts payload goldens and the wire-identity test result before any move, so the COM/non-COM units cannot change output silently.

## 2. contracts becomes compiled (unlocks the app family)

- [x] 2.1 Turn `nexigen_contracts` into a `STATIC` library (`src/contracts/vocabulary_json.cpp` for the non-COM payloads) keeping the file sets, export name and include interface; verify both configurations build and every consumer still links.
- [x] 2.2 Add `src/contracts/com_json.cpp` under `NEXIGEN_ENABLE_COM` for `application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`, `trigger_response`; verify the COM tree builds, the non-COM tree does not reference the unit, and the payload golden and wire-identity tests pass. *(Measured: none of the five defines a pair, so no COM unit exists; see ADR 0034 "Measured corrections". COM build, non-COM build and goldens verified.)*
- [x] 2.3 Add the JSON-free entries for the converted `contracts` headers, then re-run the audit and add the wave-2 `app` settings family whose closure is now clean; record any header that still reaches a keeper. *(Ten contracts headers listed and verified clean. No wave-2 app header became clean: the policies still reach `logging/settings.hpp` and unlock with 4.2; the rest still reach `supervision_settings`/`settings_paths`/`app_id`. Recorded in ADR 0034.)*
- [x] 2.4 Add the `coverage.module contracts` row to `quality/ratchet.tsv` at the measured value and verify `scripts/validate.sh --tier coverage` and `--tier coverage-com` score the units and the floor holds (add a round-trip test only where a line is uncovered). *(Non-COM 220/220 = 100.0 %, COM 246/248 = 99.2 %; rows `coverage.module contracts 100.0` and `coverage.module.com contracts 99.2` added, and `contracts` joined the coverage scope list so the floor is enforced. The two COM-only uncovered lines are the `ApplicationStateReporter` formatter, which needs a com node.)*

## 3. hw (unlocks the metrics configs)

- [x] 3.1 Convert `hw`'s 11 pairs into `src/hw/can/*_json.cpp`; verify the CAN vocabulary tests, the message/status JSON round trips and the hardware tool help tests pass. *(Five struct headers already had compiled units and only needed `json_fwd`; the six inline pairs moved into `src/hw/can/vocabulary_json.cpp`. Fixed three transitive `enum_traits` users and one test's missing parser include.)*
- [x] 3.2 Add the converted headers to the JSON-free list, re-run the audit and add the wave-2 `metrics` sink/frame configs now that `hw/can/can_message.hpp` is clean; verify only the documented keepers remain. *(Eleven hw headers listed; all 22 `hw/can` public headers are clean. No metrics config unlocked: their carriers are `core/app_id`, `metric_record`, `instrument_helpers`, `settings_diagnostic`. Recorded in ADR 0034.)*

## 4. recorder, logging, hub, phm

- [x] 4.1 Convert `recorder`'s 10 pairs into `src/recorder/*_json.cpp`; verify the recorder suite, the MCAP/session JSON behaviour and the export CLI tests pass. *(Eight headers already had definitions in `recorder_format.cpp` and only needed `json_fwd`; `recorder_daemon_config` and the `recorder_types` enum macro moved to `src/recorder/*_json.cpp`. All recorder/export tests pass.)*
- [x] 4.2 Convert `logging`'s 10 pairs into `src/logging/*_json.cpp`; verify the logging suite, the producer allocation trap and the settings JSON round trips pass. *(Measured: 9 convertible + 1 keeper, `logging/log_daemon_config.hpp`; seven headers already had units and swapped to `json_fwd`, `rotation_schedule` and `shard_state` moved to `src/logging/vocabulary_json.cpp`. Five headers are JSON-free now; the rest wait on `core/settings_diagnostic` and `core/app_id` in wave 4. Logging suite, daemon and settings tests pass.)*
- [x] 4.3 Convert `hub`'s 10 pairs into `src/hub/*_json.cpp`; verify the hub suite, the discovery JSON and the HTTP model tests pass. *(All ten already had definitions in `hub_format.cpp`; the headers swapped to `json_fwd` and `stream_kind` moved to `enum_engine`. Hub, CLI and help tests pass.)*
- [x] 4.4 Convert `phm`'s 9 pairs into `src/phm/*_json.cpp`; verify the phm suite, the recovery payload round trips and the supervision tests pass. *(Three headers already had units; the six enums moved to `src/phm/vocabulary_json.cpp`. All nine are JSON-free. PHM unit and daemon tests pass.)*

## 5. Measure, ceilings, sample, package

- [x] 5.1 Measure `json_reach_share` and `json_direct_carriers` (expected 22.3 %, 30) and set both ceilings in `quality/build-budget.tsv`; verify the budget gate prints the new values and fails when either rises. *(Measured 20.9 % (119/570) and 31; header ratio 1.520. Gate green; a temporary 20.8 ceiling and a 30 ceiling both fail. The share beats the projection because the measured converted closures shed more parser carriers than the simulation.)*
- [x] 5.2 Run the coverage gates in both configurations; verify every new unit is scored in its module, the existing floors hold and the new contracts row is measured, not aspirational. *(Non-COM: logging 91.8 ≥ 91.7, contracts 220/220 = 100.0, aggregate 94.6. COM: contracts 246/248 = 99.2 ≥ 99.2, aggregate 94.8, every module floor holds. The COM ctest run hit the known open `can_fault_seed_smoke` nondeterminism (`.scratch/can-fault-seed-determinism`), so the report was re-run on the completed counters and passed; no coverage number is affected.)*
- [x] 5.3 Re-point `cmake/header-cost-sample.txt` at the heaviest converted headers (start with `contracts/app_state.hpp`, 928 ms before this wave), re-run the measurement and record the medians in the ADR. *(Added `phm/phm_manifest.hpp` 491.5 ms and `recorder/recorder_daemon_config.hpp` 481.0 ms; `contracts/app_state.hpp` fell 928 → 220.3 ms. Full sample re-measured into `quality/header-cost.tsv`; medians recorded in ADR 0034.)*
- [x] 5.4 Build and test the installed package in both configurations; compile one consumer per module that calls a converted pair; verify `tests/packaging/smoke_test.sh` passes for COM and non-COM. *(Six new installed consumers: contracts, hw, recorder, logging, hub, and phm in COM. Both smoke runs pass; the script now builds/runs them and requires the definitions-support headers only in a COM package, which is the only configuration that installs them.)*

## 6. Record and close

- [x] 6.1 Write the ADR (next free number) with the baseline, the per-module commits, the measured result versus the 22.3 % projection, the unlock list and the coverage row; verify the ADR names the gates so the traceability check accepts it. *(ADR 0034 written and accepted; `check_traceability.py` and `check_safety_traceability.py` pass.)*
- [x] 6.2 Update `TODO.md` (wave 4 with its remaining counts), `CHANGELOG.md`, `docs/agents/quality-gates.md` if the ladder table is quoted there; run `cmake/check_vocabulary.py` and verify it passes. *(Wave 3 marked done with measured numbers, wave 4 keeps 13 convertible / 18 keepers, changelog and the gate page updated with 20.9 % / 31 and ADR 0034; vocabulary and ratchet gates green.)*
- [x] 6.3 Run `openspec validate json-out-of-line-wave-3 --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage`, `--tier coverage-com` and `tests/packaging/smoke_test.sh`; verify all green and the public header count unchanged. *(`openspec validate --strict` valid; quality gates green; non-COM coverage 94.6 % and COM coverage 94.8 % with `contracts` 100.0/99.2; smoke tests pass for COM and non-COM; public headers 570 unchanged.)*

## Workflow follow-up

- Archive the change after review; it sets `skip_specs: true`, so archiving only records the history.
- Open wave 4 (`core`, `sm`, `runtime`, `diagnostics`) next; it reaches the pair program's floor.
