# Design

## Context

See `proposal.md` for the motivation and baseline. Measured at artifact creation on the current
tree (2026-12-18; `synchro-header-compile-surface` is still in progress and must be archived
before applying this change):

- `tools/nexigen-canview/ui/canview_window.cpp`: **3 474 lines**, lizard **3 251 NLOC**, 189
  functions, mean CCN **4.7**; production tree `tools/nexigen-canview/` (excluding tests):
  **10 847 NLOC**, 807 functions, mean CCN **3.1**, no function > 15 (hard gate green).
  Production functions > 12: only `load_decoded` (15 CCN, 31 NLOC, line 2413).
- Existing UI header `tools/nexigen-canview/ui/canview_window.hpp` is 15 lines and exposes only
  `int run_gui(const CliOptions&, CanViewConfig&)`; `main.cpp` is its only production caller.
- `canview_window.cpp` structure (line ranges before split):
  - 83-208 signal/clock/channel helpers and `UiState`;
  - 209-505 ingest/marker/overflow/mock, view/CANopen init, offline/capture/overwrite restore;
  - 507-737 import pipeline, `initialize`, scripted model test functions (`script_actions`,
    `script_views`, `script_focus`, `script_input`, `run_model_script`);
  - 741-1420 toolbar/config/EDS/bindings/minimap/filter/find/import panel/channels;
  - 1421-1926 trace table/time cells/selection/context/rows/controls, plus overwrite table
    2146-2304;
  - 1927-2145 session export header/decode/enrichment/pump/selection;
  - 2305-2681 view/context/frame/bit/CANopen/inspector/export/status and 2682-2848 heatmap;
  - 2849-2961 clone/rename modals and 2962-3120 nav/clipboard hotkeys;
  - 3122-3474 window init/shutdown/frames, resource guard, layout, splash, workspace loop and
    `run_gui`.
- Existing behavioral coverage: `nexigen_canview_tests` (headless model/ring/config/session/
  views/capture/heatmap/time tests), CLI/headless/acceptance/exit-code tests and eight Xvfb
  scripted tests (`ui_smoke`, `ui_splash`, `ui_scale`, `ui_actions`, `ui_views`, `ui_focus`,
  `graceful_shutdown`, `ui_input`) with exact stdout assertions. `quality/ratchet.tsv` canview
  floor is 89.2 (no date), and logs/metrics/etc. remain untouched.
- Expected post-synchro archive baseline: facts `capabilities 196`, `requirements 1508`,
  `scenarios 4301`, `adrs 52`, `archived_changes 320`, `headers_total 620`,
  `headers_public 567`, `headers_detail 53`, `source_cpp 249`, `modules 19`, `cli_tools 20`;
  `quality/build-budget.tsv` `public_headers 567`, `header_ratio 1.477`, `json_reach_share 7.9`,
  `json_direct_carriers 16`, `header_closure_over_50 3`. This change adds no `include/nexigen`
  or `src/` file, so all those metrics except `adrs` and `archived_changes` stay fixed.

## Goals / Non-Goals

**Goals:**

- Split the canview GUI monolith into private, domain-focused UI translation units under
  `tools/nexigen-canview/ui/`, with `canview_window.cpp` reduced to a thin entry/lifecycle/frame
  loop target **≤ 450 lines** (from 3 474).
- Keep the public header, namespace/API (`run_gui`), CLI flags, exact Xvfb/headless outputs,
  CTest names, link dependencies, build gates and coverage floors unchanged.
- Split `load_decoded` (15 CCN) to ≤12 and make all production functions in
  `tools/nexigen-canview/` ≤12 without allowlisting complexity; hard gate remains ≤15.
- Record the private seam map, before/after line counts, CCN and verification evidence in ADR
  0054, and update architecture/recipe/changelog docs.

**Non-Goals:**

- No change to CAN/CANopen decoding, session format, heatmap math, capture/backend concurrency,
  allocation behavior, frame pacing, theme/splash assets or UI layout/order.
- No shared UI kit extraction into `tools/viewer-common` or unification with logview; that is a
  separate decision after both GUI decompositions and golden coverage exist.
- No public/installed header changes (`include/nexigen/**`), no `src/**` changes, no new
  module/rank/edge/target, no new CTest name or spec delta.
- Do not touch or depend on unarchived `synchro-header-compile-surface` files; wait until that
  change is archived and facts match the baseline above.
- Do not alter the test fixtures at 14–15 CCN (they remain under the hard gate 15); production
  functions are the ≤12 target.

## Decisions

### D1. Single private state/internal declaration header

