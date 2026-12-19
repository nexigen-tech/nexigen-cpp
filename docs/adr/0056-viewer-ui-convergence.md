# ADR 0056 — Viewer UI convergence: shared pane descriptor and process-time helper

- **Status:** Accepted
- **Date:** 2026-12-19
- **Scope:** new private GUI-free
  `tools/viewer-common/include/nexigen/viewer/{pane_spec,process_time}.hpp`;
  `tools/viewer-common/tests/viewer_common_test.cpp`; new private
  `tools/nexigen-canview/ui/pane_table.{hpp,cpp}` and
  `tools/nexigen-canview/tests/pane_list_test.cpp`; new private
  `tools/nexigen-logview/ui/pane_table.{hpp,cpp}` and
  `tools/nexigen-logview/tests/pane_list_test.cpp` (+ declaration header);
  renamed `tools/nexigen-videoview/ui/pane_spec.{hpp,cpp}` →
  `ui/pane_table.{hpp,cpp}`; fixed-pane titles/dock names in
  `canview_{config,views}_ui.cpp`, `canview_window.cpp`, `canview_core.cpp`,
  `canview_ui_state.hpp`, `logview_{controls,panels,window}.cpp`,
  `logview_ui_state.hpp`, `videoview_window.cpp`; per-viewer
  `CMakeLists.txt`, `quality/build-budget.tsv`, `quality/traceability.tsv`,
  `docs/agents/{monitor-tool-recipe.md,quality-gates.md}`,
  `docs/architecture.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`, `CHANGELOG.md`
