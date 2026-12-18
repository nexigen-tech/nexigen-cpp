# Design

## Context

See `proposal.md` — Why. Measured at artifact creation on the current tree (2026-12-18;
`synchro-header-compile-surface` is still in progress and `canview-window-decompose` is the
next change, so apply this only after both are archived):

- `tools/nexigen-logview/ui/logview_window.cpp`: **2 987 lines**; lizard reports **2 531 NLOC /
  126 functions / mean CCN 5.1** for this file. Production tree `tools/nexigen-logview/`
  (excluding tests): **8 182 NLOC / 622 functions / mean CCN 3.2**, hard gate >15 green.
- Production functions >12 (lizard, production scan):
  - `ui/logview_window.cpp`: `draw_view_actions` 13 (line 507), `draw_source_filter` 13 (599),
    `draw_row_context_menu` 14 (861), `draw_record_row` 14 (961), `apply_table_scroll` 15
    (1034), `handle_view_shortcuts` 15 (1742);
  - `model/history_source.cpp`: `FrozenHistory::capture` 15 (line 23);
  - `model/export_writer.cpp`: `ExportWriter::run` 15 (192), `write_record` 13 (242);
  - `model/filter.cpp`: `FilterIndex::step_rebuild` 14 (86);
  - `cli.cpp`: `parse_numeric_option` 14 (134).
  Existing test functions at 14-15 (`suite_filter` 15, `assert_paused_clone` 12 etc.) stay
  within the hard gate 15; only production functions are targeted to ≤12 (same production/test
  budget distinction used by `2026-12-05-decompose-canview-ccn`).
- Existing UI structure in `logview_window.cpp`:
  - 50-168: `ViewUiState`/`UiState` and small helpers;
  - 169-745: toolbar/global toolbar/sources/navigation/filter/find/time/progress/counters/local
    controls;
  - 747-1180: table header/cells/tooltips/context/record row/scroll/pending layout/focus/
    records table/log view;
  - 1181-1329: inspector/minimap/status/workspace; 1330-1550: modals;
  - 1554-2330: `run_ui_actions_test` plus scripted input/menu/ViewTest harness;
  - 1579-1793: `init_gui`, `shutdown_gui`, default layout, model frame processing, shortcut
    handlers, `present_frame`; 1795-1850 `splash_test_frame`/`run_splash`;
  - 2331-2830: focus-script phases/helpers and result printers, with production splash/lifecycle
    helpers mixed at 2352-2541; 2824-2987 workspace frame/frame loop/`run_ui`.
- Existing contracts: `ui/logview_window.hpp` (39 lines) exposes `UiOptions` and `run_ui`;
  `main.cpp` calls it; 1 770-line model test and 297-line transport test; 8 scripted Xvfb
  tests with exact stdout lines (`UI_ACTIONS`, `UI_INPUT`, `UI_VIEWS`, `UI_VIEWS_CHECKS`,
  `UI_FOCUS`, `UI_SPLASH`, `UI_SPLASH_WORKSPACE`, `UI_SCALE`). `quality/ratchet.tsv` logview
  floor is 85.5 (dated target 88.0 by 2027-03-31).
- Expected post-canview archive baseline: facts `capabilities 196`, `requirements 1508`,
  `scenarios 4301`, `adrs 53`, `archived_changes 321`, `headers_total 620`
  (`headers_public 567`, `headers_detail 53`), `source_cpp 249`, `modules 19`,
  `cli_tools 20`; build budget `public_headers 567`, `header_ratio 1.477`, `json_reach_share 7.9`,
  `json_direct_carriers 16`, `header_closure_over_50 3`. This change adds no `include/nexigen` or
  `src/` files, so only `adrs`/`archived_changes` move after archive.

## Goals / Non-Goals

**Goals:**

- Decompose `logview_window.cpp` into private, domain-focused UI modules and a separate
  scripted UI-test module while preserving `run_ui`, `UiOptions`, CLI flags, exact Xvfb/headless
  output and all registered test names.
- Split the six production UI functions >12 to ≤12, preserving ImGui ordering/IDs/popups and
  input/scroll behavior; close the four non-UI production functions >12 in the same tool in a
  separate, clearly reviewable task section (target all production functions ≤12).
- Keep headless builds/tests free of GUI/GLFW/ImGui and test-harness sources; no new target,
  installed header, fixture row or spec delta.
- Record split map, line/CCN/mean and verification evidence in ADR 0055 and docs.

**Non-Goals:**

- No change to logview model semantics, ring/buffer/capture/import/export formats, bytes,
  error text, timestamps, color/level styling, layout persistence, frame timing, theme/splash
  assets or output strings.
- No shared `tools/support/ui/`, `tools/viewer-common` extraction or canview unification; that
  is deferred to a separate decision after both GUI decompositions and golden coverage.
