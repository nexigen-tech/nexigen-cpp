# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). Do not mask failures with retries/filters or lower coverage/complexity
floors. Add Doxygen/file-purpose comments to every new private header and module. This
is a behavior-preserving convergence: no `include/nexigen/`, `src/`, installed-file,
target/edge or configure-fixture changes.

## 0. Preconditions, baseline and prototype

- [x] 0.0 Confirm the working tree is clean at `fadcb65`
  (`logview-window-decompose` archived, no active changes besides this one) and record
  baseline facts: 19 modules, 32 targets, 68 edges, 620 headers (567 public + 53 detail),
  `source_cpp` 249, capabilities 196, requirements 1 508, scenarios 4 301, ADRs 54,
  archived changes 322, CLI tools 20; `quality/build-budget.tsv` `header_ratio` ceiling
  1.436 and measured 1.435 (567 / 395 `.cpp`), `public_headers` 567, `json_reach_share`
  7.9 %, `json_direct_carriers` 16, `header_closure_over_50` 3. Stop and coordinate if
  the tree is dirty or the logview change is not archived.
- [x] 0.1 Record the baseline measurements in the ADR draft: `PaneSpec` exists only in
  `tools/nexigen-videoview/ui/pane_spec.{hpp,cpp}` (19/23 lines) with
  `nexigen-videoview/tests/pane_list_test.cpp`; canview/logview fixed pane titles are
  hardcoded in `canview_config_ui.cpp`, `canview_views_ui.cpp`, `canview_window.cpp`,
  `logview_controls.cpp`, `logview_panels.cpp`, `logview_window.cpp`; `process_cpu_ns()`
  is duplicated in `canview_core.cpp`, `logview_controls.cpp` and
  `videoview_window.cpp`; 47 viewer-related CTest entries; canview/logview/videoview UI
  line counts (3 801 / 3 428 / pane files 19+23). Confirm global
  `python3 cmake/check_complexity.py --threshold 15` is green and
  `python3 cmake/check_viewer_duplication.py --root .` reports 3 exceptions.
- [x] 0.2 Prototype on scratch copies (do not commit): headless GUI-off configure/build
  of the viewer test targets including a new `ui/pane_table.cpp` + golden test file with
  the shared header include; verify no ImGui/GLFW include/link reaches
  `nexigen_canview_tests`, `nexigen_logview_tests`, `nexigen_videoview_tests` or
  `nexigen_viewer_common_tests`; verify `check_viewer_duplication.py` passes after the
  videoview `pane_spec` → `pane_table` rename with no new exception; verify the title
  strings from `pane_label()` are byte-identical to the current literals.

## 1. Shared viewer layer additions

- [x] 1.1 Add `tools/viewer-common/include/nexigen/viewer/pane_spec.hpp` (private,
  header-only, GUI-free) with `nexigen::viewer::PaneSpec { std::string_view label{};
  std::string_view id{}; }` and Doxygen comments on the type and fields. Add no `.cpp`,
  CMake target, link edge or install entry. Include this header in a compile check in
  `nexigen_viewer_common_tests`.
- [x] 1.2 Add `tools/viewer-common/include/nexigen/viewer/process_time.hpp` (private,
  header-only, GUI-free) with `inline std::uint64_t nexigen::viewer::process_cpu_ns()
  noexcept` using `clock_gettime(CLOCK_PROCESS_CPUTIME_ID, ...)` with the exact current
  body/return-0-on-failure behavior, and Doxygen comments. Extend
  `tools/viewer-common/tests/viewer_common_test.cpp` with `test_pane_spec()` (default and
  aggregate init) and `test_process_cpu_ns()` (two successive samples non-decreasing and
  positive) and call both from `main()`. Build/run `nexigen_viewer_common_tests` in a
  GUI-off COM viewer tree and verify no GUI linkage.

## 2. Videoview migration

