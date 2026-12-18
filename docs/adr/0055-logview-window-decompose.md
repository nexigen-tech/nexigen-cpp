# ADR 0055 — Logview GUI window decomposition into private UI modules

- **Status:** Accepted
- **Date:** 2026-12-18
- **Scope:** `tools/nexigen-logview/ui/logview_window.cpp`, new private
  `tools/nexigen-logview/ui/logview_ui_state.hpp` and five private UI `.cpp`
  modules (`logview_controls.cpp`, `logview_table.cpp`, `logview_panels.cpp`,
  `logview_modals.cpp`, `logview_ui_tests.cpp`), non-UI complexity splits in
  `tools/nexigen-logview/model/{history_source,export_writer,filter}.cpp` and
  `tools/nexigen-logview/cli.cpp`, `tools/nexigen-logview/CMakeLists.txt`,
  `quality/build-budget.tsv`, `docs/architecture.md`,
  `docs/agents/{monitor-tool-recipe.md,quality-gates.md}`, generated facts rows
  in `README.md` and `docs/project-{overview,overview-rus,brief}.md`,
  `CHANGELOG.md`
- **Change:** `openspec/changes/logview-window-decompose`
- **Specs:** none (`skip_specs: true`); behavior and capabilities unchanged
- **Gates:** all 15 `nexigen_logview_*` tests (including the eight Xvfb UI
  scripts), `nexigen_configure_equivalence` COM and COM-free, GUI-off
  configure/build sanity, `nexigen_viewer_duplication_gate`, all static quality
  gates, `scripts/validate.sh --tier coverage`, `--tier coverage-com`,
  `--tier viewers`, the eight-cell `scripts/run-test-matrix.sh -j 64` matrix and
  the logview coverage bucket in a viewer-enabled COM coverage tree

## Context and baseline

After `synchro-header-compile-surface` and `canview-window-decompose` were
archived, the logview GUI was the last remaining private UI monolith:

- `tools/nexigen-logview/ui/logview_window.cpp`: **2 987 lines**, lizard
  **2 531 NLOC**, **126 functions**, mean CCN **5.1**, max CCN **15**
  (`apply_table_scroll` and `handle_view_shortcuts`).
- Production tree `tools/nexigen-logview/` (excluding `tests/`): **8 182 NLOC**,
  **622 functions**, mean CCN **3.2**; the hard gate (>15) was green, while six
  UI production functions and five non-UI production functions exceeded the
  target 12: `draw_view_actions` 13, `draw_source_filter` 13,
  `draw_row_context_menu` 14, `draw_record_row` 14, `apply_table_scroll` 15,
  `handle_view_shortcuts` 15, `FrozenHistory::capture` 15, `ExportWriter::run`
  15, `ExportWriter::write_record` 13, `FilterIndex::step_rebuild` 14,
  `parse_numeric_option` 14. Existing model-test helpers at 14–15 stay within
  the hard gate 15 and are untouched.
- Public surface: `ui/logview_window.hpp` is 39 lines and exposes only
  `UiOptions` and `run_ui`; no `include/nexigen` or `src/` file is involved.
- Existing coverage: one 1 770-line model test, 297-line transport test,
  CLI/headless tests and eight scripted Xvfb UI tests with exact stdout lines
  (`UI_ACTIONS`, `UI_INPUT`, `UI_VIEWS`, `UI_VIEWS_CHECKS`, `UI_FOCUS`,
  `UI_SPLASH`, `UI_SPLASH_WORKSPACE`, `UI_SCALE`); logview floor is 85.5.
- Post-canview baseline facts (measured, not assumed): capabilities 196,
  requirements 1 508, scenarios 4 301, ADRs 53, archived changes 321,
  installed headers 620 (567 public + 53 detail), `source_cpp` 249, modules
  19, CLI tools 20; build budget `public_headers` 567,
  `header_ratio` 1.454 (567/390), `json_reach_share` 7.9 %,
  `json_direct_carriers` 16, `header_closure_over_50` 3. The proposal's
  expected 1.477 preceded the canview archive's denominator change (ADR 0054).

## Decision