- **Change:** `openspec/changes/viewer-ui-convergence`
- **Specs:** `quality/viewer-common` (two added requirements, three scenarios)
- **Gates:** headless `nexigen_viewer_common_tests`, `nexigen_canview_tests`,
  `nexigen_logview_tests`, `nexigen_videoview_tests`; all existing CLI/headless
  viewer tests; GUI COM viewer build with all Xvfb scripted UI tests;
  `nexigen_configure_equivalence` in COM and COM-free modes;
  `scripts/validate.sh --tier viewers -j 64`; coverage tiers; both viewer
  coverage buckets; `scripts/run-quality-gates.sh`; production CCN ≤ 12 and
  hard gate 15; `check_build_budget.py`, `check_viewer_duplication.py`,
  `check_traceability.py`, `check_vocabulary.py`, `check_layering.py`,
  `check_link_graph.py`; `clang-format --dry-run --Werror`; the sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`

## Context and baseline

Measured on 2026-12-19 at clean `fadcb65` (`logview-window-decompose` archived,
no active changes besides this one):

- Facts: 19 modules, 32 targets, 68 edges, 620 headers (567 public + 53
  detail), `source_cpp` 249, 196 capabilities, 1 508 requirements, 4 301
  scenarios, 54 ADRs, 322 archived changes, 20 CLI tools.
- `quality/build-budget.tsv`: `header_ratio` ceiling **1.436**, measured
  **1.435** (567 public headers / 395 `.cpp` under `src/` + `tools/`; `src`
  249 + `tools` 146); `public_headers` 567, `json_reach_share` 7.9 %
  (45/567), `json_direct_carriers` 16, `header_closure_over_50` 3.
- Shared layer `tools/viewer-common/`: `nexigen_viewer_common` (GUI-free:
  ECO trigger, resource guard, resource mode) and `nexigen_viewer_common_ui`
  (theme + splash image under the viewer GUI gate). `PaneSpec` and process CPU
  sampling are not shared yet.
- `PaneSpec` exists only in `tools/nexigen-videoview/ui/pane_spec.{hpp,cpp}`
  (19 + 23 lines) with `tools/nexigen-videoview/tests/pane_list_test.cpp`;
  canview and logview have no golden pane-list test and hardcode fixed pane
  titles separately in `canview_config_ui.cpp`, `canview_views_ui.cpp`,
  `canview_window.cpp`, `logview_controls.cpp`, `logview_panels.cpp` and
  `logview_window.cpp`.
- `process_cpu_ns()` is duplicated verbatim in
  `tools/nexigen-canview/ui/canview_core.cpp` (lines 34–41),
  `tools/nexigen-logview/ui/logview_controls.cpp` (lines 30–36) and
  `tools/nexigen-videoview/ui/videoview_window.cpp` (lines 44–51), all reading
  `CLOCK_PROCESS_CPUTIME_ID`. Monotonic clocks differ: canview/videoview use
  `std::chrono::steady_clock`, logview uses `CLOCK_MONOTONIC_RAW`.
- Viewer UI line counts: canview `ui/` 3 801 lines, logview `ui/` 3 428 lines,
  videoview pane files 19 + 23 lines. Viewer tests: 47 CTest entries across
  canview, logview, videoview and viewer-common.
- `cmake/check_viewer_duplication.py` is green with 3 exception rows (the three
  per-viewer `CMakeLists.txt`); `check_complexity.py --threshold 15` is green;
  `quality/ratchet.tsv` floors: `canview` 89.2, `logview` 85.5, `videoview`
  85.3, `tools` 89.8.

## Decision

Pin the fixed pane inventory first, extend `tools/viewer-common` only with
generic GUI-free mechanisms that have identical semantics across viewers, and
record an explicit item-by-item unify/keep/defer decision. No frame loop,
lifecycle, panel builder, modal helper, scripted harness or domain model is
shared; no target, link edge, installed file or public surface is added.

### D1. Shared GUI-free pane descriptor

`tools/viewer-common/include/nexigen/viewer/pane_spec.hpp` is header-only and
defines `nexigen::viewer::PaneSpec { std::string_view label{}; std::string_view
id{}; }`. It includes only `<string_view>`, has no ImGui/GLFW/OpenGL dependency
and no serialization or `to_string` contract (the videoview value type had
none). It is available through the existing `nexigen_viewer_common` PUBLIC
include root and adds no `.cpp`, target, edge or install entry.

Each viewer owns a private `ui/pane_table.{hpp,cpp}` in its tool namespace
declaring:

```cpp
[[nodiscard]] std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept;
[[nodiscard]] std::string_view pane_label(std::string_view id) noexcept;
```

`pane_label()` returns the matching label or an empty `string_view` for an
unknown id. The local tables are named `pane_table.*` (not `pane_spec.*`) so
they do not collide by basename with the shared header in
`check_viewer_duplication.py`; no exception row is added.

### D2. Per-viewer pane tables and golden pane-list tests

Fixed pane tables in draw order (labels byte-identical to the existing ImGui
titles):

| Viewer | Label | Id |
|---|---|---|
| videoview | `Streams` | `draw_stream_list` |
| videoview | `Video` | `draw_video` |
| videoview | `Controls` | `draw_controls` |
| videoview | `Stats` | `draw_stats` |
| canview | `Toolbar` | `draw_toolbar` |
| canview | `Channels & CANopen` | `draw_channels` |
| canview | `Inspector` | `draw_inspector` |
| canview | `Status` | `draw_status` |
| canview | `Heatmap` | `draw_heatmap` |
| logview | `Toolbar` | `draw_global_toolbar` |
| logview | `Sources` | `draw_sources` |
| logview | `Workspace` | `draw_workspace` |
| logview | `Inspector` | `draw_inspector` |
| logview | `Minimap` | `draw_minimap` |
| logview | `Status` | `draw_status` |

Table scope is fixed workspace panes only. Dynamic per-view windows
(`Can: …###canview-view-<id>`, `Log: …###logview-<id>`), modal/popup windows
and conditional auxiliary windows (`Configure channels`, `Import session`)
remain outside the table with their existing titles.

Fixed window titles and default dock-layout names use `pane_label()` via a
local `std::string`:

- canview: `draw_toolbar`/`draw_channels` in `canview_config_ui.cpp`,
  `draw_inspector`/`draw_status`/`draw_heatmap` in `canview_views_ui.cpp`,
  and `build_dock_layout` in `canview_window.cpp` for `Toolbar`,
  `Channels & CANopen`, `Status`, `Inspector`, `Heatmap`;
- logview: `draw_global_toolbar`/`draw_sources` in `logview_controls.cpp`,
  `draw_inspector`/`draw_minimap`/`draw_status`/`draw_workspace` in
  `logview_panels.cpp`, and `draw_default_layout` in `logview_window.cpp` for
  `Toolbar`, `Sources`, `Minimap`, `Inspector`, `Status` (`Workspace` keeps no
  default dock entry);
- videoview: `draw_pane` uses `pane_label(id)` with the existing `"Pane"`
  fallback only for an unknown id; dispatch and order are unchanged.

Golden headless tests stay in the existing test executables with no new CTest
name: `nexigen_canview_tests` compiles `tests/pane_list_test.cpp` +
`ui/pane_table.cpp` with `${NEXIGEN_CANVIEW_DIR}/ui` private include dir;
`nexigen_logview_tests` compiles `tests/pane_list_test.cpp` (declared in
`tests/pane_list_test.hpp`) + `ui/pane_table.cpp` with
`${NEXIGEN_LOGVIEW_DIR}/ui`; `nexigen_videoview_tests` replaces
`ui/pane_spec.cpp` with `ui/pane_table.cpp` and extends its existing golden
assertions. Each test pins exact labels, ids and order, `pane_label()`
round-trip for every id and empty for an unknown id. GUI targets compile
`ui/pane_table.cpp` only inside their existing GUI gates; headless test targets
link no ImGui/GLFW/OpenGL.