Add `tools/nexigen-canview/ui/canview_ui_state.hpp` as a private header (not installed, never
included under `include/nexigen`). It contains:
- the complete `UiState` struct and shared private types (`CanopenIngest`, `DecodedSelection`,
  `ClipboardHotkey`, etc. as needed), moved field-for-field from the current anonymous namespace;
- declarations of cross-TU helpers and module entry points (`initialize`, `draw_*`, `pump_*`,
  `handle_*`, `workspace_*`, `observe_*`, `export_*`, etc.) under `namespace nexigen::canview`
  (or a tool-private nested namespace if needed to avoid anonymous-namespace names);
- no `static`/anonymous-namespace definitions that would duplicate symbols across TUs.
Keep function definitions in the `.cpp` modules; include only complete types required by
`UiState` and declarations. Add Doxygen/file-purpose comments to every new private header and
module. All shared module-level bodies remain semantically identical; only linkage and
cross-TU declarations are adjusted.

### D2. Domain module map and line budgets

Move code from `ui/canview_window.cpp` into these private files (grouping may be adjusted only
if a circular declaration appears, preserving the same responsibility split and behavior):

| File | Responsibility (current line source) | Target |
|---|---|---:|
| `ui/canview_ui_state.hpp` | `UiState`, shared types, internal declarations | private header |
| `ui/canview_core.cpp` | signal/clock helpers, ingest/marker/overflow/mock, view/CANopen init, offline/capture/overwrite restore, scripted model runners and `initialize` (83-505, 624-737) | ≤ 750 lines |
| `ui/canview_session.cpp` | import queue/apply/index/banner (507-623) + session export header/decode/enrich/pump/selection (1927-2145) | ≤ 450 lines |
| `ui/canview_config_ui.cpp` | toolbar/actions, configure/channel rows, EDS reload/binding form, minimap, filter/find controls, import panel (741-1420) | ≤ 750 lines |
| `ui/canview_trace_ui.cpp` | table setup/widths, trace cells/selection/tooltips/context/rows/controls, overwrite controls/rows/draw (1421-1926, 2146-2304) | ≤ 750 lines |
| `ui/canview_views_ui.cpp` | view/context/draw dispatch, frame/bit/CANopen tabs, inspector, export controls, status, heatmap (2305-2848) | ≤ 650 lines |
| `ui/canview_modals_ui.cpp` | clone/rename modals and nav/clipboard hotkeys (2849-3120) | ≤ 350 lines |
| `ui/canview_window.cpp` | public `run_gui`, window init/shutdown, frame begin/end, scale/layout path, splash/show, resource observation/pacing, layout build, workspace pump/draw/pace/loop, shutdown, finish (3122-3474) | ≤ 450 lines |

The exact line totals are targets, not an excuse to truncate behavior; if a helper split moves a
few lines across boundaries, keep the same domain ownership and record actual counts in ADR
0054. All moved code stays in the existing `nexigen::canview` namespace and keeps `NEXIGEN_
CANVIEW_GUI` conditional compilation.

### D3. `load_decoded` decomposition

Split the 15-CCN `load_decoded` (line 2413) into two private helpers with identical behavior:
1. `load_offline_decoded(state, seq)` — when `state.offline`, `seq` and `import_result` are
   present, perform the `offline_index` bounds lookup and `offline->decode(...)`, returning the
   decoded result/source/hash-mismatch when `source != OfflineDecodeSource::None`.
2. `load_live_decoded(state, record)` — when no offline decode exists, require non-null decoder
   and frame record, build optional `CompletedWrite` from the summary entry at `record->seq`, and
   call `decoder->present(...)`.
`load_decoded` calls the two helpers in the same offline-first order and returns the same
`DecodedSelection`. Preserve all null/optional guards, `co_map_epoch`, `summary` lookup and
`canopen_tab_available` checks. Verify the inspector/CANopen/bit paths with existing views and
CANopen tests; if coverage drops, extend existing test assertions without changing test names.
No other UI function exceeds 12; check production paths after the split.

### D4. CMake, tests and docs

- In `tools/nexigen-canview/CMakeLists.txt`, add the six private `.cpp` files to the existing
  `if(NEXIGEN_CANVIEW_GUI)` target sources (with `ui/canview_window.cpp`). Keep the model/com
  libraries, includes, compile definitions, link libraries and tests unchanged. No new target
  or CTest name; no headless dependency on GLFW/ImGui. Verify both GUI-on (`NEXIGEN_BUILD_CANVIEW=ON`,
  `NEXIGEN_CANVIEW_GUI=ON`, `NEXIGEN_ENABLE_COM=ON`) and GUI-off (build/compile sanity) still
  configure/build.