Split the single UI implementation by domain, moving bodies and comments
verbatim behind one private state/declaration header, and close the production
CCN tail in the same tool behind a separate task section. `logview_window.hpp`,
`UiOptions`, `run_ui`, CLI flags, test names, scripts, rendering order and exact
scripted UI output remain unchanged.

### D1. Private shared state and declarations

`tools/nexigen-logview/ui/logview_ui_state.hpp` (private, not installed) holds
`ViewUiState` and the complete `UiState` layout field-for-field, plus
cross-TU declarations in `namespace nexigen::logview`. It includes complete
types needed by `UiState` (ImGui types, capture stats/thread, model headers and
`ui_actions.hpp`) and keeps `logview_window.hpp` untouched. No installed header
includes it and the headless targets never include it.

### D2. Domain module map and measurements

| File | Responsibility | Lines | NLOC | Functions | Mean CCN | Target |
|---|---|---:|---:|---:|---:|---:|
| `ui/logview_ui_state.hpp` | `ViewUiState`, `UiState`, cross-TU declarations | 300 | 156 | 0 | 0.0 | private header |
| `ui/logview_controls.cpp` | toolbar/actions/mode/counters/progress, sources, navigation, view badge/actions, level/text/source filters, find/time/rebuild/counters/local controls | 629 | 526 | 34 | 3.8 | ≤650 |
| `ui/logview_table.cpp` | previous frame, select row, table header/row/cells/tooltip/context menu, record row, scroll, pending layout/focus, records table/log view, selected delta | 572 | 457 | 27 | 4.5 | ≤600 |
| `ui/logview_panels.cpp` | inspector, minimap, status, workspace | 160 | 150 | 4 | 8.0 | ≤250 |
| `ui/logview_modals.cpp` | save/clone/open/colors modals and dispatch | 231 | 203 | 9 | 5.4 | ≤300 |
| `ui/logview_ui_tests.cpp` | scripted actions/input/menu/view/focus/splash harness, phase tables, predicates and printers | 862 | 659 | 49 | 3.9 | ≤1 400 |
| `ui/logview_window.cpp` | public `run_ui`, GLFW/ImGui lifecycle, default layout, model frame, shortcut dispatch, present, splash phases, workspace frame loop, startup/result orchestration | 635 | 531 | 25 | 5.7 | ≤650 |
| **Total (split UI)** | | **3 389** | **2 682** | **148** | **4.5** | |

Before: `logview_window.cpp` 2 987 lines / 2 531 NLOC / 126 functions / mean
CCN 5.1. Production tree after the split (including the GUI-only test module):
**8 411 NLOC**, **660 functions**, mean CCN **3.0** (2 008 CCN / 660 functions
= 3.04); every production function is ≤ 12 CCN. `logview_window.cpp` is 635
lines within its 650-line target; every new private module is within its line
budget.

### D3. UI complexity splits

| Function | Before | After | Split |
|---|---:|---:|---|
| `draw_view_actions` | 13 | 1 | navigation, clone/save, bookmark/attention and clear-anchor helpers |
| `draw_source_filter` | 13 | 4 | popup entries, mask update, show/hide buttons and popup helpers |
| `draw_row_context_menu` | 14 | 2 | prepare, message-menu section, record-menu section and clipboard helpers |
| `draw_record_row` | 14 | 7 | selection cell, cell batch and delta-cell helpers |
| `apply_table_scroll` | 15 | 4 | manual-scroll detection and pending-row reveal helpers |
| `handle_view_shortcuts` | 15 | 2 | pause, anchor, navigation and selection helpers |

ImGui item order, `PushID`/`PopID`, `SameLine`, popup/modal strings, focus
checks, `shortcuts_allowed` gating and selection/auto-scroll semantics are
preserved; no complexity allowlist entries were added.

### D4. Non-UI production complexity headroom

| Function | Before | After | Split |
|---|---:|---:|---|
| `FrozenHistory::capture` | 15 | 5 | scope selection, record collection and budget trim helpers |
| `ExportWriter::run` | 15 | 9 | thread setup, header write and descriptor-close helpers |
| `ExportWriter::write_record` | 13 | 5 | JSONL, CSV and TXT line writers plus checked write helper |
| `FilterIndex::step_rebuild` | 14 | 6 | live/frozen chunk scan and live catch-up helpers |
| `parse_numeric_option` | 14 | 6 | memory/soak validation helpers and outcome helper |

