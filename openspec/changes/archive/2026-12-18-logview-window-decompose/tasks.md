# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). Do not mask failures with retries/filters or lower coverage/complexity floors.
Update comments/Doxygen on added private UI headers. This is behavior-preserving: no
`include/nexigen`, `src/`, public-header, target/edge or spec changes.

## 0. Preconditions, baseline and prototype

- [x] 0.0 Confirm `synchro-header-compile-surface` and `canview-window-decompose` are archived
  (`canview-window-decompose` last), the working tree contains only this change directory, and
  facts match the expected post-canview baseline: `capabilities 196`, `requirements 1508`,
  `scenarios 4301`, `adrs 53`, `archived_changes 321`, `headers_total 620` (`567` public + `53`
  detail), `source_cpp 249`, `modules 19`, `cli_tools 20`; `quality/build-budget.tsv`
  `public_headers 567`, `header_ratio 1.477`, `json_reach_share 7.9`, `header_closure_over_50 3`.
  Stop and coordinate if either predecessor is unarchived or the tree is dirty.
- [x] 0.1 Record baseline measurements: `tools/nexigen-logview/ui/logview_window.cpp`
  **2 987 lines / 2 531 NLOC / 126 functions / mean CCN 5.1**, production tree **8 182 NLOC /
  622 functions / mean CCN 3.2**; six UI production functions >12 (`draw_view_actions` 13,
  `draw_source_filter` 13, `draw_row_context_menu` 14, `draw_record_row` 14,
  `apply_table_scroll` 15, `handle_view_shortcuts` 15) and five non-UI production functions >12
  (`FrozenHistory::capture` 15, `ExportWriter::run` 15, `write_record` 13,
  `FilterIndex::step_rebuild` 14, `parse_numeric_option` 14); existing test functions 14-15
  within hard 15; logview coverage floor 85.5 and all existing test commands. Confirm global
  `check_complexity.py --threshold 15` green at baseline.
- [x] 0.2 Prototype private `logview_ui_state.hpp`/module boundaries and harness extraction on
  scratch copies (do not commit): verify `logview_window.hpp`/`run_ui` unchanged, all UI/test
  sources compile only in the GUI target, exact Xvfb output lines are preserved, production
  functions can be split to ≤12 without changing test names/flags, and headless build remains
  free of GUI/ImGui/GLFW TUs. Record planned line targets for ADR 0055.

## 1. Private state header and production UI split

- [x] 1.1 Create `tools/nexigen-logview/ui/logview_ui_state.hpp` (private, not installed): move
  `ViewUiState`, `UiState` field-for-field and shared private types/constants/declarations under
  the tool namespace; include complete needed types and add clear file/Doxygen comments. Keep
  `ui/logview_window.hpp` unchanged. Build GUI and verify no headless include dependency.
- [x] 1.2 Create `ui/logview_controls.cpp` moving controls/toolbar/sources/navigation/filters/
  find/time/progress/counters/local-control code (current lines 169-745) verbatim. Split
  `draw_view_actions` (13) and `draw_source_filter` (13) to ≤12 helpers preserving button order,
  popup IDs, `SameLine`/`PushID` scopes, labels, tooltips and status updates. Verify
  `ui_smoke`, `ui_views`, `ui_focus`, `ui_input`, `ui_actions` output.
- [x] 1.3 Create `ui/logview_table.cpp` moving table header/row/cells/tooltip/context/record row/
  scroll/pending-window/focus/records-table/log-view/selected-delta code (current lines
  747-1180) verbatim. Split `draw_row_context_menu` (14), `draw_record_row` (14) and
  `apply_table_scroll` (15) to ≤12 helpers; preserve menu item order, IDs, selection/context
  effects, scroll_target/auto-scroll semantics and row paint order. Verify model/views/input/
  focus scripts and `nexigen_logview_tests`.
- [x] 1.4 Create `ui/logview_panels.cpp` (current lines 1181-1329: inspector/minimap/status/
  workspace) and `ui/logview_modals.cpp` (current lines 1330-1550: save/clone/open/colors/modals
  dispatch) moving bodies verbatim; preserve popup/modal names, layout windows, inspector and
  status text. Verify views/splash/input/focus scripts.
