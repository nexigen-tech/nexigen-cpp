# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "Both configurations" means
`build-release-com` (COM on) and a `NEXIGEN_ENABLE_COM=OFF` tree; "all trees" adds
`build-verify`, `build-asan-com`, `build-tsan-com`, `build-verify-clang`.

## 1. Baseline and keeper list

- [x] 1.1 Record in the ADR draft: the four-module table (core 12 direct / 8 convertible / 4 keepers, sm 4/4/0, runtime 3/1/2, diagnostics 1/1/0), the current 20.9 % / 31, the two projections (18.9 % conservative, 10.9 % refined), the six keepers with reasons and the 11 stragglers with their blocking carrier; verify the numbers reproduce.
- [x] 1.2 Capture the round-trip goldens for the 14 headers' types (the existing core/sm/runtime/diagnostics tests) so the move cannot change text or JSON output.

## 2. core (8 conversions, 4 keepers)

- [x] 2.1 Convert `app_id`, `concurrency_policy`, `diagnostic_event`, `diagnostic_kind`, `diagnostic_source`, `settings_diagnostic`, `settings_paths`, `settings_source` into `src/core/vocabulary_json.cpp` (or one unit per area) with `json_fwd` and `enum_engine`; verify the core suite, the settings and diagnostics JSON round trips, and the application-identity tests pass.
- [x] 2.2 Add the converted headers to `cmake/json-free-headers.txt`; verify the four keepers are the only direct carriers left in `core` and the `json-free` gate passes.
- [x] 2.3 Run the coverage gate and verify the new unit is scored in `core` and the 97.4 floor holds (add a round-trip test only where a line is uncovered).

## 3. sm (4 conversions, no keepers)

- [x] 3.1 Convert `lightweight_state_machine`, `root_state`, `sm_manifest` and `ucm` into `src/sm/vocabulary_json.cpp`; verify the sm suite, the transition and manifest JSON round trips, and the state-machine tests pass.
- [x] 3.2 Add all four to the JSON-free list and lower the direct-carrier ceiling; verify the module has no direct parser include left.

## 4. runtime (1 conversion, 2 keepers)

- [x] 4.1 Move the `thread_management_json` pair into `src/runtime/thread_management_json.cpp` (the existing unit); verify the runtime suite, the thread-spec JSON round trips and the affinity tests pass.
- [x] 4.2 Add the header to the JSON-free list; verify the two `*_json` keepers remain the module's only direct carriers and the gate passes.

## 5. diagnostics (1 conversion)

- [x] 5.1 Convert `stopwatch_state` into `src/diagnostics/vocabulary_json.cpp`; verify the diagnostics suite and the stopwatch state JSON round trips pass.
- [x] 5.2 Add it to the JSON-free list and lower the ceiling; verify the module has no direct parser include left.

## 6. Measure, close the ladder

- [x] 6.1 Measure `json_reach_share` and `json_direct_carriers` (expected 10.9 %, 17) and set both ceilings to the measured values; also set both targets to the achieved floor (10.9 %, 17), so no dated target remains that the programme cannot meet.
- [x] 6.2 Re-point `cmake/header-cost-sample.txt` at the heaviest converted headers, re-run the measurement and record the medians; verify the sample's median improves and no header regresses.
- [x] 6.3 Build and test the installed package in both configurations; compile one consumer per module that calls a converted pair; verify `tests/packaging/smoke_test.sh` passes for COM and non-COM.

## 7. Record the programme's end

- [x] 7.1 Write the ADR (next free number): the wave, the measured result versus the 10.9 % projection, the six keepers and the 11 stragglers with reasons, the final ladder (ladder table from ADR 0032 now complete), and the decision that the parser program is optional rather than planned.
- [x] 7.2 Update `TODO.md`: mark the wave programme complete, record the floor (10.9 %, 17 keepers) and list the parser program as an optional item with its scope.
- [x] 7.3 Update `CHANGELOG.md` and `docs/agents/quality-gates.md` if the ladder table is quoted; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 7.4 Run `openspec validate json-out-of-line-wave-4 --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage`, `--tier coverage-com` and `tests/packaging/smoke_test.sh`; verify all green and the public header count unchanged.
- [x] 7.5 Regenerate `quality/release-bar.tsv` (or confirm the documented rule that it is refreshed at release) so the `header-cost` row reflects the final measurement.

## Workflow follow-up

- Archive the change after review; it sets `skip_specs: true`, so archiving only records the history.
- Revisit the `core/pch.hpp` carrier definition and the optional parser program only if a consumer's build cost or a new requirement makes them worth it.