Frozen-history semantics, exported bytes/status/error and flush behavior, filter
result order/rebuild completion, `--help`, invalid-argument diagnostics, numeric
bounds and exit codes are unchanged. All production functions in
`tools/nexigen-logview/` are now ≤ 12 CCN; the only functions above 12 in the
tool remain the pre-existing `tests/logview_model_test.cpp` `suite_filter` at 15
inside the hard gate.

### D5. Scripted UI harness boundary

`ui/logview_ui_tests.cpp` holds only test-only helpers, tables, printers and
result predicates moved from the former monolith: `run_ui_actions_test`,
`run_pre_gui_tests`, `run_actions_test`, `splash_test_frame`, input/menu/hover
scripts, ViewTest helpers/tables, focus input/phase functions/tables and
`report_ui_result`. Production `run_ui` calls the declared seams behind the
existing `UiOptions` flags; `logview_window.cpp` retains lifecycle,
orchestration, splash and frame-loop code. Every environment variable check
(`NEXIGEN_LOGVIEW_SPLASH_TEST_INPUT`, `_INGEST`, `_FAIL`), every
`printf`/`fprintf` format string and exit-code predicate is preserved. The
module is compiled only in the GUI branch and only linked into
`nexigen-logview`.

### D6. Build, docs and budget facts

- `tools/nexigen-logview/CMakeLists.txt` adds the five private `.cpp` modules
  (`logview_controls.cpp`, `logview_table.cpp`, `logview_panels.cpp`,
  `logview_modals.cpp`, `logview_ui_tests.cpp`) to
  `NEXIGEN_LOGVIEW_APP_SOURCES` inside `if(NEXIGEN_LOGVIEW_GUI)`. No new
  target, include directory, compile definition, link library, installed file
  or CTest name is added; headless and `nexigen_logview_tests` targets do not
  compile GUI or harness sources.
- Adding five `tools/` translation units lowers the reference `header_ratio`
  metric from `567 / 390 = 1.454` to `567 / 395 = 1.435`. The ceiling in
  `quality/build-budget.tsv` is lowered 1.454 → 1.436 (measured 1.435; the
  three-decimal ceiling is rounded up as in ADR 0054) with this ADR as the
  governing record, and `docs/agents/quality-gates.md` records the change. Other
  facts stay fixed: `public_headers` 567, `json_reach_share` 7.9 %,
  `json_direct_carriers` 16, `header_closure_over_50` 3, installed headers 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, targets 32, edges 68.
- `docs/architecture.md` names the private UI modules in the logview section,
  `docs/agents/monitor-tool-recipe.md` records the split in its refinement log
  and `CHANGELOG.md` records the change. No spec delta or traceability row
  change is required.

### D7. Shared UI extraction remains deferred

This change does not create or move code into `tools/support/ui` and does not
touch `tools/viewer-common` or canview. With both GUI monoliths decomposed,
extracting a shared viewer UI kit remains a separate, explicitly deferred
decision pending golden pane-list coverage.

## Recorded evidence

- **Tested revision:** `812eef3` + working tree
- **Date / host:** 2026-12-18,
  `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp` (32 physical cores / 64
  threads, 122 GiB RAM)
- **Targeted GUI COM Debug build:** configured a fresh `build-logview` with
  `cmake -S . -B build-logview -G Ninja -DCMAKE_BUILD_TYPE=Debug
  -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_LOGVIEW=ON
  -DNEXIGEN_LOGVIEW_GUI=ON` plus offline `FETCHCONTENT_SOURCE_DIR_*` overrides
  pointing at the existing local dependency checkouts; configure took 1.4 s.
  Built `nexigen-logview`, `nexigen_logview_tests` and
  `nexigen_logview_transport_tests` with `-j 64`; all 15 `nexigen_logview_*`
  tests passed in 5.37 s (including the eight Xvfb scripts: `ui_smoke`,
  `ui_offline_smoke`, `ui_actions`, `ui_scale`, `ui_input`, `ui_views`,
  `ui_focus`, `ui_splash`), names, scripts and expected output strings
  unchanged.
