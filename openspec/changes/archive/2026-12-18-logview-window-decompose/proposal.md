# Proposal

## Why

`tools/nexigen-logview/ui/logview_window.cpp` is the second remaining GUI monolith after the
canview/compile-surface waves:

- **2 987 lines** in one private UI translation unit (lizard reports **2 531 NLOC / 126
  functions / mean CCN 5.1** for the file, while the whole logview production tree is **8 182
  NLOC / 622 functions / mean CCN 3.2**). The hard gate (>15) is green, but **six production
  UI functions exceed the recipe's target 12**: `draw_view_actions` (13), `draw_source_filter`
  (13), `draw_row_context_menu` (14), `draw_record_row` (14), `apply_table_scroll` (15),
  `handle_view_shortcuts` (15).
- Besides production drawing/lifecycle code (toolbar/controls, records table, inspector,
  minimap/status, modals, shortcuts, window init, splash and frame loop), the file embeds a
  large scripted UI-test harness (~1 270 lines): `--actions-test`, scripted input/menus,
  ViewTest checks/phases, focus-script functions and result printers. Production code and test
  machinery are interleaved in one anonymous namespace, making the file hard to navigate and
  making the UI test hooks hard to audit.
- Even outside the GUI file, the same tool has a small production complexity tail above 12:
  `history_source.cpp` `FrozenHistory::capture` (15), `export_writer.cpp` `ExportWriter::run`
  (15) and `write_record` (13), `filter.cpp` `FilterIndex::step_rebuild` (14), and
  `cli.cpp` `parse_numeric_option` (14). This change keeps the logview tool self-contained and
  closes that production tail explicitly in a separate task section, without changing model/CLI
  behavior or public contracts.
- The logview UI already has exact Xvfb output tests and headless model/transport suites. The
  GUI split is the next P3 GUI step after `canview-window-decompose`, and should not introduce
  the deferred shared UI kit or change any OpenSpec capability.

**Workspace note (artifact creation):** at creation time `synchro-header-compile-surface` is
still active in the working tree and `canview-window-decompose` is not yet applied. Apply this
change only **after** `canview-window-decompose` is archived and the tree is clean. Expected
post-canview baseline facts: `capabilities 196`, `requirements 1508`, `scenarios 4301`,
`adrs 53`, `archived_changes 321`, `headers_total 620` (`headers_public 567`,
`headers_detail 53`), `source_cpp 249`, `modules 19`, `cli_tools 20`; build budgets
`header_ratio 1.477`, `json_reach_share 7.9`, `header_closure_over_50 3`.

## What Changes

- **Private state/internal declaration header.** Add
  `tools/nexigen-logview/ui/logview_ui_state.hpp` (private, not installed): move `ViewUiState`,
  `UiState` field-for-field and common private UI types/declarations used across production
  modules and the scripted test module. Keep all symbols in the tool's private namespace;
  include complete types required by `UiState`; add clear Doxygen/file-purpose comments. No
  `include/nexigen` header changes.