- No changes to `include/nexigen/**`, `src/**`, CTest target/name set, `quality/*` thresholds,
  fixtures or archived changes. Do not touch canview/synchro files.
- Do not modify existing test functions at 14-15 CCN unless a production-extracted helper
  requires a test; production target is ≤12 and hard gate remains 15.

## Decisions

### D1. Private state/interface header

Add `tools/nexigen-logview/ui/logview_ui_state.hpp` (private, not installed) containing:
- `ViewUiState`, `UiState`, shared private helper types/constants and cross-TU declarations
  under the tool namespace;
- complete includes required by `UiState` (so every module has the same layout and destructor
  semantics), with clear Doxygen/file-purpose comments;
- no duplicate `static`/anonymous definitions. Production and the scripted test module include
  this header; the public `logview_window.hpp` stays untouched.

### D2. Production split map and targets

| File | Responsibility (moved verbatim from current lines) | Target |
|---|---|---:|
| `ui/logview_ui_state.hpp` | `ViewUiState`, `UiState`, shared private types/declarations | private header |
| `ui/logview_controls.cpp` | toolbar actions/mode/counters/progress, sources, navigation icon/button/controls, view badge/actions, level/text/source filter, find/time/rebuild/counters/local controls (169-745) | ≤650 lines |
| `ui/logview_table.cpp` | previous frame/select row, table header/row delta/message cell/tooltips/context/capture rect/timestamp/app columns/record row, table scroll, pending window/focus, records table/log view/selected delta (747-1180) | ≤600 lines |
| `ui/logview_panels.cpp` | inspector, minimap, status, workspace (1181-1329) | ≤250 lines |
| `ui/logview_modals.cpp` | save/clone/open/colors modals and modal dispatch (1330-1550) | ≤300 lines |
| `ui/logview_ui_tests.cpp` | scripted test harness: actions/view/focus/splash test helpers, input/menu/hover scripts, ViewTest checks/phases/tables, focus input/phase/tables, result predicates/printers (test-only functions from 1554-2830) | ≤1 400 lines |
| `ui/logview_window.cpp` | public `run_ui`, GUI init/shutdown, default layout, model frame processing, shortcut dispatch, present frame, splash load/show/phase, workspace frame/frame loop/events, startup/result orchestration (remaining production) | ≤650 lines |

Exact line counts are targets; record actual before/after counts in ADR 0055. Keep all moved
blocks in the existing `nexigen::logview` namespace and inside `if(NEXIGEN_LOGVIEW_GUI)` build
sources. Any helper shared by production and the test module is declared in
`logview_ui_state.hpp`; no test-only code may be included in headless targets.

### D3. UI complexity splits (all to ≤12 CCN)

- `draw_view_actions` (13): split into focused helpers for navigation/clone/bookmark/export
  action groups; preserve item order, `SameLine`/`PushID` scope and enabled/disabled conditions.
- `draw_source_filter` (13): split popup/source-selection rendering from mask update/status
  logic; preserve popup ID/order, auto-open behavior and exact labels/tooltips.
- `draw_row_context_menu` (14): split message/record menu sections and action dispatch; preserve
  menu order, IDs, enablement and clipboard/selection effects.
- `draw_record_row` (14): split row background/selection/capture rect, cells and context/tooltip
  handling; keep every `PushID`/`PopID` and `SameLine` pair balanced in the same call order.
- `apply_table_scroll` (15): split scroll target/selection/auto-scroll decision from application;
  preserve `ViewScrollState::scroll_to` consumption and auto-scroll side effects.
- `handle_view_shortcuts` (15): split shortcut groups (pause/time/anchor, navigation, select-all,
  find-focus) into a fixed helper sequence or descriptor table; preserve `shortcuts_allowed`
  focus/text-input gate, key order and exact action behavior.

No allowlist entries. Verify exact scripted output lines unchanged.

### D4. Scripted UI harness isolation

Move only test-only helpers/printers/tables into `ui/logview_ui_tests.cpp`; keep production
lifecycle and drawing in production files. `run_ui`, `draw_workspace_frame`, `run_frame_loop`,
`run_splash_phase`, `run_actions_test` call declared test functions behind the existing
`UiOptions` flags. Preserve every environment variable check
(`NEXIGEN_LOGVIEW_SPLASH_TEST_INPUT`, `_INGEST`, `_FAIL`), every `std::printf`/`std::fprintf`
format string and exit-code predicate. Do not add/remove/rename CTest names or test scripts.
The test module is compiled only in the GUI branch and only linked into the `nexigen-logview`
executable.

### D5. Non-UI production complexity headroom (same tool, separate tasks)