- **Configure equivalence / GUI-off sanity:** `nexigen_configure_equivalence`
  passed in the COM `build-logview` tree and in the reconfigured COM-free
  `build-verify` tree; `nexigen_viewer_duplication_gate` passed in
  `build-logview`. `scripts/validate.sh --tier viewers --j 64` passed with
  GUI-off logview/canview/videoview configuration (configure 0 s, build 3 s,
  ctest 2 s, 24/24 tests passed, including 7 headless logview tests) and
  `clang-format` clean over 206 files.
- **Static gates:** `scripts/run-quality-gates.sh` green (complexity hard gate
  15, naming, result-value, safety traceability, ratchet, flake, traceability,
  vocabulary, build budget, definitions support, layering, architecture docs,
  detail privacy, link graph, JSON-free, header closure, COM dependencies,
  header prints, public surface, module namespace, viewer duplication, RTTI,
  JSON cycles, scenario map, JSON field vocabulary);
  `clang-format --dry-run --Werror` clean on all touched C++ files. Production
  CCN scan excluding `tests/` (`lizard -C 12` over `tools/nexigen-logview/`)
  reports 0 warnings, **8 411 NLOC / 660 functions / mean CCN 3.0**; all
  production functions are ≤ 12. `check_complexity.py --threshold 12
  tools/nexigen-logview` over the whole directory reports only the pre-existing
  `tests/logview_model_test.cpp:179 suite_filter` at CCN 15, within the hard
  gate 15 and left untouched.
- **Coverage:** `scripts/validate.sh --tier coverage` green: 50/50 tests,
  total 27 711/28 952 = 95.7%, tools 2 505/2 789 = 89.8%. `scripts/validate.sh
  --tier coverage-com --j 64` (with `NEXIGEN_ICEORYX2_SOURCE_DIR` pointing at the
  local checkout) green: 129/129 tests, total 39 826/41 863 = 95.1%, tools
  5 814/6 400 = 90.8%, synchro 1 215/1 264 = 96.1%. A viewer-enabled COM
  coverage tree (`-DNEXIGEN_BUILD_LOGVIEW=ON -DNEXIGEN_LOGVIEW_GUI=OFF`,
  the headless viewers configuration) passed 137/137 tests and scored
  `logview` at 4 046/4 707 = 86.0% ≥ 85.5 floor (branch 1 596/2 457 = 65.0%);
  `tools` was 6 055/6 647 = 91.1% ≥ 90.8 floor. That auxiliary tree's aggregate
  is 44 113/46 819 = 94.2% below the 95.0 total floor because the viewer bucket
  enters the denominator outside the stock `coverage-com` scope (stock
  coverage-com stays 95.1% green; no floor was lowered).
- **Full matrix:** all eight cells PASS with zero failures
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`).
  `debug-nocom` 126 total / 124 passed / 0 failed / 2 skipped
  (`can_vcan_smoke`, `nexigen_install_surface_test`), configure 0.2 s / build
  0.0 s / ctest 103.5 s / wall 104 s; `debug-com` 233 / 232 / 0 / 1
  (`can_vcan_smoke`), 0.3 / 36.1 / 270.6 / 307 s; `release-nocom` 126 / 124 /
  0 / 2, 0.3 / 0.0 / 94.9 / 95 s; `release-com` 233 / 232 / 0 / 1,
  0.4 / 53.0 / 261.5 / 315 s; `tsan-nocom` 126 / 124 / 0 / 2,
  0.3 / 0.0 / 176.4 / 177 s; `tsan-com` 233 / 232 / 0 / 1,
  0.4 / 70.6 / 324.8 / 396 s; `asan-nocom` 126 / 124 / 0 / 2,
  0.2 / 0.0 / 168.2 / 168 s; `asan-com` 233 / 232 / 0 / 1,
  0.3 / 46.8 / 314.8 / 362 s. The canonical cells keep the optional viewer GUI
  targets off, so the GUI-on targeted Xvfb run above supplies the UI-script
  evidence. No generated logs or summary files are committed.
- **Outcome:** behavior-preserving internal decomposition; no `include/`,
  `src/`, public header, CLI, target, edge or fixture changes; logview floor
  85.5 stays green and shared viewer-UI unification stays deferred.