- [x] 2.1 Rename `tools/nexigen-videoview/ui/pane_spec.hpp`/`.cpp` to
  `ui/pane_table.{hpp,cpp}` (remove the old files) and declare
  `std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept` plus
  `std::string_view pane_label(std::string_view id) noexcept` in namespace
  `nexigen::videoview`; keep the 4-row table `Streams → Video → Controls → Stats` with
  ids `draw_stream_list`, `draw_video`, `draw_controls`, `draw_stats`. Update
  `ui/videoview_window.cpp` to include `pane_table.hpp` and use `pane_label(id)` for the
  `ImGui::Begin` label with the existing `"Pane"` fallback only when the id is unknown
  (dispatch and draw order unchanged), and replace its local `process_cpu_ns()` with
  `viewer::process_cpu_ns()` including `process_time.hpp` (drop unused `<ctime>` only if
  no longer needed). Update `tests/pane_list_test.cpp` to include `pane_table.hpp`, keep
  the existing 4-label/id golden assertions, and assert `pane_label()` round-trip and
  unknown-id empty. Update `tools/nexigen-videoview/CMakeLists.txt`: replace
  `ui/pane_spec.cpp` with `ui/pane_table.cpp` in `nexigen_videoview_tests` and the GUI
  `nexigen-videoview` `target_sources`; no new target/include/lib. Verify
  `nexigen_videoview_tests` headlessly and GUI videoview tests if built; verify
  `check_viewer_duplication.py` still reports 3 exceptions and no `pane_spec` file
  remains under `tools/nexigen-*/ui/`.
- [x] 2.2 Confirm no other videoview TU references `nexigen::videoview::PaneSpec` or
  defines `process_cpu_ns`; build the GUI videoview target and run its existing Xvfb
  `nexigen_videoview_ui_*` scripts with unchanged names/outputs when the GUI tree is
  available.

## 3. Canview convergence

- [x] 3.1 Add `tools/nexigen-canview/ui/pane_table.hpp`/`.cpp` (private) declaring
  `pane_specs()` returning `std::span<const nexigen::viewer::PaneSpec>` and
  `pane_label(std::string_view id) noexcept` in `nexigen::canview`; fixed table in
  workspace draw order: `Toolbar`/`draw_toolbar`, `Channels & CANopen`/`draw_channels`,
  `Inspector`/`draw_inspector`, `Status`/`draw_status`, `Heatmap`/`draw_heatmap`.
  Include only standard headers + `<nexigen/viewer/pane_spec.hpp>`. Use `pane_label()` for
  the fixed window titles in `canview_config_ui.cpp` (`draw_toolbar`, `draw_channels`),
  `canview_views_ui.cpp` (`draw_inspector`, `draw_status`, `draw_heatmap`), and
  `canview_window.cpp` `build_dock_layout` dock-window names (`Toolbar`,
  `Channels & CANopen`, `Status`, `Inspector`, `Heatmap`); preserve exact label strings,
  draw/dock order and geometry. Leave dynamic per-view titles (`view_window_label`),
  modals and conditional auxiliary windows (`Configure channels`, `Import session`)
  unchanged.
- [x] 3.2 Remove the `process_cpu_ns()` definition from `canview_core.cpp` and its
  declaration from `canview_ui_state.hpp`; include `<nexigen/viewer/process_time.hpp>`
  where used and call `viewer::process_cpu_ns()` in `canview_window.cpp observe_resources`.
  Keep `monotonic_ns()` and all other clock uses unchanged. Verify
  `python3 cmake/check_complexity.py` / production scan stays green for canview.