### D3. Shared process CPU-time sampling

`tools/viewer-common/include/nexigen/viewer/process_time.hpp` is header-only
and defines `inline std::uint64_t nexigen::viewer::process_cpu_ns() noexcept`
with the unchanged `clock_gettime(CLOCK_PROCESS_CPUTIME_ID, ...)` body and
return-0-on-failure behavior. The three copies and the stale declarations in
`canview_ui_state.hpp`/`logview_ui_state.hpp` are removed; `observe_resources`
(`canview_window.cpp`), `process_model_frame` (`logview_window.cpp`) and
`apply_resource_guard` (`videoview_window.cpp`) call
`viewer::process_cpu_ns()`. Monotonic clock sampling remains per viewer because
the clock-source semantics differ. `viewer_common_test.cpp` adds
`test_pane_spec()` (default and aggregate init) and `test_process_cpu_ns()`
(two samples positive and non-decreasing).

### D4. Viewer UI inventory decisions

| Concept / mechanism | Where it appears | Decision | Reason |
|---|---|---|---|
| Theme, splash image/render, ECO trigger, resource guard/mode | `viewer-common` (ADR 0027) | already unified; keep | Existing shared layer, duplication gate enforces single copies |
| Pane descriptor (`PaneSpec`) | canview/logview/videoview | **unify now** | Pure value type, no GUI/domain dependency, proven in videoview; per-viewer tables stay local |
| Pane labels/order golden tests | all three viewers | **add now** | Required oracle before any further UI split/sharing; headless and deterministic |
| Process CPU-time sampling (`process_cpu_ns`) | canview/logview/videoview | **unify now** | Three identical bodies, generic and GUI-free; no behavior change |
| Monotonic clock sampling | canview/videoview (`steady_clock`) vs logview (`CLOCK_MONOTONIC_RAW`) | keep per-viewer | Different clock source semantics; unifying would change timing behavior |
| Frame loop, GUI init/shutdown, present frame, splash phases, event pacing | all three viewers | keep per-viewer; revisit later | Different GUI features (ImPlot/optional font/docking, splash test hooks, pacing) and callback shapes; small loops, not monoliths; prototype required before any extraction |
| Resource-guard sampling/pacing | canview ring-tail rate, logview `model.tick`, videoview frame counters | keep per-viewer | Guard state machine is shared; feed inputs are domain-specific |
| Panel builders, toolbar/table painters, context menus, modals | canview/logview/videoview | keep per-viewer | Different domain models/widget sets; sharing would invent a god model against ADR 0027/recipe |
| Scripted UI test harness and step tables | canview model scripts; logview ImGui input/view/focus phases; videoview scripted outputs | keep per-viewer; share only the golden pane-list convention | Different drivers and state machines; behavior oracle stays with each tool |
| CLI, headless drivers, config/session formats, domain models | each viewer | keep separate | Intentional independence in the recipe; formats may evolve independently (ADR 0027) |
| GUI dependency pins | `cmake/GuiDependencies.cmake` | already shared | One ImGui/GLFW pin for all GUI tools |
| Font asset embedding CMake snippets | canview (required font) vs logview (optional `__has_include`, different generated header guards) | keep per-viewer for now | Different asset guarantee/guard shapes; revisit only if a fourth viewer appears or a common CMake helper is prototyped |

Revisit trigger for deferred rows: a fourth GUI viewer, or a concrete prototype
showing identical call shapes and no domain coupling; any extraction needs its
own ADR, viewer tests, `check_viewer_duplication.py` coverage and a reduction
in duplication not achievable by a local helper. No code extraction is performed
for "keep" rows in this change. `tools/support/ui` is not created;
`tools/viewer-common/` remains the single shared viewer layer.

### D5. Build budget, guard rails and docs

- Four new `tools/` translation units (`canview`/`logview`
  `ui/pane_table.cpp` and `tests/pane_list_test.cpp`) raise the `src` +
  `tools` denominator 395 → 399. The videoview rename is net zero `.cpp` and
  the shared headers add no `.cpp`. Measured `header_ratio` is
  `567 / 399 = 1.42105...` (reported 1.421); the shrink-only ceiling in
  `quality/build-budget.tsv` moves **1.436 → 1.422**. `public_headers` 567,
  `json_reach_share` 7.9 %, `json_direct_carriers` 16 and
  `header_closure_over_50` 3 stay unchanged.