- **Split production UI by domain under `tools/nexigen-logview/ui/`, moving bodies verbatim:**
  - `logview_controls.cpp`: `to_imgui`, view lookup helpers, rebuild helper, global toolbar and
    its actions/mode/counters/progress, sources panel, `NavIcon`/navigation controls/button,
    view badge/actions (split `draw_view_actions` to ≤12), level/text/source filters (split
    `draw_source_filter` to ≤12), find controls, time/rebuild progress/counters, local controls
    (approx. lines 169-745).
  - `logview_table.cpp`: previous-frame/select-row, table header/row delta, message cell, row
    tooltip/context menu (split to ≤12), row geometry/timestamp/app cells, record row (split to
    ≤12), table scroll (split `apply_table_scroll` to ≤12), pending window state/focus,
    records table and `draw_log_view`, selected delta (approx. lines 747-1180).
  - `logview_panels.cpp`: inspector, minimap, status and workspace panels (approx. lines
    1181-1329).
  - `logview_modals.cpp`: save, clone (header/options/hint/actions/modal), open and colors
    modals plus `draw_modals` dispatch (approx. lines 1330-1550).
  - `logview_window.cpp`: remains the public `run_ui` translation unit and owns GUI initialization/
    shutdown, default layout, frame model processing, shortcuts (split `handle_view_shortcuts`
    to ≤12), present frame, splash loading/drawing/phases, workspace frame assembly, pacing,
    window events, frame loop, early-exit/result orchestration and `run_ui` (target ≤650 lines).
  - `logview_ui_tests.cpp`: isolate the existing scripted UI-test harness behind the same
    flags and `UiOptions`: `run_ui_actions_test`, `run_actions_test`/`run_pre_gui_tests`,
    `splash_test_frame`, `inject_ui_input`, `drive_hover_phases`/`drive_message_menu`/
    `drive_record_menu`/`drive_input_script`, `drain_view_rebuilds`, `ViewTestChecks` and all
    view-test helpers/tables (`kViewTestSteps`, `drive_view_test`, report/print functions),
    focus input/phase functions/tables (`kFocusInput`, `kFocusSteps`, `update_focus_*`), and
    result predicates/printers. Keep it compiled into the GUI executable only and preserve
    every test name/flag/environment variable and exact printed line. Target ≤1 400 lines.
  Keep helper bodies, comments and `PushID`/`SameLine`/popup ordering verbatim when moving;
  keep output strings/format specifiers byte-identical. Confirm `ui/logview_window.hpp` and
  `run_ui`/`UiOptions` remain unchanged.
- **Close UI complexity headroom.** Split the six logview UI functions above to ≤12 by
  extracting focused helpers (per-action groups, per-menu-section helpers, scroll phase helpers,
  shortcut helper table/sequence). Preserve ImGui item/ID ordering, popup/modal strings, focus
  checks, selection/auto-scroll semantics and `shortcuts_allowed` gating.
- **Close non-UI production headroom in the same tool (explicit section).** Split the measured
  logview production functions >12: `FrozenHistory::capture` (15), `ExportWriter::run` (15),
  `ExportWriter::write_record` (13), `FilterIndex::step_rebuild` (14), `parse_numeric_option`
  (14). These are behavior-preserving helper/table splits with no public API/CLI text/JSON/byte
  format changes; existing headless, CLI and coverage tests must stay green. Target: every
  production function in `tools/nexigen-logview/` ≤12 CCN; existing test helpers at 14-15 stay
  within the hard gate 15 and are documented as out of the production target if left untouched.
- **CMake wiring.** Add the new production UI `.cpp` files and `ui/logview_ui_tests.cpp` only
  inside the existing `if(NEXIGEN_LOGVIEW_GUI)` block in `tools/nexigen-logview/CMakeLists.txt`
  (`NEXIGEN_LOGVIEW_APP_SOURCES`/`target_sources`). Do not compile GUI/test-harness sources into
  the headless `nexigen-logview` executable or `nexigen_logview_tests`; keep link libraries,
  include directories, compile definitions and all test target names unchanged. No new target,
  no fixture update expected (viewer targets are ignored by configure baseline); verify both
  `nexigen_configure_equivalence` modes and a GUI-off configure/build sanity check.
- **Docs/ADR.** Add `docs/adr/0055-logview-window-decompose.md` (verify next free number after
  canview; expected 0055) with baseline/split map, line/CCN/mean measurements, harness boundary,
  non-UI headroom disposition, behavior/coverage/matrix evidence and deferred shared-kit note.
  Update the logview section of `docs/architecture.md`, the monitor-tool recipe/refinement note
  and `CHANGELOG.md`. No spec delta/traceability change (`skip_specs: true`; test names and
  capabilities unchanged).
