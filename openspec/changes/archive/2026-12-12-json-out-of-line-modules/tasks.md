# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and the headless tree with every viewer disabled.

## 1. Baseline and the new metric

- [x] 1.1 Record the audit baseline in the ADR draft: 222 public direct carriers with the per-module table, 383 shared carriers (67.2 %), the wave ladder with its measured deltas (68/67/50.9 %, 133/65/41.8 %, 192/59/22.3 %, 205/13/12.6 %), and the list of the 17 baseline non-convertible direct carriers (18 after `composite_sink` becomes explicit); verify each number with the committed analysis method.
- [x] 1.2 Implement `json_direct_carriers` in `check_build_budget.py` (public headers including `nlohmann/json.hpp` directly) with ceiling, monotonicity and dated target; add the row with value 222 and target 18 dated 2028-06-30; verify the gate prints the count and fails when it rises or is not lowered after a conversion.
- [x] 1.3 Re-scope `json_reach_share` to target 12.6 dated 2028-06-30 (the program floor) and record the 60 % wave-1 and 40 % wave-3 milestones in the ADR; verify no dated failure is produced now.

## 2. Wave 1 — exec (24)

- [x] 2.1 Convert `exec`'s 24 non-template pairs: headers declare with `json_fwd` and `enum_engine` where they only need names, definitions move to `src/exec/.../*_json.cpp`; verify no convertible pair header includes the parser directly (the documented keeps and `detail/` helpers may), the exec suite passes and the JSON round trips are unchanged.
- [x] 2.2 Add the converted headers to `cmake/json-free-headers.txt` and lower the `json_direct_carriers` ceiling by 24; verify the json-free gate and the budget gate pass.

## 3. Wave 1 — chrono (23) and canopen (21)

- [x] 3.1 Convert `chrono`'s pairs into `src/chrono/*_json.cpp`; verify the chrono suite, the time-base/TSC paths and the timestamp JSON round trips pass, and no convertible pair header includes the parser directly.
- [x] 3.2 Convert `canopen`'s pairs into `src/canopen/**/*_json.cpp`; verify the canopen and decode suites and the golden tests pass, and no convertible pair header includes the parser directly.
- [x] 3.3 Lower `json_direct_carriers` to the measured value (155) and `json_reach_share` to the measured value (50.9); verify the budget output shows both.

## 4. Coverage, sample and package

- [x] 4.1 Run the coverage gate; verify every new unit is scored in its module and the floors hold; add a round-trip test only where a line is uncovered, never lower a floor.
- [x] 4.2 Add the two heaviest converted headers to `cmake/header-cost-sample.txt`, re-run the measurement and record the new medians in the ADR; verify the relative drop (the two samples measure 0.50–0.61 s against 0.98 s for `suite_manifest`).
- [x] 4.3 Build the installed package and compile one consumer per module (exec, chrono, canopen) that calls a converted pair; verify it links against the installed prefix and `tests/packaging/smoke_test.sh` passes.

## 5. Record and close

- [x] 5.1 Write `docs/adr/0032-json-out-of-line-modules.md` (the pattern and the com/core precedent, the measured ladder, the 12.6 % floor and the parser program that goes below it, the direct-carrier metric, the re-scoped target); verify the ADR names the gates so the traceability check accepts it.
- [x] 5.2 Add waves 2–4 to `TODO.md`, each with modules, converted count and measured delta, plus the parser program as a separate item with a one-line scope.
- [x] 5.3 Update `docs/agents/architecture-rules.md` (module pattern: declare with `json_fwd`, compile in the module, never a companion header), `docs/agents/quality-gates.md` (the two JSON metrics and the ladder), `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.4 Run `openspec validate json-out-of-line-modules --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green and the installed header count unchanged.

## Workflow follow-up

- Archive the change after review (`openspec archive json-out-of-line-modules`); archiving syncs `quality/json-out-of-line` into `openspec/specs/`.
- After the archive, add the `quality/json-out-of-line` row to `quality/traceability.tsv` (the gate only knows capabilities that are in `openspec/specs/`), mapping it to `nexigen_json_free_gate`, `nexigen_build_budget_gate` and their selftests.
- Open wave 2 (`tracing`, `metrics`, `synchro`, `app`) next; it takes the share to 41.8 %; wave 3 crosses the 40 % direction.
