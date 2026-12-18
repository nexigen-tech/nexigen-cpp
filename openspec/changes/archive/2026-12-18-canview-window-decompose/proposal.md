# Proposal

## Why

`tools/nexigen-canview/ui/canview_window.cpp` is the largest remaining GUI translation unit
after the architecture waves (`metrics-meter-compile-surface`, `hub-http-server-decompose` and
the in-progress `synchro-header-compile-surface`):

- **3 474 lines** (`3 251` NLOC, 189 functions, mean CCN 4.7 in the file) in one private UI
  translation unit. The whole tool production tree is `10 847` NLOC / 807 functions / mean CCN
  3.1, and the hard complexity gate is green (no function > 15); one production function is above
  the recipe's target 12: `load_decoded` (15 CCN).
- The file mixes independent UI responsibilities behind one anonymous-namespace `UiState`:
  ingest/mock/offline capture setup and scripted model runs; session import/export queues;
  toolbar, configuration, EDS/bindings, filter/find and minimap panels; trace/overwrite tables
  and their controls; view/context menus, inspector/CANopen tabs and status; heatmap; clone and
  rename modals; hotkeys; and GLFW/ImGui lifecycle, dock layout, splash, resource pacing, frame
  loop and `run_gui`.
- The existing modeling and backend layers are already separate (`model/`, `backend/`, static
  libraries) and the public UI header is only 15 lines (`run_gui`). The UI tests already assert
  exact Xvfb output lines (`--ui-smoke`, `--ui-splash-test`, `--ui-actions-test`,
  `--ui-view-test`, `--ui-focus-test`, `--ui-input-test`, scale and graceful shutdown), so the
  split has a golden behavioral safety net.
- `TODO.md` / the monitor-tool recipe put GUI decomposition next after the architecture/compile
  work. Keeping the UI monolith blocks readable review, targeted testing and any later shared
  viewer-UI work; this change makes the canview UI independently navigable without introducing
  the deferred shared UI kit.

**Workspace note (artifact creation):** `synchro-header-compile-surface` is still active in the
working tree with uncommitted implementation changes. Prepare these artifacts now, but apply this
change only after `synchro-header-compile-surface` is archived and the tree is clean. Expected
post-synchro baseline facts: `capabilities 196`, `requirements 1508`, `scenarios 4301`,
`adrs 52`, `archived_changes 320`, `headers_total 620` (`headers_public 567`,
`headers_detail 53`), `source_cpp 249`, `modules 19`, `cli_tools 20`; build budgets
`header_ratio 1.477`, `json_reach_share 7.9`, `header_closure_over_50 3`.

## What Changes

- **Private UI state/interface header.** Add `tools/nexigen-canview/ui/canview_ui_state.hpp`
  (private, not installed): move `UiState` and shared private UI types (`CanopenIngest`,
  `DecodedSelection`, `ClipboardHotkey` as needed) and cross-TU declarations out of the anonymous
  monolith namespace. Keep all shared types and internal declarations under the tool's private
  `nexigen::canview` namespace; no `include/nexigen` header is added or changed.
- **Split `ui/canview_window.cpp` by UI domain** while moving bodies verbatim:
  - `ui/canview_core.cpp` — process/clock helpers, ingest and marker/overflow helpers, mock
    generation, view/CANopen initialization and offline/capture startup, overwrite rebuild,
    scripted model runners and `initialize` (approx. current lines 83-505 + 624-737).
  - `ui/canview_session.cpp` — session import queue/apply/offline index/banner and session export
    header/decode/enrichment/finish/pump/selection helpers (approx. current lines 507-623 +
    1927-2145).
  - `ui/canview_config_ui.cpp` — toolbar/actions, configuration/channel rows, EDS reload/binding
    form, minimap, filter/find controls and import panel (approx. current lines 741-1420).
  - `ui/canview_trace_ui.cpp` — table column/width setup, trace time/data cells, selection,
    tooltips/context menu/rows/controls and overwrite table controls/rows/drawing (approx.
    current lines 1421-1926 + 2146-2304).
  - `ui/canview_views_ui.cpp` — view frame/context menu and draw dispatch, frame/bit/CANopen tabs,
    inspector, export controls, status panels and heatmap draw/controls (approx. current lines
    2305-2848).
  - `ui/canview_modals_ui.cpp` — clone/rename modal fields/actions and keyboard/navigation/
    clipboard hotkeys (approx. current lines 2849-3120).
  - `ui/canview_window.cpp` — remains the public `run_gui` translation unit and owns GLFW/ImGui
    init/shutdown, layout discovery/build, splash phase, resource observation/pacing, workspace
    pump/draw/pace/loop, shutdown/finish and `run_gui` (approx. current lines 3122-3474, target
    ≤ 450 lines).
  Move bodies and comments verbatim (rename only file-local helpers as required for declarations);
  keep `run_gui` signature, `canview_window.hpp`, namespace visibility, CLI flags and exact
  scripted UI output unchanged. Keep the private `UiState` complete in the shared header so every
  module sees the same state layout.