- [x] 3.3 Add `tools/nexigen-canview/tests/pane_list_test.cpp` with
  `run_pane_list_tests()` using the existing `NX_CHECK`/`support/check.hpp`, asserting the
  5 labels/ids in exact order, `pane_label()` round-trip for each id, and unknown-id empty;
  declare it in `tests/suite.hpp` and call it from `tests/main.cpp`. Update
  `tools/nexigen-canview/CMakeLists.txt`: add `tests/pane_list_test.cpp` and
  `ui/pane_table.cpp` to `nexigen_canview_tests` sources, add
  `${NEXIGEN_CANVIEW_DIR}/ui` to its private include dirs, and add `ui/pane_table.cpp` to
  `nexigen-canview` `target_sources` inside `if(NEXIGEN_CANVIEW_GUI)`. Keep `nexigen_canview_tests`
  free of OpenGL/GLFW/ImGui; no new CTest name/target. Verify `nexigen_canview_tests` in a
  headless GUI-off COM tree and the canview Xvfb scripts in a GUI tree with unchanged
  output strings.

## 4. Logview convergence

- [x] 4.1 Add `tools/nexigen-logview/ui/pane_table.hpp`/`.cpp` (private) declaring
  `pane_specs()` returning `std::span<const nexigen::viewer::PaneSpec>` and
  `pane_label(std::string_view id) noexcept` in `nexigen::logview`; fixed table in draw
  order: `Toolbar`/`draw_global_toolbar`, `Sources`/`draw_sources`,
  `Workspace`/`draw_workspace`, `Inspector`/`draw_inspector`, `Minimap`/`draw_minimap`,
  `Status`/`draw_status`. Include only standard headers + shared
  `<nexigen/viewer/pane_spec.hpp>`. Use `pane_label()` for fixed titles in
  `logview_controls.cpp` (`draw_global_toolbar`, `draw_sources`), `logview_panels.cpp`
  (`draw_inspector`, `draw_minimap`, `draw_status`, `draw_workspace`), and
  `logview_window.cpp` `draw_default_layout` dock-window names (`Toolbar`, `Sources`,
  `Minimap`, `Inspector`, `Status`); preserve exact strings/order/geometry. Leave dynamic
  per-view titles (`window_title` in `logview_table.cpp`), modals and popup windows
  unchanged.
- [x] 4.2 Remove `process_cpu_ns()` from `logview_controls.cpp` and its declaration from
  `logview_ui_state.hpp`; include `<nexigen/viewer/process_time.hpp>` where needed and
  call `viewer::process_cpu_ns()` in `logview_window.cpp process_model_frame`. Keep
  `monotonic_now_ns()` (`CLOCK_MONOTONIC_RAW`) unchanged.
- [x] 4.3 Add `tools/nexigen-logview/tests/pane_list_test.cpp` (and a small private
  declaration header such as `tests/pane_list_test.hpp`) implementing
  `test_pane_list(int& checks, int& failures)` with golden labels/ids/order,
  `pane_label()` round-trip and unknown-id empty; include/call it from
  `tests/logview_model_test.cpp` `main()` using the existing check counters. Update
  `tools/nexigen-logview/CMakeLists.txt`: add `tests/pane_list_test.cpp` and
  `ui/pane_table.cpp` to `nexigen_logview_tests` sources, add
  `${NEXIGEN_LOGVIEW_DIR}/ui` to its private include dirs, and add `ui/pane_table.cpp` to
  `NEXIGEN_LOGVIEW_APP_SOURCES` inside `if(NEXIGEN_LOGVIEW_GUI)`. Keep headless logview
  tests/executable (`GUI=OFF`) free of ImGui/GLFW and harness sources; no new CTest
  name/target. Verify `nexigen_logview_tests` headlessly and the logview Xvfb scripts in
  a GUI tree with unchanged output strings.

## 5. CMake, budget, spec, docs and ADR

- [x] 5.1 Verify all three viewer configurations: GUI-off headless COM build/tests
  (`scripts/validate.sh --tier viewers -j 64` and explicit GUI-off configure if needed)
  and GUI-on Debug COM configure with all three viewers. Verify
  `nexigen_configure_equivalence` in COM and COM-free trees, `nexigen_viewer_duplication_gate`
  (3 exceptions), and that no new target/library/include-directory/compile-definition/
  installed file/edge exists; `ui/pane_table.cpp` and golden test files must not introduce
  GUI includes into headless test targets.