- No CMake target/library/link-edge/include-directory visibility/compile-
  definition/installed-file change; only existing target source lists and
  private test include dirs change. The `.cpp` files added to the headless test
  targets include only standard headers and the shared GUI-free header.
- `quality/traceability.tsv` `quality/viewer-common` adds
  `nexigen_canview_tests`, `nexigen_logview_tests`, `nexigen_videoview_tests`
  and describes the shared pane descriptor/process-time helper and golden pane
  lists. The spec delta adds two requirements and three scenarios to
  `quality/viewer-common`.
- `docs/agents/monitor-tool-recipe.md` marks golden pane list `[now]`, points
  the reuse map at `tools/viewer-common` instead of `tools/support/ui`, records
  the ADR 0056 inventory decisions and adds the refinement-log row;
  `docs/agents/quality-gates.md` records the viewer-common contents, pane
  tests and `header_ratio` history; `docs/architecture.md` updates the
  viewer-common, canview, logview and videoview sections and the videoview
  Mermaid pane node and removes the stale `tools/support/ui` deferral note;
  `GLOSSARY.md`/`GLOSSARY_RUS.md` add pane table and golden pane list terms;
  `CHANGELOG.md` records the change under Unreleased.
- Facts after archive: capabilities 196 unchanged; requirements 1 508 → 1 510;
  scenarios 4 301 → 4 304; ADRs 54 → 55; archived changes 322 → 323; headers
  620 (567 public + 53 detail), `source_cpp` 249, modules 19, `cli_tools` 20,
  targets 32 and edges 68 unchanged. `check_architecture_docs.py --root .
  --write` is run twice to confirm idempotence after archive.

## Recorded evidence

- **Tested revision:** `fadcb65` + working tree
  (`viewer-ui-convergence`)
- **Date / host:** 2026-12-19,
  `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp` (32 physical cores / 64
  threads, 122 GiB RAM; GCC 15.2, Ninja, ccache)
- **Headless GUI-off viewers:** `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh
  --tier viewers --j 64` green (viewers configure 0 s, build 4 s, ctest 2 s,
  24/24 tests passed); `nexigen_viewer_common_tests` built and passed in
  `build-viewers`, and `nexigen_viewer_duplication_gate` +
  `nexigen_viewer_duplication_gate_selftest` passed with 3 exceptions. The four
  headless test binaries link no GLFW/OpenGL/ImGui library (verified with `ldd`).
  `nexigen_configure_equivalence` passed in the COM `build-viewers` tree and the
  reconfigured COM-free `build-verify` tree.
- **Targeted GUI COM Debug build:** fresh `build-viewers-gui` configured with
  `cmake -S . -B build-viewers-gui -G Ninja -DCMAKE_BUILD_TYPE=Debug
  -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_CANVIEW=ON
  -DNEXIGEN_CANVIEW_GUI=ON -DNEXIGEN_BUILD_LOGVIEW=ON
  -DNEXIGEN_LOGVIEW_GUI=ON -DNEXIGEN_BUILD_VIDEOVIEW=ON
  -DNEXIGEN_VIDEOVIEW_GUI=ON` plus offline `FETCHCONTENT_SOURCE_DIR_*` overrides
  for iceoryx2, nlohmann_json, nx_imgui, nx_glfw and nx_implot; configure 1.5 s.
  Built `nexigen-canview`, `nexigen-logview`, `nexigen-videoview`,
  `nexigen_canview_tests`, `nexigen_logview_tests`, `nexigen_videoview_tests`,
  `nexigen_viewer_common_tests` (plus the three remaining test executables) with
  `-j 64`. All **47/47** `nexigen_(canview|logview|videoview|viewer_common)`
  tests passed in 17.95 s, including all 22 Xvfb GUI scripted UI tests with
  unchanged names, scripts and exact output strings; `canview` 19, `logview`
  15, `videoview` 11, `viewer-common` 2.
- **Static gates:** `scripts/run-quality-gates.sh` green (complexity hard gate
  15, naming, result-value, safety traceability, ratchet, flake, traceability,
  vocabulary 346 identifier forms, build budget, definitions support, layering,
  architecture docs, detail privacy, link graph 32 targets / 19 modules,
  JSON-free, header closure, COM dependencies, header prints, public surface 567,
  module namespace, viewer duplication 3 exceptions, RTTI, JSON cycles, scenario
  map, JSON field vocabulary). `clang-format --dry-run --Werror` clean on every
  touched/new C++ file. Production CCN scan excluding `tests/`
  (`lizard -C 12` over `tools/nexigen-canview`, `tools/nexigen-logview`,
  `tools/nexigen-videoview`, `tools/viewer-common`) reports 0 warnings
  (23 279 NLOC, 1 780 functions, mean CCN 2.9 total). `check_build_budget.py`:
  567 public headers, `header_ratio` 1.421 (567/399), `json_reach_share` 7.9 %
  (45/567), `json_direct_carriers` 16, `header_closure_over_50` 3.