Split the measured production functions >12 outside `ui/` while preserving behavior and public
API:
- `model/history_source.cpp` `FrozenHistory::capture` (15) into snapshot/selection phase helpers;
- `model/export_writer.cpp` `ExportWriter::run` (15) and `write_record` (13) into loop/phase and
  record-formatting helpers, preserving output bytes/status/error and flush behavior;
- `model/filter.cpp` `FilterIndex::step_rebuild` (14) into evaluation/match/append phases,
  preserving filter result order and rebuild completion semantics;
- `cli.cpp` `parse_numeric_option` (14) into flag/value validation helpers or a small table;
  preserve `--help`, invalid-argument diagnostics, exit codes and numeric bounds.
Keep these changes in a separate task section/commit from the GUI moves so review can verify
the GUI split independently. Target all logview production functions ≤12; document remaining
test-function CCN (within hard 15) in ADR 0055. If the measured production mean remains above
3.0, record both before/after values honestly rather than hiding or allowlisting.

### D6. CMake, docs and archive

- Add new `.cpp` files to the existing `if(NEXIGEN_LOGVIEW_GUI)` block in
  `tools/nexigen-logview/CMakeLists.txt` (existing `nexigen-logview` target; headless target
  still only `main.cpp`/`cli.cpp`/`headless.cpp` when GUI off). No new include dirs/libraries/
  definitions; no fixture row expected because viewer targets are excluded from configure
  baseline. Verify `nexigen_configure_equivalence` COM/COM-free and GUI-off build sanity.
- Add `docs/adr/0055-logview-window-decompose.md` (verify next free number after canview
  archives; expected 0055), update `docs/architecture.md` logview section, add recipe refinement
  note in `docs/agents/monitor-tool-recipe.md` and `CHANGELOG.md`. No spec deltas/traceability
  edits (`skip_specs: true`; same test names/capabilities).
- After verification/archive, refresh facts and verify expected deltas relative to post-canview
  baseline: `adrs 53 -> 54`, `archived_changes 321 -> 322`; `requirements 1508`, `scenarios
  4301`, `headers_total 620` (`567` public + `53` detail), `source_cpp 249`, `modules 19`,
  `cli_tools 20`, `capabilities 196` and target/edge counts unchanged.

### D7. Verification plan

- Targeted build/tests in GUI COM mode: `nexigen_logview_tests`,
  `nexigen_logview_transport_tests`, `nexigen_logview_help`, `nexigen_logview_invalid_args`,
  `nexigen_logview_ui_scale_cli`, `nexigen_logview_headless_mock`,
  `nexigen_logview_headless_offline`, and Xvfb tests `nexigen_logview_ui_smoke`,
  `_ui_offline_smoke`, `_ui_actions`, `_ui_scale`, `_ui_input`, `_ui_views`, `_ui_focus`,
  `_ui_splash`, with unchanged names/scripts/outputs. Run `nexigen_configure_equivalence` in
  both modes, GUI-off configure/build sanity, and all static gates (`run-quality-gates.sh`,
  complexity hard 15 + production ≤12, `check_viewer_duplication`, `check_public_surface`,
  `check_header_closure`/`check_build_budget` unchanged, `check_layering`/`check_link_graph`,
  `check_json_free`, `check_rtti_policy`, `check_header_prints`, `check_architecture_docs`,
  `check_traceability`, `clang-format --dry-run --Werror`).
- Coverage tiers sequentially with `-j 64`: `scripts/validate.sh --tier coverage` and
  `scripts/validate.sh --tier coverage-com --j 64`, plus `scripts/validate.sh --tier viewers
  -j 64` for headless viewer tests. Because the stock tiers leave optional viewers off, score
  the logview bucket in a viewer-enabled COM coverage tree (`NEXIGEN_BUILD_LOGVIEW=ON`); logview
  floor 85.5 and all configured floors stay green. Extend existing tests only if needed; never
  lower a floor or rename tests.
- Full matrix sequentially `scripts/run-test-matrix.sh -j 64` on the final tree (eight cells,
  Debug/Release/TSan/ASan × COM/COM-free with release `-O3 -march=native -flto` latency gates;
  the canonical cells leave optional viewer GUI targets off, so the GUI-on targeted Xvfb run is
  the UI-script evidence); record all `PASS`, zero failures, wall-times/totals/skips in
  `design.md` "Recorded evidence" and `CHANGELOG.md`; do not commit logs.
- Final archive: after `canview-window-decompose` is archived, inspect
  `git diff --name-status` for planned files only (no `include/`, `src/`, fixtures or unexpected
  files), run `openspec validate logview-window-decompose --strict`, `graphify update .`,
  archive, then `check_architecture_docs.py --root . --write` and verify idempotence + archived
  change valid (older frozen archives untouched).

## Recorded evidence

- **Tested revision / date / host:** `812eef3` + working tree, 2026-12-18,
  `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp` (32 cores / 64
  threads, 122 GiB RAM). No generated logs or summaries are committed.