- [x] 5.2 Update `quality/build-budget.tsv` `header_ratio` ceiling 1.436 → 1.422
  (measured 567 / 399 = 1.421 after the four new `tools/` `.cpp` files; verify the
  measured denominator with `python3 cmake/check_build_budget.py --root .` before
  editing). Update `docs/agents/quality-gates.md` build-budget paragraph/history
  (`header_ratio` ceiling 1.436 → 1.422 under ADR 0056) and viewer-common/duplication
  wording (shared `PaneSpec`/`process_cpu_ns`, golden pane-list tests); update
  `quality/traceability.tsv` `quality/viewer-common` row to add
  `nexigen_canview_tests,nexigen_logview_tests,nexigen_videoview_tests` and note the
  shared pane descriptor, golden pane lists and process-time helper. Verify
  `check_build_budget.py`, `check_traceability.py`, `check_viewer_duplication.py`.
- [x] 5.3 Add `docs/adr/0056-viewer-ui-convergence.md` (Status Accepted, Date 2026-12-19)
  with measured baseline, split/inventory table (including why frame loop/lifecycle/
  splash/pacing, resource sampling, panel builders/table painters/modals, scripted
  harness/step tables, CLI/models and font-embed CMake stay per-viewer or deferred, and
  the evidence), pane tables/decisions, `header_ratio` ceiling change,
  behavior/test/coverage/matrix evidence and revisit triggers. Update
  `docs/agents/monitor-tool-recipe.md` (golden pane list `[planned]` → `[now]`, shared
  kit location `tools/support/ui` → `tools/viewer-common` targets and actual shared
  helpers, unification-checkpoint decisions referencing ADR 0056, refinement-log row),
  `docs/architecture.md` (viewer-common paragraph, canview/logview/videoview sections,
  remove stale `tools/support/ui` deferral note, update Mermaid where it names shared
  viewer helpers/PaneSpec), `CHANGELOG.md` (Unreleased entry), and
  `GLOSSARY.md`/`GLOSSARY_RUS.md` (pane table / golden pane list terms). Verify
  `python3 cmake/check_vocabulary.py --root .` and formatting.
- [x] 5.4 Keep the change's spec delta at
  `openspec/changes/viewer-ui-convergence/specs/quality/viewer-common/spec.md` (ADDED
  requirement with three scenarios) and confirm no other spec/capability delta is needed.
  Run `openspec validate viewer-ui-convergence --strict`; after archive run
  `openspec validate --archived --strict` and verify `quality/viewer-common` has the new
  requirement/scenarios in `openspec/specs/quality/viewer-common/spec.md`.

## 6. Verification, evidence and archive

- [x] 6.1 Static gates: `scripts/run-quality-gates.sh`; `python3 cmake/check_complexity.py
  --threshold 15` (global green, no allowlist); production lizard scan (`lizard -C 12`
  excluding tests) for `tools/nexigen-canview`, `tools/nexigen-logview`,
  `tools/nexigen-videoview`, `tools/viewer-common` reports 0 warnings;
  `check_build_budget.py`, `check_viewer_duplication.py` (3 exceptions),
  `check_traceability.py`, `check_vocabulary.py`, `check_public_surface.py` (567),
  `check_header_closure.py`, `check_layering.py`, `check_link_graph.py` (19 modules,
  32 targets, 68 edges), `check_architecture_docs.py` (after facts refresh),
  `clang-format --dry-run --Werror` on touched C++ files.