- [x] 1.5 Create `ui/logview_window.cpp` (existing target file) as the public `run_ui` entry and
  production lifecycle/orchestration seam: GUI init/shutdown, default layout, model frame
  processing, shortcut handlers (split `handle_view_shortcuts` 15 to ≤12 preserving
  `shortcuts_allowed`, key order and actions), present frame, splash load/show/phase, workspace
  frame/frame loop/events, startup/result orchestration; target ≤650 lines. Remove moved
  production code from the monolith file and ensure all cross-TU helpers are declared in the
  private header.
- [x] 1.6 Create `ui/logview_ui_tests.cpp` isolating the scripted UI-test harness (test-only
  functions from lines 1554-2830: `run_ui_actions_test`, `run_actions_test`/`run_pre_gui_tests`,
  `splash_test_frame`, input/menu/hover scripts, ViewTest checks/helpers/tables, focus input/
  phase functions/tables, `print_*`/result predicates/`report_ui_result`). Preserve flags,
  environment variables, exact printf/fprintf strings, phase tables and exit codes. Keep test
  module compiled only into the GUI executable; do not add/rename CTest names.

## 2. UI production CCN close-out

- [x] 2.1 Verify and adjust helper splits for all six UI functions from tasks 1.2/1.3/1.5:
  `draw_view_actions`, `draw_source_filter`, `draw_row_context_menu`, `draw_record_row`,
  `apply_table_scroll`, `handle_view_shortcuts` are each ≤12 CCN with no complexity allowlist.
  Run production CCN scan over `tools/nexigen-logview` (excluding tests in the production
  budget) and record measured UI CCN values in ADR 0055.
- [x] 2.2 Confirm no behavior drift in scripted UI outputs after every split: `ui_smoke`,
  `ui_offline_smoke`, `ui_actions`, `ui_scale`, `ui_input`, `ui_views`, `ui_focus`, `ui_splash`
  pass with exact expected lines and unchanged test scripts. If any ImGui scope/order issue
  appears, fix/restructure the helper (do not weaken tests or reorder output).

## 3. Non-UI production complexity headroom (same tool, separate review section)

- [x] 3.1 Split `model/history_source.cpp` `FrozenHistory::capture` (15) into snapshot/selection
  phase helpers and `model/export_writer.cpp` `ExportWriter::run` (15) / `write_record` (13)
  into loop/formatting helpers; preserve frozen-history semantics, exported bytes, status/errors
  and flush behavior. Verify `nexigen_logview_tests` and export/import coverage.
- [x] 3.2 Split `model/filter.cpp` `FilterIndex::step_rebuild` (14) into evaluation/match/append
  helpers and `cli.cpp` `parse_numeric_option` (14) into validation/table helpers; preserve
  filter result order/rebuild completion, `--help`, invalid-value diagnostics, bounds and exit
  codes. Verify model/CLI tests. Target all production functions in `tools/nexigen-logview/`
  ≤12; record production mean (from 3.2) honestly in ADR 0055 (goal ≤3.0 if achieved; do not
  hide/allowlist if not).

## 4. CMake, docs, verification and archive

- [x] 4.1 Update `tools/nexigen-logview/CMakeLists.txt` inside `if(NEXIGEN_LOGVIEW_GUI)` to add
  the new production UI `.cpp` files and `ui/logview_ui_tests.cpp` to the existing
  `nexigen-logview` target (or `target_sources`). Keep headless `nexigen-logview` (GUI off) and
  `nexigen_logview_tests`/`nexigen_logview_transport_tests` free of GUI/test-harness sources;
  no new targets/include dirs/libs/definitions. Add ADR
  `docs/adr/0055-logview-window-decompose.md` (Accepted, 2026-12-18; verify next free number
  after canview archive) with baseline/split map, line/CCN/mean table, harness boundary, non-UI
  headroom disposition, coverage/matrix evidence and deferred shared-kit note. Update
  `docs/architecture.md` logview section, monitor-tool recipe refinement note and `CHANGELOG.md`.
