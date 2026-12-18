# ADR 0054 — Canview GUI window decomposition into private UI modules

- **Status:** Accepted
- **Date:** 2026-12-18
- **Scope:** `tools/nexigen-canview/ui/canview_window.cpp`, new private
  `tools/nexigen-canview/ui/canview_ui_state.hpp` and six private UI `.cpp`
  modules (`canview_core.cpp`, `canview_session.cpp`, `canview_config_ui.cpp`,
  `canview_trace_ui.cpp`, `canview_views_ui.cpp`, `canview_modals_ui.cpp`),
  `tools/nexigen-canview/CMakeLists.txt`, `quality/build-budget.tsv`,
  `docs/architecture.md`, `docs/agents/{monitor-tool-recipe.md,
  quality-gates.md}`, generated facts rows in `README.md` and
  `docs/project-{overview,overview-rus,brief}.md`, `CHANGELOG.md`
- **Change:** `openspec/changes/canview-window-decompose`
- **Specs:** none (`skip_specs: true`); behavior and capabilities unchanged
- **Gates:** all 19 `nexigen_canview_*` tests (including the eight Xvfb UI
  scripts), `nexigen_configure_equivalence` COM and COM-free,
  `nexigen_viewer_duplication_gate`, all static quality gates,
  `scripts/validate.sh --tier coverage`, `--tier coverage-com`, `--tier viewers`,
  the eight-cell `scripts/run-test-matrix.sh -j 64` matrix and the canview
  coverage bucket in a viewer-enabled COM tree

## Context and baseline

After `synchro-header-compile-surface` was archived, the canview GUI was the
largest remaining private UI translation unit:

- `tools/nexigen-canview/ui/canview_window.cpp`: **3 474 lines**, lizard
  **3 251 NLOC**, **189 functions**, mean CCN **4.7**, max CCN **15**
  (`load_decoded` at line 2413).
- Production tree `tools/nexigen-canview/` (including headers): **10 847 NLOC**,
  **807 functions**, mean CCN **3.1**, no function above the hard gate 15.
- Public surface: `ui/canview_window.hpp` is 15 lines and exposes only
  `int run_gui(const CliOptions&, CanViewConfig&)`; no `include/nexigen` or
  `src/` file changes are involved.
- Existing behavioral coverage: `nexigen_canview_tests`, CLI/headless/
  acceptance/exit-code tests and eight Xvfb scripted UI tests
  (`ui_smoke`, `ui_splash`, `ui_scale`, `ui_actions`, `ui_views`, `ui_focus`,
  `graceful_shutdown`, `ui_input`); canview coverage floor remains 89.2.

## Decision

Split the single anonymous-namespace UI implementation by UI domain, moving
bodies and comments verbatim behind one private state/declaration header.
`canview_window.hpp`, public namespaces, CLI flags, test names, scripts,
rendering order and exact scripted UI output remain unchanged.

### D1. Private shared state and declarations

`tools/nexigen-canview/ui/canview_ui_state.hpp` (private, not installed) holds
the complete `UiState` layout field-for-field and declares the cross-TU helpers
and module entry points in `namespace nexigen::canview`: signal/clock helpers,
`g_stop`, ingest/init/import/export seams, UI panel entry points, trace/overview
seams and modal/hotkey entry points. No public header is added and no installed
header includes it.

### D2. Domain module map and measurements