- [x] 6.2 Targeted viewer GUI build: configure a fresh Debug COM tree with
  `cmake -S . -B build-viewers-gui -G Ninja -DCMAKE_BUILD_TYPE=Debug
  -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=ON
  -DNEXIGEN_BUILD_LOGVIEW=ON -DNEXIGEN_LOGVIEW_GUI=ON -DNEXIGEN_BUILD_VIDEOVIEW=ON
  -DNEXIGEN_VIDEOVIEW_GUI=ON` (plus local offline `FETCHCONTENT_SOURCE_DIR_*` overrides
  when available); build `nexigen-canview`, `nexigen-logview`, `nexigen-videoview`,
  `nexigen_canview_tests`, `nexigen_logview_tests`, `nexigen_videoview_tests`,
  `nexigen_viewer_common_tests` with `-j 64`; run
  `ctest --test-dir build-viewers-gui -R 'nexigen_(canview|logview|videoview|viewer_common)' --output-on-failure`.
  Record all results, including every Xvfb UI script and unchanged exact output lines.
- [x] 6.3 Coverage sequentially with `-j 64`: `scripts/validate.sh --tier viewers -j 64`,
  `scripts/validate.sh --tier coverage`, `scripts/validate.sh --tier coverage-com -j 64`;
  verify configured module/total floors hold. Also configure a viewer-enabled COM
  coverage tree (`NEXIGEN_BUILD_CANVIEW=ON`, `NEXIGEN_BUILD_LOGVIEW=ON`,
  `NEXIGEN_BUILD_VIDEOVIEW=ON`, GUI off) and verify the `canview`/`logview`/`videoview`/
  `tools` buckets are not below their floors (expected: new pane-table code covered by
  the golden tests). Extend existing tests only if needed; never lower a floor.
- [x] 6.4 Full sequential eight-cell matrix: run `scripts/run-test-matrix.sh -j 64` on the
  final tree (Debug, Release `-O3 -march=native -flto` with latency gates, TSan
  `-DNEXIGEN_ENABLE_TSAN=ON`, ASan `-DNEXIGEN_ENABLE_ASAN=ON`; COM/COM-free) with no
  concurrent heavy builds. Note the canonical cells keep optional viewer GUI targets off;
  the GUI-on targeted run in 6.2 supplies the UI-script evidence. Record tested
  revision/date/host, exact commands/environment, per-cell wall times/totals/skips, all
  eight `PASS` and zero failures in `design.md` "Recorded evidence" and `CHANGELOG.md`;
  do not commit generated logs or summaries.
- [x] 6.5 Final integrity and archive: inspect `git diff --name-status` for planned files
  only (no `include/nexigen/`, `src/`, fixtures or unrelated files; renamed videoview
  pane files clean); run `openspec validate viewer-ui-convergence --strict`,
  `graphify update .`, archive the change, then
  `python3 cmake/check_architecture_docs.py --root . --write`. Verify facts:
  capabilities 196 unchanged; requirements 1 508 → 1 510; scenarios 4 301 → 4 304; ADRs
  54 → 55; archived_changes 322 → 323; headers_total 620 (`567` public + `53` detail),
  `source_cpp` 249, modules 19, cli_tools 20, targets 32, edges 68 unchanged; build
  budget `header_ratio` measured 1.421 with ceiling 1.422, `public_headers` 567,
  `json_reach_share` 7.9 %, `json_direct_carriers` 16, `header_closure_over_50` 3.
  Re-run `--write`/check for idempotence and confirm `openspec validate --archived
  --strict` marks `2026-12-19-viewer-ui-convergence` valid while older frozen archives
  stay untouched.

## Workflow follow-up

- After this archive, the golden pane-list oracle and shared `PaneSpec`/process-time
  helpers exist. Do not start further shared UI extraction (frame loop, panel builders,
  harness) without a separate OpenSpec change and ADR following the ADR 0056 inventory
  decisions and revisit triggers.
- Record in ADR 0056 that `tools/support/ui` is not created; `tools/viewer-common` is the
  single shared viewer layer. Remaining roadmap debt (compile-surface wave 3, coverage
  and traceability debt) stays separate.
