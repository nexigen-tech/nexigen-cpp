# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "Both configurations" means
`build-release-com` (COM on) and a `NEXIGEN_ENABLE_COM=OFF` tree; "all trees" adds
`build-verify`, `build-asan-com`, `build-tsan-com`, `build-verify-clang`.

## 1. Baseline and audits

- [ ] 1.1 Record in the ADR draft: the six-module table (hw 11, recorder 10, logging 10, hub 10, phm 9, contracts 10 — all convertible, no keepers), the current 41.8 % / 90, the two projections (38.2 % conservative, 22.3 % refined) and the wave-2 non-listable set with its carriers; verify the numbers reproduce with the wave analysis.
- [ ] 1.2 Capture the contracts payload goldens and the wire-identity test result before any move, so the COM/non-COM units cannot change output silently.

## 2. contracts becomes compiled (unlocks the app family)

- [ ] 2.1 Turn `nexigen_contracts` into a `STATIC` library (`src/contracts/vocabulary_json.cpp` for the non-COM payloads) keeping the file sets, export name and include interface; verify both configurations build and every consumer still links.
- [ ] 2.2 Add `src/contracts/com_json.cpp` under `NEXIGEN_ENABLE_COM` for `application_state`, `group_state_payload`, `recovery_notification`, `trigger_request`, `trigger_response`; verify the COM tree builds, the non-COM tree does not reference the unit, and the payload golden and wire-identity tests pass.
- [ ] 2.3 Add the JSON-free entries for the converted `contracts` headers, then re-run the audit and add the wave-2 `app` settings family whose closure is now clean; record any header that still reaches a keeper.
- [ ] 2.4 Add the `coverage.module contracts` row to `quality/ratchet.tsv` at the measured value and verify `scripts/validate.sh --tier coverage` and `--tier coverage-com` score the units and the floor holds (add a round-trip test only where a line is uncovered).

## 3. hw (unlocks the metrics configs)

- [ ] 3.1 Convert `hw`'s 11 pairs into `src/hw/can/*_json.cpp`; verify the CAN vocabulary tests, the message/status JSON round trips and the hardware tool help tests pass.
- [ ] 3.2 Add the converted headers to the JSON-free list, re-run the audit and add the wave-2 `metrics` sink/frame configs now that `hw/can/can_message.hpp` is clean; verify only the documented keepers remain.

## 4. recorder, logging, hub, phm

- [ ] 4.1 Convert `recorder`'s 10 pairs into `src/recorder/*_json.cpp`; verify the recorder suite, the MCAP/session JSON behaviour and the export CLI tests pass.
- [ ] 4.2 Convert `logging`'s 10 pairs into `src/logging/*_json.cpp`; verify the logging suite, the producer allocation trap and the settings JSON round trips pass.
- [ ] 4.3 Convert `hub`'s 10 pairs into `src/hub/*_json.cpp`; verify the hub suite, the discovery JSON and the HTTP model tests pass.
- [ ] 4.4 Convert `phm`'s 9 pairs into `src/phm/*_json.cpp`; verify the phm suite, the recovery payload round trips and the supervision tests pass.

## 5. Measure, ceilings, sample, package

- [ ] 5.1 Measure `json_reach_share` and `json_direct_carriers` (expected 22.3 %, 30) and set both ceilings in `quality/build-budget.tsv`; verify the budget gate prints the new values and fails when either rises.
- [ ] 5.2 Run the coverage gates in both configurations; verify every new unit is scored in its module, the existing floors hold and the new contracts row is measured, not aspirational.
- [ ] 5.3 Re-point `cmake/header-cost-sample.txt` at the heaviest converted headers (start with `contracts/app_state.hpp`, 928 ms before this wave), re-run the measurement and record the medians in the ADR.
- [ ] 5.4 Build and test the installed package in both configurations; compile one consumer per module that calls a converted pair; verify `tests/packaging/smoke_test.sh` passes for COM and non-COM.

## 6. Record and close

- [ ] 6.1 Write the ADR (next free number) with the baseline, the per-module commits, the measured result versus the 22.3 % projection, the unlock list and the coverage row; verify the ADR names the gates so the traceability check accepts it.
- [ ] 6.2 Update `TODO.md` (wave 4 with its remaining counts), `CHANGELOG.md`, `docs/agents/quality-gates.md` if the ladder table is quoted there; run `cmake/check_vocabulary.py` and verify it passes.
- [ ] 6.3 Run `openspec validate json-out-of-line-wave-3 --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage`, `--tier coverage-com` and `tests/packaging/smoke_test.sh`; verify all green and the public header count unchanged.

## Workflow follow-up

- Archive the change after review; it sets `skip_specs: true`, so archiving only records the history.
- Open wave 4 (`core`, `sm`, `runtime`, `diagnostics`) next; it reaches the pair program's floor.