- [x] 4.2 Targeted verification (GUI COM build): run `nexigen_logview_tests`,
  `nexigen_logview_transport_tests`, `nexigen_logview_help`, `nexigen_logview_invalid_args`,
  `nexigen_logview_ui_scale_cli`, `nexigen_logview_headless_mock`,
  `nexigen_logview_headless_offline`, and Xvfb tests `nexigen_logview_ui_smoke`,
  `nexigen_logview_ui_offline_smoke`, `nexigen_logview_ui_actions`, `nexigen_logview_ui_scale`,
  `nexigen_logview_ui_input`, `nexigen_logview_ui_views`, `nexigen_logview_ui_focus`,
  `nexigen_logview_ui_splash`; verify names/scripts/expected output unchanged. Run
  `nexigen_configure_equivalence` both modes, GUI-off configure/build sanity,
  `nexigen_viewer_duplication_gate`, and static gates: `scripts/run-quality-gates.sh`,
  `check_complexity.py --threshold 15` (global green), production scan `check_complexity.py
  --threshold 12 tools/nexigen-logview` (all production ≤12; test functions within hard 15
  documented), `check_public_surface` (567), `check_header_closure`/`check_build_budget`
  (unchanged), `check_layering`/`check_link_graph` (19/68/32 unchanged), `check_json_free`,
  `check_rtti_policy`, `check_header_prints`, `check_architecture_docs`, `check_traceability`,
  `clang-format --dry-run --Werror` on touched files. Run `scripts/validate.sh --tier viewers
  -j 64` for the headless viewer suite and a GUI-on Debug/Release targeted build
  (`cmake -S . -B build-logview -G Ninja -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_LOGVIEW=ON
  -DNEXIGEN_LOGVIEW_GUI=ON`; build `nexigen-logview`, `nexigen_logview_tests` and
  `nexigen_logview_transport_tests` with `-j 64`) that executes all `nexigen_logview_*` tests
  including the eight Xvfb scripts; record exact configure commands/results.
- [x] 4.3 Run coverage tiers sequentially with `-j 64`: `scripts/validate.sh --tier coverage`
  and `scripts/validate.sh --tier coverage-com --j 64`; verify all configured module/total
  floors stay green. Because the stock tiers leave optional viewers off, also configure a
  viewer-enabled COM coverage tree with `NEXIGEN_BUILD_LOGVIEW=ON` and run the `coverage` target
  to score the logview bucket; verify logview floor 85.5 stays green (extend existing tests only
  if needed; never lower a floor). Compile and pass 100% of unit/integration/CLI tests under
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64` including COM
  and COM-free via `scripts/run-test-matrix.sh -j 64` on the final tree (all eight cells
  sequentially; note the canonical cells keep optional viewer GUI targets off, so the GUI-on
  targeted Xvfb run is the UI-script evidence). Record tested revision/date/host, exact
  commands/environment, per-cell wall times/totals/skips, all eight `PASS`/zero failures in
  `design.md` "Recorded evidence" and `CHANGELOG.md`; do not commit generated logs/summary.
- [x] 4.4 Final archive after canview archive: inspect `git diff --name-status` for planned
  files only (no `include/`, `src/`, fixtures or unexpected files); run
  `openspec validate logview-window-decompose --strict`, `graphify update .`, archive, then
  `check_architecture_docs.py --root . --write`. Verify expected facts relative to post-canview
  baseline: `adrs 53 -> 54`, `archived_changes 321 -> 322`; `requirements 1508`, `scenarios
  4301`, `headers_total 620` (`567` public + `53` detail), `source_cpp 249`, `modules 19`,
  `cli_tools 20`, `capabilities 196` unchanged. Re-run `--write`/check for idempotence and
  confirm `openspec validate --archived --strict` marks
  `2026-12-18-logview-window-decompose` valid (frozen older incomplete archives untouched).

## Workflow follow-up

- After this archive, both GUI monoliths are decomposed. Shared viewer UI extraction / golden
  pane-list work remains a separate explicit decision (not part of this or the canview change);
  do not start it without its own change/ADR. Next roadmap item after P3 GUI work remains the
  `nexigen-hub` dashboard / product backlog per plan.