| File | Responsibility | Lines | NLOC | Functions | Mean CCN |
|---|---|---:|---:|---:|---:|
| `ui/canview_ui_state.hpp` | `UiState`, shared aliases, cross-TU declarations | 227 | 184 | 0 | 0.0 |
| `ui/canview_core.cpp` | signal/clock, ingest/marker/overflow/mock, view/CANopen init, offline/capture/overwrite restore, scripted runners, `initialize` | 473 | 434 | 26 | 4.7 |
| `ui/canview_session.cpp` | import queue/apply/index/banner, export header/decode/enrich/finish/pump/selection | 363 | 337 | 18 | 5.1 |
| `ui/canview_config_ui.cpp` | toolbar/actions, config/channel rows, EDS reload/binding form, minimap, filter/find controls, import panel | 717 | 676 | 35 | 5.0 |
| `ui/canview_trace_ui.cpp` | table setup/widths, trace cells/selection/tooltip/context/rows/controls, overwrite controls/rows/draw | 702 | 651 | 40 | 4.4 |
| `ui/canview_views_ui.cpp` | view/context/draw dispatch, frame/bit/CANopen tabs, inspector, export controls, status, heatmap | 601 | 562 | 31 | 5.2 |
| `ui/canview_modals_ui.cpp` | clone/rename modals, navigation/clipboard hotkeys | 310 | 283 | 19 | 4.4 |
| `ui/canview_window.cpp` | public `run_gui`, GLFW/ImGui lifecycle, dock layout, splash, resource pacing, workspace pump/draw/pace/loop | 391 | 355 | 22 | 3.6 |
| **Total (split UI)** | | **3 784** | **3 482** | **191** | **4.6** |

Before: `canview_window.cpp` 3 474 lines / 3 251 NLOC / 189 functions / mean
CCN 4.7. Production tree after the split: **11 078 NLOC**, **809 functions**,
mean CCN **3.1** (the delta is the private header and the two added
`load_decoded` phase helpers; no other production function exceeds the target).
`canview_window.cpp` is 391 lines, well under the 450-line target; every new
private module is within its line budget (`core` ≤750, `session` ≤450,
`config` ≤750, `trace` ≤750, `views` ≤650, `modals` ≤350).

### D3. `load_decoded` complexity split

`load_decoded` (15 CCN, 31 NLOC) was split without changing behavior:

- `load_offline_decoded` (7 CCN, 15 NLOC): offline/import-result presence,
  `offline_index` bounds lookup and `offline->decode(...)`, returning the
  decoded result/source/hash-mismatch when `source != OfflineDecodeSource::None`.
- `load_live_decoded` (8 CCN, 20 NLOC): non-null decoder/record/frame guard,
  optional `CompletedWrite` from the summary journal, and `decoder->present(...)`.
- `load_decoded` (3 CCN, 12 NLOC): offline-first precedence, then live decode
  only when no offline decode was produced.

All production functions in `tools/nexigen-canview/` are now ≤ 12 CCN (UI max
11); the hard gate remains 15 and the existing test functions at 14–15 CCN are
unchanged.

### D4. Build, docs and budget facts

- `tools/nexigen-canview/CMakeLists.txt` adds the six private `.cpp` files to
  the existing `nexigen-canview` target inside `if(NEXIGEN_CANVIEW_GUI)`. No new
  target, include directory, compile definition, link library, installed file or
  CTest name is added; headless `nexigen_canview_tests` and GUI-off builds do not
  compile the GUI modules.
- Adding six private `tools/` translation units changes the denominator of the
  reference `header_ratio` metric (`567 / 384 = 1.477` → `567 / 390 = 1.454`).
  The ceiling in `quality/build-budget.tsv` is lowered 1.477 → 1.454 with this
  ADR as the governing record, and `docs/agents/quality-gates.md` is updated.
  Other facts stay fixed: `public_headers` 567, `json_reach_share` 7.9 %,
  `json_direct_carriers` 16, `header_closure_over_50` 3, installed headers 620
  (567 public + 53 detail), `source_cpp` 249, modules 19, targets 32, edges 68.
- `docs/architecture.md` names the private UI modules in the canview section;
  `docs/agents/monitor-tool-recipe.md` records the split in its refinement log.
  No spec delta or traceability row changes are required.

### D5. Shared UI extraction remains deferred

This change does not create or move code into `tools/support/ui`, does not
touch `tools/viewer-common` or `logview`, and records no unification decision.
`logview-window-decompose` is a separate change; extracting a shared viewer UI
kit remains a separate, explicitly deferred decision once both GUI
decompositions and golden pane coverage exist.

## Recorded evidence

