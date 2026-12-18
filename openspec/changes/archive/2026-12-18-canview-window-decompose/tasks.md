# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). Do not mask failures with retries/filters or lower coverage/complexity floors.
Update comments/Doxygen on every added private UI header. This is a behavior-preserving
internal decomposition: no `include/`, `src/`, public-header, target, edge or spec changes.

## 0. Preconditions, baseline and prototype

- [x] 0.0 Confirm `synchro-header-compile-surface` is archived with all tasks `[x]`, the working
  tree contains only this change directory (or review-only files), and post-synchro facts match
  the expected baseline: `capabilities 196`, `requirements 1508`, `scenarios 4301`, `adrs 52`,
  `archived_changes 320`, `headers_total 620` (`567` public + `53` detail), `source_cpp 249`,
  `modules 19`, `cli_tools 20`; `quality/build-budget.tsv` has `public_headers 567`,
  `header_ratio 1.477`, `json_reach_share 7.9`, `header_closure_over_50 3`. Stop and coordinate
  if synchro is still active or the tree is dirty with unrelated changes.
- [x] 0.1 Record baseline measurements: `tools/nexigen-canview/ui/canview_window.cpp` **3 474
  lines / 3 251 NLOC / 189 functions / mean CCN 4.7**, tool production **10 847 NLOC / 807
  functions / mean CCN 3.1**, the single production function >12 (`load_decoded` 15 CCN at line
  2413), the existing test list and Xvfb output contracts, and canview coverage floor 89.2.
  Confirm `python3 cmake/check_complexity.py --threshold 15` is green at baseline.
- [x] 0.2 Prototype the split boundaries and internal declarations on scratch copies (do not
  commit scratch): verify `UiState` can be complete in one private header, every `canview_*`
  module compiles/links in the existing GUI target, `run_gui` and all UI scripts retain exact
  outputs, `load_decoded` helpers preserve offline/live precedence and CCN drops to ≤12, and no
  new symbol/include/target/edge changes reach `include/` or `src/`.

## 1. Private state header and UI modules

- [x] 1.1 Create `tools/nexigen-canview/ui/canview_ui_state.hpp` (private, not installed):
  move `UiState` and shared private types (`CanopenIngest`, `DecodedSelection`,
  `ClipboardHotkey`, etc.) field-for-field; declare cross-TU functions under
  `namespace nexigen::canview` (or private nested namespace) with clear Doxygen/file-purpose
  comments. Include complete types needed for `UiState`; no `static`/anonymous definitions that
  create duplicate symbols. Keep the public `canview_window.hpp` unchanged.
- [x] 1.2 Create `ui/canview_core.cpp` by moving verbatim signal/clock helpers, ingest/marker/
  overflow/mock code, view/CANopen initialization, offline/capture/overwrite restore, scripted
  model runners and `initialize` from lines 83-505 + 624-737; keep behavior and globals
  (`g_stop`, resource guards, script outputs) identical. Verify build and Xvfb smoke/views/focus/
  input/action scripts still match exact lines.
- [x] 1.3 Create `ui/canview_session.cpp` moving the import pipeline (lines 507-623) and session
  export helpers (lines 1927-2145) verbatim; preserve queue state, futures/atomics, export
  cancellation/decode/header selection, file paths and status/error strings. Verify session,
  import/export, actions and headless tests pass.
- [x] 1.4 Create `ui/canview_config_ui.cpp` moving toolbar/config/EDS/binding/minimap/filter/find/
  import panel/channels code (lines 741-1420) verbatim; ensure `PushID`/`SameLine`/window scopes
  stay inside the same functions and no helper loses its original state access. Verify UI
  config/filter/find/pane scripts and model tests pass.
- [x] 1.5 Create `ui/canview_trace_ui.cpp` moving trace table setup/cells/selection/tooltips/
  context/rows/controls and overwrite table controls/rows/draw (lines 1421-1926, 2146-2304)
  verbatim; preserve column widths/ordering, hover/selection state, context menu IDs and time/
  overwrite rendering. Verify `ui_views`, `ui_actions`, `ui_input`, `nexigen_canview_tests` pass.
- [x] 1.6 Create `ui/canview_views_ui.cpp` moving view/context/draw dispatch, frame/bit/CANopen
  tabs, inspector, export controls, status and heatmap (lines 2305-2848) verbatim; split
  `load_decoded` (15 CCN) into `load_offline_decoded` and `load_live_decoded` helpers with
  identical offline-first precedence, decoded source/status/hash-mismatch and summary
  completed-write lookup. Verify inspector/CANopen/heatmap/views tests and production CCN scan
  (`--threshold 12 tools/nexigen-canview`, all production functions ≤12; tests stay within hard
  15) pass.
- [x] 1.7 Create `ui/canview_modals_ui.cpp` moving clone/rename modal fields/actions and
  nav/clipboard hotkeys (lines 2849-3120) verbatim; preserve modal popup names, button strings,
  `PushID`/clipboard/scroll/focus semantics. Slim `ui/canview_window.cpp` to the entry/lifecycle/
  frame-loop responsibilities (lines 3122-3474, target ≤450 lines) including `run_gui`; remove
  moved helpers from it, keep `ui/canview_window.hpp` public API unchanged.

## 2. CMake, docs and ADR