- **Stock coverage tiers:** `scripts/validate.sh --tier coverage --j 64` green:
  50/50 tests, total 27 711/28 953 = 95.7 %, tools 2 505/2 789 = 89.8 %.
  `scripts/validate.sh --tier coverage-com --j 64` (with
  `NEXIGEN_ICEORYX2_SOURCE_DIR`) green: 129/129 tests, total
  39 827/41 863 = 95.1 %, tools 5 814/6 400 = 90.8 %, synchro
  1 215/1 264 = 96.1 %.
- **Viewer-enabled COM coverage tree:** `build-coverage-viewers` configured
  with `NEXIGEN_ENABLE_COVERAGE=ON`, `NEXIGEN_ENABLE_COM=ON`,
  `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON` and all three `*_GUI=OFF`.
  The full `coverage` target passed 154/154 tests (640.19 s wall) after an
  earlier attempt hit an unrelated timing flake in
  `nexigen_synchro_tests` (`generator faulted restart`, passes standalone and
  is untouched by this change). All viewer bucket floors held: `canview`
  5 985/6 665 = 89.8 % ≥ 89.2 (branch 2 250/3 193 = 70.5 %), `logview`
  4 070/4 733 = 86.0 % ≥ 85.5 (branch 1 608/2 471 = 65.1 %), `videoview`
  1 869/2 167 = 86.2 % ≥ 85.3 (branch 939/1 515 = 62.0 %), `tools`
  6 077/6 670 = 91.1 % ≥ 90.8 (branch 3 350/4 646 = 72.1 %). The auxiliary
  tree's aggregate is 52 018/55 701 = 93.4 %, below the stock 95.0 total floor
  because the viewer buckets enter the denominator outside the stock
  `coverage-com` scope (stock `coverage-com` stays 95.1 % green; no floor was
  lowered).

- **Full sequential eight-cell matrix:** `NEXIGEN_ICEORYX2_SOURCE_DIR=...
  scripts/run-test-matrix.sh -j 64` on `fadcb65` + working tree at 2026-12-19
  (same 32 cores / 64 threads host, GCC 15.2, Ninja, ccache): all eight cells
  PASS with zero failures. `debug-nocom` 126/124/0/2 (skipped `can_vcan_smoke`,
  `nexigen_install_surface_test`), configure 0.2 s / build 0.0 s / ctest 96.8 s
  / wall 97 s; `debug-com` 233/232/0/1 (`can_vcan_smoke`),
  0.3 / 37.2 / 325.2 / 363 s; `release-nocom` 126/124/0/2,
  0.3 / 0.0 / 94.6 / 95 s; `release-com` 233/232/0/1,
  0.4 / 53.1 / 261.9 / 315 s; `tsan-nocom` 126/124/0/2,
  0.3 / 0.0 / 250.0 / 250 s; `tsan-com` 233/232/0/1,
  0.4 / 69.7 / 438.2 / 508 s; `asan-nocom` 126/124/0/2,
  0.2 / 0.0 / 293.8 / 294 s; `asan-com` 233/232/0/1,
  0.3 / 46.0 / 462.2 / 509 s. Canonical cells keep optional viewer GUI targets
  off; the GUI-on targeted run above supplies the UI-script evidence. After
  archive (`2026-12-19-viewer-ui-convergence`), `check_architecture_docs.py
  --root . --write` ran twice idempotently (second run updated 0 documents) and
  reported capabilities 196, requirements 1 510, scenarios 4 304, ADRs 55,
  archived changes 323, headers 620 (567 public + 53 detail), `source_cpp` 249,
  modules 19, `cli_tools` 20; `check_link_graph.py` reports 32 targets / 19
  modules / 0 baseline rows and `check_build_budget.py` reports `header_ratio`
  1.421 (567/399) with ceiling 1.422, `public_headers` 567,
  `json_reach_share` 7.9 %, `json_direct_carriers` 16,
  `header_closure_over_50` 3. The `quality/viewer-common` main spec now carries
  the two added requirements and three scenarios; older frozen archives were
  left untouched. No generated logs or summaries are committed.