- **Close the canview production complexity headroom.** Split `load_decoded` (15 CCN) into
  `load_offline_decoded` and `load_live_decoded` helpers (or equivalent phase helpers), preserving
  the offline-first precedence, decoder source/status, hash-mismatch flag, summary completed-write
  lookup and inspector/CANopen output exactly. Target: every production function in
  `tools/nexigen-canview/` ≤ 12 CCN; keep the hard gate at 15 for existing tests unchanged.
- **Wire private sources into the existing GUI target only.** Add the new `.cpp` files to the
  existing `if(NEXIGEN_CANVIEW_GUI)` sources in `tools/nexigen-canview/CMakeLists.txt`; no new
  target, include directory, compile definition, link library or installed file. Headless tests
  must not link or compile the GUI TUs; `NEXIGEN_CANVIEW_GUI=OFF` remains valid. Viewer targets
  are ignored by `configure-baseline` fixtures by design, so no fixture should change; verify
  `nexigen_configure_equivalence` in both modes anyway.
- **Docs/ADR.** Add `docs/adr/0054-canview-window-decompose.md` (verify next free number after
  synchro archives; expected 0054) recording baseline/split map, line/CCN measurements, seam
  boundaries, behavior/coverage evidence and follow-up notes. Update the canview section of
  `docs/architecture.md` and the monitor-tool recipe/refinement notes with a link to the ADR;
  add a `CHANGELOG.md` entry. No spec deltas are required (`skip_specs: true`); capabilities and
  public/API behavior are unchanged.
- **Verification.** Build GUI COM canview (and a headless GUI-off configure/build sanity check),
  run `nexigen_canview_tests`, all existing canview CLI/headless tests and all eight Xvfb UI
  tests unchanged, `nexigen_configure_equivalence` both modes, complexity gate (production ≤12,
  hard 15 green), duplication/public-surface/layering/link-graph/build-budget/header-closure
  gates, both coverage tiers (canview floor 89.2 stays), full sequential eight-cell matrix
  `scripts/run-test-matrix.sh -j 64`, then archive and refresh facts idempotently. Expected facts
  after this change is archived relative to the post-synchro baseline: `adrs 52 -> 53`,
  `archived_changes 320 -> 321`; `requirements 1508`, `scenarios 4301`, `headers_total 620`,
  `source_cpp 249`, `modules 19`, `cli_tools 20`, `capabilities 196` and target/edge counts
  unchanged.

## Capabilities

None. This is a behavior-preserving internal decomposition of the `nexigen-canview` GUI
translation unit; it changes no OpenSpec capability behavior, public header, CLI contract or test
name. The change uses `skip_specs: true`; existing capability specs and traceability rows remain
unchanged.

## Impact

- **Files:** `tools/nexigen-canview/ui/canview_window.cpp` (slimmed), new private
  `tools/nexigen-canview/ui/canview_ui_state.hpp` and six private `.cpp` modules
  (`canview_core.cpp`, `canview_session.cpp`, `canview_config_ui.cpp`, `canview_trace_ui.cpp`,
  `canview_views_ui.cpp`, `canview_modals_ui.cpp`), `tools/nexigen-canview/CMakeLists.txt`,
  `docs/adr/0054-canview-window-decompose.md`, `docs/architecture.md`,
  `docs/agents/monitor-tool-recipe.md` (refinement note only), `CHANGELOG.md`; no
  `include/nexigen/`, `src/`, `tests/` or configure-fixture changes.
- **Gates:** `nexigen_canview_tests`, `nexigen_canview_help`, `nexigen_canview_invalid_args`,
  `nexigen_canview_headless_*`, `nexigen_canview_acceptance`, `nexigen_canview_exit_codes`,
  `nexigen_canview_ui_smoke`, `nexigen_canview_ui_splash`, `nexigen_canview_ui_scale`,
  `nexigen_canview_ui_actions`, `nexigen_canview_ui_views`, `nexigen_canview_ui_focus`,
  `nexigen_canview_graceful_shutdown`, `nexigen_canview_ui_input`,
  `nexigen_configure_equivalence`, `nexigen_viewer_duplication_gate`,
  `nexigen_public_surface_gate`, `nexigen_header_closure_gate`, `nexigen_build_budget_gate`,
  `nexigen_complexity_gate`, `nexigen_layering_gate`, `nexigen_link_graph_gate`,
  `scripts/run-quality-gates.sh`, coverage tiers (`canview` floor 89.2, `tools`/other floors),
  full eight-cell matrix, `openspec validate canview-window-decompose --strict`.
- **Performance / latency / memory:** no runtime behavior, timing, allocation, thread, protocol
  or rendering-order change; UI bodies move verbatim into private TUs. The only runtime-visible
  risk is accidental reordering of ImGui push/pop/ID/SameLine scopes, mitigated by moving blocks
  verbatim and keeping all scripted Xvfb output assertions unchanged. Compile time may split
  across more private UI TUs; no project build-budget metric changes because no `src/` or
  `include/nexigen/` files change.
- **Risk:** anonymous-namespace helper ordering/declarations across TUs could change overload
  resolution or hide a helper. Mitigate by keeping a single private `nexigen::canview` state/
  declaration header, moving one domain at a time with a build + Xvfb smoke after each stage,
  and keeping all existing test names, flags and output strings untouched. Do not extract shared
  UI code into `tools/viewer-common` here; that unification remains a separate, explicitly
  deferred decision after golden tests and both GUI splits.