- Do not edit `include/`, `src/`, `tests/quality/fixtures/*` or `quality/*` unless a measured
  gate requires a factual update; viewer targets are excluded from configure baseline fixtures.
  If any unexpected fact/budget change occurs, stop and record it truthfully in ADR 0054 rather
  than hiding it.
- Add `docs/adr/0054-canview-window-decompose.md` (verify next free number after synchro is
  archived) with the baseline/split table, before/after line counts, CCN/mean measurements,
  behavior/coverage/matrix evidence and explicit note that shared UI unification is deferred.
  Update the canview paragraph in `docs/architecture.md` to name the private UI modules,
  add the refinement-log/recipe note in `docs/agents/monitor-tool-recipe.md`, and add the
  `CHANGELOG.md` entry. No OpenSpec spec delta or traceability row change is required because
  test names/capabilities are unchanged (`skip_specs: true`).

### D5. Verification, facts and archive

- Target build: configure a GUI COM canview tree and build `nexigen-canview` and
  `nexigen_canview_tests` with `-j 64`; run each changed domain through the existing ctest set:
  `nexigen_canview_tests`, `nexigen_canview_help`, `nexigen_canview_invalid_args`,
  `nexigen_canview_headless_*`, `nexigen_canview_acceptance`, `nexigen_canview_exit_codes`, and
  Xvfb tests `nexigen_canview_ui_smoke`, `_ui_splash`, `_ui_scale`, `_ui_actions`, `_ui_views`,
  `_ui_focus`, `_graceful_shutdown`, `_ui_input`. Keep test names, scripts and expected strings
  unchanged; no retries/filters to mask failures.
- Static gates: `python3 cmake/check_complexity.py --threshold 15` (global green, no new
  allowlist) and production scan `python3 cmake/check_complexity.py --threshold 12
  tools/nexigen-canview` (production functions ≤12; existing test functions at 14-15 are within
  the hard 15 gate and explicitly out of the production budget), `check_viewer_duplication.py`
  (no viewer-common copy), `check_public_surface.py` (567 public headers unchanged),
  `check_header_closure.py`/`check_build_budget.py` (budget values unchanged), `check_layering.py`
  and `check_link_graph.py` (19 modules/68 edges/32 targets unchanged), `check_json_free.py`,
  `check_rtti_policy.py`, `check_header_prints.py`, `check_architecture_docs.py`,
  `check_traceability.py`, `scripts/run-quality-gates.sh`, `clang-format --dry-run --Werror` on
  touched files.
- Coverage: run both tiers sequentially with `-j 64` (`scripts/validate.sh --tier coverage`,
  `scripts/validate.sh --tier coverage-com --j 64`) plus the headless viewer tier
  (`scripts/validate.sh --tier viewers -j 64`). Because the stock coverage tiers leave optional
  viewers off, also score the canview bucket in a viewer-enabled COM coverage tree
  (`NEXIGEN_BUILD_CANVIEW=ON`); canview floor stays 89.2 and all configured floors stay green.
  Moved code must retain coverage; add assertions inside existing tests only if a newly visible
  branch needs it (test names remain unchanged).
- Full matrix: run `scripts/run-test-matrix.sh -j 64` sequentially over the final tree (Debug,
  Release with `-O3 -march=native -flto` latency gates, TSan, ASan; COM and COM-free), record
  dates/host/commands/wall-times/passed/failed/skipped and zero failures in `design.md` "Recorded
  evidence" and `CHANGELOG.md`; do not commit generated logs.
- Archive after `synchro-header-compile-surface` is archived: inspect
  `git diff --name-status` for planned files only (no `include/`, `src/`, public headers or
  fixtures), run `openspec validate canview-window-decompose --strict`, `graphify update .`,
  archive, then `check_architecture_docs.py --root . --write` and verify facts:
  `adrs 52 -> 53`, `archived_changes 320 -> 321`; `requirements 1508`, `scenarios 4301`,
  `headers_total 620` (`567` public + `53` detail), `source_cpp 249`, `modules 19`, `cli_tools
  20`, `capabilities 196` unchanged. Run a second `--write`/check for idempotence.

## Recorded evidence

Filled by tasks 0.1/0.2 (baseline and prototype), 3.2 (coverage) and 3.3 (full
matrix); no generated logs/summaries are committed.