- **Baseline (task 0.1):** `ui/logview_window.cpp` 2 987 lines / 2 531 NLOC /
  126 functions / mean CCN 5.1 / max 15; production tree 8 182 NLOC / 622
  functions / mean CCN 3.2; six UI production functions >12 and five non-UI
  production functions >12; existing model-test `suite_filter` 15 stays inside
  the hard gate 15; logview coverage floor 85.5.
- **After split (tasks 1.x-3.x):** `ui/logview_window.cpp` 635 lines;
  `ui/logview_ui_state.hpp` 300 lines; `ui/logview_controls.cpp` 629;
  `ui/logview_table.cpp` 572; `ui/logview_panels.cpp` 160;
  `ui/logview_modals.cpp` 231; `ui/logview_ui_tests.cpp` 862. Split UI total
  3 389 lines / 2 682 NLOC / 148 functions / mean CCN 4.5. Production tree
  8 411 NLOC / 660 functions / mean CCN 3.0 (2 008 CCN / 660 = 3.04), every
  production function ≤12 CCN. UI CCN: `draw_view_actions` 13→1,
  `draw_source_filter` 13→4, `draw_row_context_menu` 14→2,
  `draw_record_row` 14→7, `apply_table_scroll` 15→4,
  `handle_view_shortcuts` 15→2. Non-UI CCN: `FrozenHistory::capture` 15→5,
  `ExportWriter::run` 15→9, `ExportWriter::write_record` 13→5,
  `FilterIndex::step_rebuild` 14→6, `parse_numeric_option` 14→6.
- **Targeted GUI COM Debug build / tests (task 4.2):** configured fresh
  `build-logview` with `cmake -S . -B build-logview -G Ninja
  -DCMAKE_BUILD_TYPE=Debug -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_LOGVIEW=ON
  -DNEXIGEN_LOGVIEW_GUI=ON` plus offline `FETCHCONTENT_SOURCE_DIR_*`
  overrides; built `nexigen-logview`, `nexigen_logview_tests` and
  `nexigen_logview_transport_tests` with `-j 64`; all 15
  `nexigen_logview_*` tests (including all eight Xvfb scripts) passed in
  5.37 s with unchanged names/scripts/expected output. Configure equivalence
  passed in COM (`build-logview`) and COM-free (`build-verify`) trees;
  `nexigen_viewer_duplication_gate` passed; `scripts/validate.sh --tier
  viewers --j 64` green (24/24 tests, GUI-off viewers); `scripts/run-quality-gates.sh`
  green; `clang-format --dry-run --Werror` clean on touched files.
- **Coverage (task 4.3):** `scripts/validate.sh --tier coverage` green:
  50/50 tests, total 27 711/28 952 = 95.7%, tools 2 505/2 789 = 89.8%.
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com --j 64`
  green: 129/129 tests, total 39 826/41 863 = 95.1%, tools 5 814/6 400 = 90.8%,
  synchro 1 215/1 264 = 96.1%. Viewer-enabled COM coverage tree
  (`-DNEXIGEN_BUILD_LOGVIEW=ON -DNEXIGEN_LOGVIEW_GUI=OFF`): 137/137 tests,
  `logview` 4 046/4 707 = 86.0% ≥ 85.5 floor (branch 1 596/2 457 = 65.0%),
  `tools` 6 055/6 647 = 91.1% ≥ 90.8 floor; aggregate 44 113/46 819 = 94.2%
  below the stock 95.0 total floor because the viewer bucket is outside the
  stock coverage-com scope (stock coverage-com remains 95.1% green; no floor
  lowered).
- **Full matrix (task 4.3):** `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`
  — all eight cells PASS, zero failures:
  `debug-nocom` 126 total / 124 passed / 0 failed / 2 skipped, wall 104 s
  (configure 0.2 / build 0.0 / ctest 103.5);
  `debug-com` 233 / 232 / 0 / 1, wall 307 s (0.3 / 36.1 / 270.6);
  `release-nocom` 126 / 124 / 0 / 2, wall 95 s (0.3 / 0.0 / 94.9);
  `release-com` 233 / 232 / 0 / 1, wall 315 s (0.4 / 53.0 / 261.5);
  `tsan-nocom` 126 / 124 / 0 / 2, wall 177 s (0.3 / 0.0 / 176.4);
  `tsan-com` 233 / 232 / 0 / 1, wall 396 s (0.4 / 70.6 / 324.8);
  `asan-nocom` 126 / 124 / 0 / 2, wall 168 s (0.2 / 0.0 / 168.2);
  `asan-com` 233 / 232 / 0 / 1, wall 362 s (0.3 / 46.8 / 314.8).
  Skipped tests: `can_vcan_smoke` everywhere plus
  `nexigen_install_surface_test` in COM-free cells.