- **Verification.** Build GUI COM logview (and GUI-off sanity), run `nexigen_logview_tests`,
  `nexigen_logview_transport_tests`, all CLI/headless tests and all eight Xvfb tests unchanged
  (`ui_smoke`, `ui_offline_smoke`, `ui_actions`, `ui_scale`, `ui_input`, `ui_views`, `ui_focus`,
  `ui_splash`), `nexigen_configure_equivalence` both modes, static gates and production CCN
  target ≤12, both coverage tiers (logview floor 85.5 and other floors stay green), full
  sequential eight-cell matrix `scripts/run-test-matrix.sh -j 64`, then archive and refresh
  facts idempotently. Expected facts after this archive relative to after-canview baseline:
  `adrs 53 -> 54`, `archived_changes 321 -> 322`; `requirements 1508`, `scenarios 4301`,
  `headers_total 620` (`567` public + `53` detail), `source_cpp 249`, `modules 19`, `cli_tools
  20`, `capabilities 196` and target/edge counts unchanged.

## Capabilities

None. This is a behavior-preserving internal decomposition of the `nexigen-logview` GUI and a
separate production complexity-headroom cleanup in the same tool; it changes no OpenSpec
capability behavior, public header, CLI contract or registered test name. The change uses
`skip_specs: true`; existing logview specs and traceability rows remain unchanged.

## Impact

- **Files:** `tools/nexigen-logview/ui/logview_window.cpp` (slimmed), new private
  `tools/nexigen-logview/ui/logview_ui_state.hpp` and
  `tools/nexigen-logview/ui/{logview_controls,logview_table,logview_panels,logview_modals,
  logview_window,logview_ui_tests}.cpp`; non-UI complexity splits in
  `tools/nexigen-logview/model/{history_source,export_writer,filter}.cpp` and
  `tools/nexigen-logview/cli.cpp`; `tools/nexigen-logview/CMakeLists.txt`;
  `docs/adr/0055-logview-window-decompose.md`, `docs/architecture.md`,
  `docs/agents/monitor-tool-recipe.md`, `CHANGELOG.md`. No `include/nexigen/`, `src/` or test
  fixture changes; no new CTest name.
- **Gates:** `nexigen_logview_tests`, `nexigen_logview_transport_tests`, `nexigen_logview_help`,
  `nexigen_logview_invalid_args`, `nexigen_logview_ui_scale_cli`,
  `nexigen_logview_headless_mock`, `nexigen_logview_headless_offline`, all eight
  `nexigen_logview_ui_*` Xvfb tests, `nexigen_configure_equivalence`,
  `nexigen_viewer_duplication_gate`, `check_complexity.py` (global hard 15 and production
  ≤12 target), `check_public_surface` (567), `check_header_closure`/`check_build_budget`
  (unchanged), `check_layering`/`check_link_graph` (19/68/32 unchanged), `check_json_free`,
  `check_rtti_policy`, `check_header_prints`, `check_architecture_docs`, `check_traceability`,
  `scripts/run-quality-gates.sh`, coverage tiers (`logview` floor 85.5, `tools`/other floors),
  full eight-cell matrix, `openspec validate logview-window-decompose --strict`.
- **Performance / latency / memory:** no runtime behavior, timing, allocation, thread,
  transport/ring, serialization byte, UI layout/order or exit-code change; moved production
  bodies are verbatim and UI test harness remains compiled only into the GUI binary. Splitting
  into more private TUs changes compile-time decomposition only; no project build-budget metric
  changes because no `src/` or `include/nexigen` file is added.
- **Risk:** interleaved test hooks and production drawing share `UiState`; moving them naively
  can change screen ordering, IDs, layout persistence or test output. Mitigate with a single
  private state/declaration header, verbatim block movement in domain order, build + Xvfb smoke
  after each stage, exact stdout checks in all `ui_*` scripts and full sanitizer/coverage/matrix
  verification. Do not move shared UI into `tools/viewer-common` here; that remains a separate
  decision after both GUI decompositions and golden coverage.