- **Tested revision:** `3ce1cbf` + working tree
- **Date / host:** 2026-12-18, `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp`
- **Targeted GUI COM Debug build:** configure with
  `cmake -S . -B build-canview -G Ninja -DNEXIGEN_ENABLE_COM=ON
  -DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=ON
  -DCMAKE_BUILD_TYPE=Debug` (offline `FETCHCONTENT_SOURCE_DIR_*` overrides
  pointed at the existing build tree cache) and build
  `nexigen-canview`, `nexigen_canview_tests` with `-j 64`; 19/19
  `nexigen_canview_*` tests passed in 9.94 s (including all eight Xvfb UI
  scripts), names/scripts/expected strings unchanged.
- **Configure equivalence:** `nexigen_configure_equivalence` passed in the COM
  GUI tree and in the COM-free tree; `scripts/validate.sh --tier viewers --j 64`
  passed (viewers build 22 s, viewer ctest 1 s).
- **Static gates:** `scripts/run-quality-gates.sh` green (complexity hard gate
  15, naming, result-value, safety traceability, ratchet, flake, traceability,
  vocabulary, build budget, definitions support, layering, architecture docs,
  detail privacy, link graph, JSON-free, header closure, COM dependencies,
  header prints, public surface, module namespace, viewer duplication, RTTI,
  JSON cycles, scenario map, JSON field vocabulary); `clang-format --dry-run
  --Werror` clean on all touched C++ files; production complexity scan shows no
  production function above 12 CCN (only the pre-existing test functions at
  14–15 remain under the hard gate 15).
- **Coverage:** `scripts/validate.sh --tier coverage --j 64` green: 50/50 tests, total 27 711/28 953 = 95.7%, tools 2 505/2 789 = 89.8%. `scripts/validate.sh --tier coverage-com --j 64` green: 129/129 tests, total 39 828/41 864 = 95.1%, tools 5 814/6 400 = 90.8%, synchro 1 214/1 264 = 96.0%. A viewer-enabled COM coverage tree (`-DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=OFF`, the headless viewers configuration) scored `canview` at 5 962/6 642 = 89.8% ≥ 89.2 floor with 141/141 tests passed (branch 2 239/3 181 = 70.4%); that auxiliary tree's aggregate is 46 037/48 756 = 94.4% because the viewer bucket enters the denominator outside the stock coverage-com scope (stock coverage-com stays 95.1% green; no floor lowered). With `NEXIGEN_CANVIEW_GUI=ON`, 150/150 tests also passed under instrumentation, but the coverage report rejects the pre-existing compile-only `tools/nexigen-canview/tests/implot_smoke.cpp` object (no gcov data), so the headless viewer configuration supplies the canview bucket score.
- **Full matrix:** all eight cells PASS with zero failures. `debug-nocom` 126 total / 124 passed / 0 failed / 2 skipped (`can_vcan_smoke`, `nexigen_install_surface_test`), configure 0.2 s / build 0.0 s / ctest 101.5 s / wall 102 s; `debug-com` 233 / 232 / 0 / 1 (`can_vcan_smoke`), 0.3 / 0.2 / 347.3 / 348 s; `release-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 94.9 / 95 s; `release-com` 233 / 232 / 0 / 1, 0.4 / 0.2 / 266.6 / 267 s; `tsan-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 213.3 / 214 s; `tsan-com` 233 / 232 / 0 / 1, 0.4 / 70.4 / 377.9 / 449 s; `asan-nocom` 126 / 124 / 0 / 2, 0.2 / 0.0 / 134.3 / 135 s; `asan-com` 233 / 232 / 0 / 1, 0.3 / 47.3 / 329.6 / 377 s. Earlier attempts hit two unrelated pre-existing flaky runs (`nexigen_logd_smoke` in release-com and a `nexigen_tracing_tests` timeout in tsan-nocom) that pass standalone and are not compiled from this change; the final canonical `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64` run above passed all eight cells.
- **Outcome:** behavior-preserving internal decomposition; no `include/`,
  `src/`, public header, CLI, target, edge or fixture changes; canview floor
  89.2 stays green and shared viewer-UI unification stays deferred.
