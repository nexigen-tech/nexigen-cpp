# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and the headless tree with every viewer disabled.

## 1. Baseline and prototype record

- [x] 1.1 Record the prototype in the ADR draft: `core/result.hpp` 0.89 → 0.44 s, `core/log_level.hpp` 0.80 → 0.37 s, `json_reach_share` 402/570 (70.5 %) → 383/570 (67.2 %), closure-over-50 unchanged at 23, `src/logging/settings.cpp` 1.26 → 1.09 s, `src/logging/dropped_stats.cpp` unchanged; verify the numbers reproduce with the prototype method (copy of `include/`, engine + fwd, bodies compiled).
- [x] 1.2 Confirm the two prototype units compile with the project flags (`error_code_json.cpp`, `log_level_json.cpp` against the modified headers) before touching the tree.

## 2. Compile the core definitions

- [x] 2.1 Turn `nexigen_core` into a static library in `src/core/CMakeLists.txt` with `src/core/error_code_json.cpp` and `src/core/log_level_json.cpp`, keeping the include directories and compile definitions as usage requirements and adding `nexigen_precompile(nexigen_core)`; verify the configure succeeds, every target links and the export/install places the core archive.
- [x] 2.2 Add the two units with the bodies from the prototype (including `enum_traits` for the machinery and the vocabulary header for the declaration); verify the core test's JSON smoke passes and the symbols resolve from the archive.

## 3. Make the vocabulary headers JSON-free

- [x] 3.1 Edit `include/nexigen/core/result.hpp`: include `enum_engine.hpp` and `<nlohmann/json_fwd.hpp>`, declare the JSON pair, remove `nlohmann/json.hpp` and `enum_traits.hpp`; verify the header compiles standalone and its standalone time is ≤ 0.55 s.
- [x] 3.2 The same for `include/nexigen/core/log_level.hpp`; verify the header compiles standalone, its time is ≤ 0.45 s, and `EnumTraits<LogLevel>` still provides `to_string`/`from_string`.
- [x] 3.3 Add both headers to `cmake/json-free-headers.txt`; verify `check_json_free.py` passes with them listed and fails if the parser include returns.

## 4. Tests, coverage and gates

- [x] 4.1 Run the full suite in all trees; verify the existing JSON smoke (round trip, invalid input, formatter) covers the moved definitions. The only test edit is the explicit `enum_traits.hpp` include in `tests/core/json_free_vocabulary_test.cpp` (assertions and behavior unchanged); the JSON-free gate selftest records the parser-only semantics (`json_fwd` allowed).
- [x] 4.2 Run the coverage gate; verify the two new units are scored in `core` and the `coverage.module core` 97.4 floor holds without lowering it (add a test if a line is uncovered).
- [x] 4.3 Build the installed package and compile a consumer that calls `to_json`/`from_json` on `ErrorCode` against it; verify it links and runs, and that `tests/packaging/smoke_test.sh` passes.

## 5. Budget, records, close

- [x] 5.1 Re-measure `json_reach_share` and lower the ceiling to the measured value (expected 67.2); set the interim target to 60 dated 2027-06-30; verify the budget gate passes and fails when the share rises.
- [x] 5.2 Re-run the header-cost measurement and record the new `core/result.hpp` median in the ADR; verify the sample's p95 improves or stays within noise.
- [x] 5.3 Write `docs/adr/0031-json-out-of-line-core.md` (the split, the compiled-core decision and the rejected companion-header alternative, the measured distribution of 227 carriers, the re-scoped target and why 40 % needs a program); verify the ADR names the gates so the traceability check accepts it.
- [x] 5.4 Add the module-wide program to `TODO.md` (convert the remaining per-type pairs to compiled units, module by module, with the 40 % target attached) and record it in the ADR.
- [x] 5.5 Update `docs/agents/architecture-rules.md` (a vocabulary header declares JSON with a forward declaration; definitions compile in the module), `docs/agents/quality-gates.md` (the JSON-share target paragraph), `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.6 Run `openspec validate json-out-of-line-core --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the packaging scenario's archive wording holds, and the installed header count is unchanged (no new public headers).

## Workflow follow-up

- Archive the change after review (`openspec archive json-out-of-line-core`); archiving syncs `core/json-declarations` and the packaging wording.
- Open the module-wide JSON program as a separate change when the next module's carriers are scheduled.