- [x] 2.1 Update `tools/nexigen-canview/CMakeLists.txt` inside `if(NEXIGEN_CANVIEW_GUI)` to add
  the six new private `.cpp` files to `nexigen-canview` (existing target, include paths, link
  libraries and compile definitions unchanged). Confirm no GUI sources enter the headless
  `nexigen_canview_tests` target and verify GUI-on build plus GUI-off configure/build sanity.
- [x] 2.2 Add `docs/adr/0054-canview-window-decompose.md` (Accepted, 2026-12-18; check free
  number after synchro archive) with baseline/split map, before/after line/CCN/mean measurements,
  internal seam/API notes, behavior/coverage/matrix evidence, and explicit deferral of shared
  viewer-UI extraction. Update `docs/architecture.md` canview section, add the refinement note
  in `docs/agents/monitor-tool-recipe.md`, and add `CHANGELOG.md` entry. Confirm no public
  header/spec/traceability changes are needed and no stale mention says the UI is still one
  monolith if the doc describes internal layout.

## 3. Verification, evidence and archive

- [x] 3.1 Targeted verification (GUI COM build): run `nexigen_canview_tests`,
  `nexigen_canview_help`, `nexigen_canview_invalid_args`, all `nexigen_canview_headless_*`,
  `nexigen_canview_acceptance`, `nexigen_canview_exit_codes`, and Xvfb tests
  `nexigen_canview_ui_smoke`, `nexigen_canview_ui_splash`, `nexigen_canview_ui_scale`,
  `nexigen_canview_ui_actions`, `nexigen_canview_ui_views`, `nexigen_canview_ui_focus`,
  `nexigen_canview_graceful_shutdown`, `nexigen_canview_ui_input` with test names/scripts/
  expected output unchanged. Run `nexigen_configure_equivalence` in both COM and COM-free
  configured trees, `nexigen_viewer_duplication_gate`, and all static gates:
  `scripts/run-quality-gates.sh`, `check_complexity.py --threshold 15` (global green),
  production scan `check_complexity.py --threshold 12 tools/nexigen-canview` (all production
  functions ≤12; existing test functions within hard 15 excluded from production target),
  `check_public_surface` (567), `check_header_closure`/`check_build_budget` (unchanged),
  `check_layering`/`check_link_graph` (19/68/32 unchanged), `check_json_free`,
  `check_rtti_policy`, `check_header_prints`, `check_architecture_docs`,
  `check_traceability`, and `clang-format --dry-run --Werror` on touched files. Run
  `scripts/validate.sh --tier viewers -j 64` for the headless viewer suite and a GUI-on
  Debug/Release targeted build (`cmake -S . -B build-canview -G Ninja -DNEXIGEN_ENABLE_COM=ON
  -DNEXIGEN_BUILD_CANVIEW=ON -DNEXIGEN_CANVIEW_GUI=ON`; build `nexigen-canview` and
  `nexigen_canview_tests` with `-j 64`) that executes all `nexigen_canview_*` tests including
  the eight Xvfb scripts; record the exact configure commands and results.
- [x] 3.2 Run coverage tiers sequentially with `-j 64`: `scripts/validate.sh --tier coverage`
  and `scripts/validate.sh --tier coverage-com --j 64`; verify all configured module/total
  floors stay green. Because the stock coverage tiers leave optional viewers off, also configure
  a viewer-enabled COM coverage tree (or use the equivalent `--tier coverage-com`/viewer CI
  setting) with `NEXIGEN_BUILD_CANVIEW=ON` and run the `coverage` target to score the canview
  bucket; verify canview floor 89.2 stays green. If moved branches need assertions, extend
  existing tests without changing test names; never lower a floor.
- [x] 3.3 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
  (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including COM and COM-free, via
  `scripts/run-test-matrix.sh -j 64` on the final tree (all eight cells sequentially, no
  concurrent heavy jobs; note the canonical cells keep optional viewer GUI targets off, so the
  GUI-on targeted Xvfb run in 3.1 is the UI-script evidence). Record tested revision/date/host,
  exact command/environment, per-cell configure/build/ctest wall times and passed/failed/skipped
  totals with named skips, all eight `PASS` and zero failures in `design.md` "Recorded
  evidence" and `CHANGELOG.md`; do not commit generated logs/summary.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (no `include/`, `src/`, public
  headers, fixtures or unexpected files); run `openspec validate canview-window-decompose
  --strict`, `graphify update .`, archive the change, then
  `check_architecture_docs.py --root . --write`. Verify only expected facts changed relative to
  the post-synchro baseline: `adrs 52 -> 53`, `archived_changes 320 -> 321`; `requirements 1508`,
  `scenarios 4301`, `headers_total 620` (`567` public + `53` detail), `source_cpp 249`,
  `modules 19`, `cli_tools 20`, `capabilities 196` unchanged. Re-run `--write`/check mode for
  idempotence and verify `openspec validate --archived --strict` marks
  `2026-12-18-canview-window-decompose` valid (older frozen archives untouched).

## Workflow follow-up

- After this archive, apply `logview-window-decompose` (separate change/ADR/tasks; do not merge
  the two GUI decompositions). Do not extract `tools/support/ui`/viewer-common UI kit until the
  logview split and golden-pane coverage are in place; record that decision separately.