- **Revision/date/host:** base commit `3ce1cbf` + working tree changes, 2026-12-18,
  `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp` (Ubuntu, GCC 15.3,
  Ninja, `-j 64`; fresh builds used local `FETCHCONTENT_SOURCE_DIR_*` cache
  overrides because GitHub fetches were unavailable).
- **Baseline (HEAD before change):** `ui/canview_window.cpp` 3 474 lines / 3 251
  NLOC / 189 functions / mean CCN 4.7; production tree 10 847 NLOC / 807
  functions / mean CCN 3.1; only `load_decoded` (15 CCN, 31 NLOC) exceeded 12;
  `check_complexity.py --threshold 15` green; canview coverage floor 89.2.
- **After split:** 8 private UI files (header + 6 modules + window) total 3 784
  lines / 3 482 NLOC / 191 functions / mean CCN 4.6; `canview_window.cpp` 391
  lines / 355 NLOC / 22 functions / mean CCN 3.6; production tree 11 078 NLOC /
  809 functions / mean CCN 3.1. `load_decoded` split into `load_offline_decoded`
  (7 CCN), `load_live_decoded` (8 CCN), `load_decoded` (3 CCN). Production max
  CCN is 11; existing test functions at 14–15 remain under hard gate 15.
- **Targeted GUI COM build/tests:** configured `build-canview` with
  `-DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=ON
  -DCMAKE_BUILD_TYPE=Debug`; `cmake --build build-canview --target
  nexigen-canview nexigen_canview_tests -j 64` and all 19 `nexigen_canview_*`
  tests passed (100%, 0 failed, 9.94 s), including all eight Xvfb scripts.
  `nexigen_configure_equivalence` passed in COM (`build-canview`) and COM-free
  (`build-verify`); `scripts/validate.sh --tier viewers --j 64` passed
  (viewers build 22 s, ctest 1 s). Static gates: `scripts/run-quality-gates.sh`
  green, `clang-format --dry-run --Werror` clean on touched C++ files,
  production complexity scan has no production function >12 CCN;
  `build-budget.tsv` `header_ratio` ceiling lowered 1.477 → 1.454 (567/390)
  because six `tools/` TUs were added; all other facts unchanged.
- **Coverage:** `scripts/validate.sh --tier coverage --j 64` green: 50/50 tests, total 27 711/28 953 = 95.7%, tools 2 505/2 789 = 89.8%. `scripts/validate.sh --tier coverage-com --j 64` green: 129/129 tests, total 39 828/41 864 = 95.1%, tools 5 814/6 400 = 90.8%, synchro 1 214/1 264 = 96.0%. A viewer-enabled COM coverage tree (`-DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=OFF`, the headless viewers configuration) scored `canview` at 5 962/6 642 = 89.8% ≥ 89.2 floor with 141/141 tests passed (branch 2 239/3 181 = 70.4%); that auxiliary tree's aggregate is 46 037/48 756 = 94.4% because the viewer bucket enters the denominator outside the stock coverage-com scope (stock coverage-com stays 95.1% green; no floor lowered). With `NEXIGEN_CANVIEW_GUI=ON`, 150/150 tests also passed under instrumentation, but the coverage report rejects the pre-existing compile-only `tools/nexigen-canview/tests/implot_smoke.cpp` object (no gcov data), so the headless viewer configuration supplies the canview bucket score.
- **Full matrix:** all eight cells PASS with zero failures. `debug-nocom` 126 total / 124 passed / 0 failed / 2 skipped (`can_vcan_smoke`, `nexigen_install_surface_test`), configure 0.2 s / build 0.0 s / ctest 101.5 s / wall 102 s; `debug-com` 233 / 232 / 0 / 1 (`can_vcan_smoke`), 0.3 / 0.2 / 347.3 / 348 s; `release-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 94.9 / 95 s; `release-com` 233 / 232 / 0 / 1, 0.4 / 0.2 / 266.6 / 267 s; `tsan-nocom` 126 / 124 / 0 / 2, 0.3 / 0.0 / 213.3 / 214 s; `tsan-com` 233 / 232 / 0 / 1, 0.4 / 70.4 / 377.9 / 449 s; `asan-nocom` 126 / 124 / 0 / 2, 0.2 / 0.0 / 134.3 / 135 s; `asan-com` 233 / 232 / 0 / 1, 0.3 / 47.3 / 329.6 / 377 s. Earlier attempts hit two unrelated pre-existing flaky runs (`nexigen_logd_smoke` in release-com and a `nexigen_tracing_tests` timeout in tsan-nocom) that pass standalone and are not compiled from this change; the final canonical `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64` run above passed all eight cells.
