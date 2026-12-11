# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. This change edits CMake
declarations only; a green build and `ctest` in every tree is the behavior oracle.

## 1. Target table and parser

- [x] 1.1 Add `cmake/link-targets.tsv` (`target<TAB>module<TAB>role`) with a row for every `nexigen_*` library target in `CMakeLists.txt` (primary and secondary, `nexigen_options` as `ignore`); verify the row count equals the number of `add_library(nexigen_...)` calls found by `grep`.
- [x] 1.2 Implement the `target_link_libraries` parser in `cmake/check_link_graph.py` (multi-line calls, `PUBLIC`/`PRIVATE`/`INTERFACE` tracking, comments, union over `if()` branches, loud failure on `nexigen_` inside `${...}` or `$<...>`); verify with fixtures in `tests/quality/fixtures/cmake/` covering every call shape found in the real file.
- [x] 1.3 Implement unmapped-target and stale-row detection against the table; verify the self-test cases "unmapped target fails", "stale row fails" and "secondary targets belong to their module".

## 2. The rules

- [x] 2.1 Implement the include-versus-link rule with the D3 reachability (own targets all, other modules' primary targets only; propagating edges for `include/`, any edge for `src/`), reusing the include scanner of `cmake/check_layering.py`; verify the scenarios of "Included modules must be linked" and "Reachability starts from all of a module's targets and continues through primary targets" in the self-test, including the adapter-through-primary case.
- [x] 2.2 Implement the link-direction rule against `cmake/layering.tsv` and ignore third-party links; verify the three scenarios of "Links respect the rank table".
- [x] 2.3 Implement the unused-link report; verify both scenarios of "Unused module links are reported".
- [x] 2.4 Implement the baseline (`cmake/link-graph-baseline.tsv`, ceiling, stale, lowered and expired handling) importing the parser and date logic from `check_layering.py`; verify the four scenarios of the baseline requirement.
- [x] 2.5 Run the gate on the unmodified tree, record the output, and generate the initial baseline (expected: 12 module pairs, 91 include lines, 4 unused links) with deadline `2027-03-31` and one reason per row; verify the gate passes with the baseline and fails when one row is deleted.

## 3. Wire the gate and document it

- [x] 3.1 Add the gate to `scripts/run-quality-gates.sh`, `scripts/validate.sh`, `.github/workflows/ci.yml` (next to the layering step) and a CTest entry `nexigen_link_graph_gate` plus `nexigen_link_graph_gate_selftest` (`tests/CMakeLists.txt`, `tests/quality/link_graph_gate_test.py`); verify the runner prints the gate line, CTest and the runner agree, and a missing interpreter reports "skipped".
- [x] 3.2 Document the gate in `docs/agents/quality-gates.md` (table row, target table, baseline semantics, the stated blind spot) and update `docs/agents/architecture-rules.md` rule 1.3 to enforced; verify both pages name `cmake/check_link_graph.py`, `cmake/link-targets.tsv` and `cmake/link-graph-baseline.tsv`.

## 4. Repair the declarations

- [x] 4.1 Link `nexigen_contracts` `PUBLIC` from `nexigen_exec`, `nexigen_sm`, `nexigen_phm` and `nexigen_app`, and delete the matching `contracts` rows (61 lines); expect `app -> com` to disappear from the violations as a consequence (all-options-on model, design D8) and delete that row too instead of keeping it; verify all trees build, `ctest` is green, the installed-package smoke test (`tests/packaging/smoke_test.sh`) passes and the gate shows no `contracts` or `app -> com` row.
- [x] 4.2 Link `nexigen_recorder` from `nexigen_hw_can_com` and `nexigen_synchro`, and `nexigen_logging` / `nexigen_tracing` `PRIVATE` from `nexigen_recorder`; delete the matching rows (5 lines); verify all trees build and the recorder, hw and synchro suites pass.
- [x] 4.3 Add `nexigen_recorder_com` (INTERFACE, inside the COM gate, links `nexigen_recorder` and `nexigen_com`, alias `nexigen::recorder_com`, exported with the COM targets, plus its row `nexigen_recorder_com<TAB>recorder<TAB>secondary` in `cmake/link-targets.tsv`, without which the gate fails on an unmapped target) and repoint the two consumers of `video_drain.hpp` to it: `nexigen-recd` (`tools/CMakeLists.txt`, today `nexigen_recorder nexigen_com nexigen_chrono Threads::Threads`) and `nexigen_recorder_video_drain_tests` (`tests/CMakeLists.txt`, today `nexigen_recorder nexigen_com Threads::Threads`); delete the `recorder` → `com` row (10 lines). The gate cannot prove the ownership (a secondary target of the same module satisfies it, design D7 caveat), so verify by inspection that no consumer of the header links `nexigen_recorder` without the adapter, that `nexigen_recorder` itself has no `com` link, that the recd and video-drain tests pass in the COM trees and that the non-COM tree still builds.
- [x] 4.4 Remove `canopen` → `chrono` and `nexigen_hw_can_com` → `logging`, `metrics`, `tracing`; every consumer checked so far gets those libraries through `nexigen_app` (`tools/nexigen-canrx|cantx|canmon|canvbus` link app, `tools/nexigen-canview` links `nexigen_chrono` explicitly), so verify with a clean rebuild of all trees that every tool and test links. If a link turns out to be needed, restore it and record a baseline row with the reason instead of removing it.
- [x] 4.5 Link `nexigen_com` and `nexigen_phm` `PUBLIC` from `nexigen_app` **inside `if(NEXIGEN_ENABLE_COM)`** (the only place where `Application<Policy>` and `SupervisedEntity` are usable) and delete the `app` → `phm` row (2 lines); verify the COM trees build and pass `ctest` with the same test results as before, and that `cmake -DNEXIGEN_ENABLE_COM=OFF` still configures and builds (the link would be a missing-target configure error outside the gate).
- [x] 4.6 Re-run the gate and verify it reports zero violations with an empty `cmake/link-graph-baseline.tsv`; verify that adding any row back fails the check, so the file stays as the mechanism and not as debt.

## 5. Record and close

- [x] 5.1 Write `docs/adr/0017-link-graph-gate.md` (decision: link graph gated by the include graph, static parser vs File API, reachability rule and the stated blind spot, the all-options-on model and why no rows are deferred, the exported-package effect, the adapter-ownership blind spot, relation to `per-module-cmake`); verify the ADR names the gate so the traceability check accepts it.
- [x] 5.2 Add the follow-ups to `TODO.md` (`per-module-cmake` now builds on a true declared graph; the `application` slimming recorded as structure/compile-time work, no longer a gate unblocker); verify each entry links to ADR 0017.
- [x] 5.3 Update `GLOSSARY.md` and `GLOSSARY_RUS.md` (link graph, primary/secondary target, adapter target) and `docs/architecture.md` (one paragraph in the dependency rules) and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 5.4 Run `openspec validate link-graph-gate --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green and the coverage floors in `quality/ratchet.tsv` hold.

## Workflow follow-up

- Archive the change after review (`openspec archive link-graph-gate`); archiving syncs `quality/link-graph` into `openspec/specs/`.
- Open `per-module-cmake` once the gate is green with an empty baseline.
