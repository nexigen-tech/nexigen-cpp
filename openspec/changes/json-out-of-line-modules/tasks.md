# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and the headless tree with every viewer disabled.

## 1. Baseline and the new metric

- [ ] 1.1 Record the audit baseline in the ADR draft: 225 direct carriers with the per-module table, 383 shared carriers (67.2 %), the wave ladder with its measured deltas (66/18/64.0 %, 131/42/59.8 %, 191/57/57.2 %, 205/67/55.4 %), and the list of the 20 non-convertible direct carriers; verify each number with the committed analysis method.
- [ ] 1.2 Implement `json_direct_carriers` in `check_build_budget.py` (public headers including `nlohmann/json.hpp` directly) with ceiling, monotonicity and dated target; add the row with value 225 and target 20 dated 2028-06-30; verify the gate prints the count and fails when it rises or is not lowered after a conversion.
- [ ] 1.3 Re-scope `json_reach_share` to target 55.4 dated 2028-06-30 (the program floor) and record the 60 % wave-2 milestone in the ADR; verify no dated failure is produced now.

## 2. Wave 1 — exec (23)

- [ ] 2.1 Convert `exec`'s 23 non-template pairs: headers declare with `json_fwd` and `enum_engine` where they only need names, definitions move to `src/exec/.../*_json.cpp`; verify the module has no direct parser include left, the exec suite passes and the JSON round trips are unchanged.
- [ ] 2.2 Add the converted headers to `cmake/json-free-headers.txt` and lower the `json_direct_carriers` ceiling by 23; verify the json-free gate and the budget gate pass.

## 3. Wave 1 — chrono (22) and canopen (21)

- [ ] 3.1 Convert `chrono`'s pairs into `src/chrono/*_json.cpp`; verify the chrono suite, the TSC latency gate and the timestamp JSON round trips pass, and the module is free of the direct include.
- [ ] 3.2 Convert `canopen`'s pairs into `src/canopen/**/*_json.cpp`; verify the canopen and decode suites and the golden tests pass, and the module is free of the direct include.
- [ ] 3.3 Lower `json_direct_carriers` to the measured value (expected 159) and `json_reach_share` to the measured value (expected 64.0); verify the budget output shows both.

## 4. Coverage, sample and package

- [ ] 4.1 Run the coverage gate; verify every new unit is scored in its module and the floors hold; add a round-trip test only where a line is uncovered, never lower a floor.
- [ ] 4.2 Add the two heaviest converted headers to `cmake/header-cost-sample.txt`, re-run the measurement and record the new medians in the ADR; verify they fall into the 0.1–0.4 s band.
- [ ] 4.3 Build the installed package and compile one consumer per module (exec, chrono, canopen) that calls a converted pair; verify it links against the installed prefix and `tests/packaging/smoke_test.sh` passes.

## 5. Record and close

- [ ] 5.1 Write `docs/adr/0032-json-out-of-line-modules.md` (the pattern and the com/core precedent, the measured ladder, the 55.4 % floor and why 40 % needs the parser program, the direct-carrier metric, the re-scoped target); verify the ADR names the gates so the traceability check accepts it.
- [ ] 5.2 Add waves 2–4 to `TODO.md`, each with modules, converted count and measured delta, plus the parser program as a separate item with a one-line scope.
- [ ] 5.3 Update `docs/agents/architecture-rules.md` (module pattern: declare with `json_fwd`, compile in the module, never a companion header), `docs/agents/quality-gates.md` (the two JSON metrics and the ladder), `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [ ] 5.4 Run `openspec validate json-out-of-line-modules --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green and the installed header count unchanged.

## Workflow follow-up

- Archive the change after review (`openspec archive json-out-of-line-modules`); archiving syncs `quality/json-out-of-line` into `openspec/specs/`.
- Open wave 2 (`tracing`, `metrics`, `synchro`, `app`) next; it crosses the 60 % milestone.
