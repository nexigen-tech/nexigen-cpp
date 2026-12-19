# Design

## Context

See `proposal.md` — Why. Measured on 2026-12-19 at clean `HEAD` `fadcb65`
(`logview-window-decompose` archived; no active changes):

- Facts: 19 modules, 32 targets, 68 edges, 620 headers (567 public + 53 detail),
  249 `src/` `.cpp`, 196 capabilities, 1 508 requirements, 4 301 scenarios, 54 ADRs,
  322 archived changes, 20 CLI tools.
- Build budget `quality/build-budget.tsv`: `public_headers` 567, `header_ratio` ceiling
  **1.436** with measured **1.435** (567 public API headers / 395 `.cpp` under `src/` +
  `tools/`; `src` 249 + `tools` 146), `json_reach_share` 7.9 % (45/567),
  `json_direct_carriers` 16, `header_closure_over_50` 3, `incremental_p95_ms` 1 523.9
  (report-only).
- Shared layer (`tools/viewer-common/`): `nexigen_viewer_common` (GUI-free static target,
  links `nexigen_core`; public include root `tools/viewer-common/include`, headers
  `nexigen/viewer/{eco_trigger,resource_guard,resource_mode}.hpp`, source
  `src/resource_guard.cpp`) and `nexigen_viewer_common_ui` (built only when a viewer GUI
  is enabled; theme + splash image). Headless tests link only the first target.
- Viewer sizes and UI layout:
  - `nexigen-canview/ui/` 3 801 lines across `canview_window.cpp` 391,
    `canview_ui_state.hpp` 227 and six modules (310/363/473/601/702/717), plus README;
    private `canview_window.hpp` 15 lines exposes only `run_gui`.
  - `nexigen-logview/ui/` 3 428 lines across `logview_window.cpp` 635,
    `logview_ui_state.hpp` 300 and five modules (160/231/572/629/862), plus private
    `logview_window.hpp` 39 lines (`UiOptions`, `run_ui`).
  - `nexigen-videoview/ui/` has `pane_spec.hpp` 19 lines, `pane_spec.cpp` 23 lines,
    `videoview_window.cpp`, `video_fit.hpp`; public UI header `videoview_window.hpp`.
- Fixed pane titles currently inline:
  - canview draws `Toolbar` (`canview_config_ui.cpp:draw_toolbar`), `Channels & CANopen`
    (`draw_channels`), per-view windows `Can: <title>###canview-view-<id>`
    (`view_window_label`), clone/rename modals, `Inspector` and `Status` and `Heatmap`
    (`canview_views_ui.cpp`). `build_dock_layout` docks the same fixed titles plus live
    view titles. Conditional auxiliary windows `Configure channels` and `Import session`
    are created inside `draw_channels` only when enabled; `draw_view` windows are
    dynamic per view.
  - logview draws `Toolbar` (`logview_controls.cpp:draw_global_toolbar`), `Sources`
    (`draw_sources`), `Workspace`, `Inspector`, `Minimap`, `Status`
    (`logview_panels.cpp`), dynamic per-view windows `Log: <title>###logview-<id>`
    (`window_title` in `logview_table.cpp`), and modal popups. `draw_default_layout`
    docks the fixed titles.
- `PaneSpec` today: `nexigen::videoview::PaneSpec { std::string_view label; std::string_view id; }`
  in `tools/nexigen-videoview/ui/pane_spec.hpp`, implemented by a `constexpr
  std::array<PaneSpec, 4>` in `ui/pane_spec.cpp` and consumed by `videoview_window.cpp`
  (`for (const auto& pane : pane_specs()) draw_pane(pane.id)`, manual dispatch by id,
  title lookup loop) and `tests/pane_list_test.cpp` (headless golden test asserting exact
  labels/ids). `nexigen_videoview_tests` compiles `tests/pane_list_test.cpp` +
  `ui/pane_spec.cpp` directly and links no ImGui/GLFW; the GUI `nexigen-videoview` target
  compiles `ui/pane_spec.cpp` only inside `if(NEXIGEN_VIDEOVIEW_GUI)`.
- `process_cpu_ns()` copies: `tools/nexigen-canview/ui/canview_core.cpp` (lines 34-41,
  returns 0 on failure), `tools/nexigen-logview/ui/logview_controls.cpp` (lines 30-36,
  `noexcept`), `tools/nexigen-videoview/ui/videoview_window.cpp` (lines 44-51,
  `noexcept`) — identical body reading `CLOCK_PROCESS_CPUTIME_ID`. Callers:
  `canview_window.cpp observe_resources`, `logview_window.cpp process_model_frame`
  (passes to `model.tick`), `videoview_window.cpp apply_resource_guard`. Monotonic
  clocks differ: canview `monotonic_ns()` uses `std::chrono::steady_clock`, logview
  `monotonic_now_ns()` uses `CLOCK_MONOTONIC_RAW`, videoview `monotonic_now_ns()` uses
  `steady_clock`.
- Viewer test registration (47 entries): `nexigen_viewer_common_tests`,
  `nexigen_viewer_common_ui_tests`, 19 canview tests (incl. 8 Xvfb), 15 logview tests
  (incl. 8 Xvfb), 10 videoview tests (incl. 5 Xvfb). `quality/ratchet.tsv` floors:
  `canview` 89.2 (docs/script mentions 89.8 measured), `logview` 85.5 (target 88.0),
  `videoview` 85.3 (target 88.0), `tools` 89.8 (target 94.0; COM 90.8).
- `cmake/check_viewer_duplication.py` scans every file under each
  `tools/nexigen-*/` against `tools/viewer-common/` by exact relative path and by
  basename against shared payload files under `tools/viewer-common/{include,src}/`;
  collisions need a reason in `cmake/viewer-duplication-exceptions.tsv` (currently only
  the three per-viewer `CMakeLists.txt` rows). It also fails any
  `nexigen/viewer/<file>` reference whose shared header is missing.
- `openspec/specs/quality/viewer-common/spec.md` currently has 5 requirements/13
  scenarios; `quality/traceability.tsv` binds it to `nexigen_viewer_common_tests`,
  `nexigen_viewer_common_ui_tests`, `nexigen_viewer_duplication_gate` and
  `nexigen_viewer_duplication_gate_selftest`.

## Goals / Non-Goals

**Goals:**

- Pin every viewer's fixed pane labels, ids and draw order with a headless golden
  pane-list test, matching the existing videoview precedent.
- Move the pane descriptor type to the GUI-free shared layer (`tools/viewer-common`) and
  make fixed pane titles and default dock-layout names read from the pane table so the
  golden list cannot silently drift from rendered window names.
- Deduplicate the three identical `process_cpu_ns()` implementations in the shared
  GUI-free layer without changing which clock each viewer uses for monotonic time.
- Record the complete viewer UI inventory with an explicit unify/keep/defer decision per
  mechanism in ADR 0056, update the recipe/architecture/glossary/traceability docs, and
  replace the stale `tools/support/ui` planned location with the actual
  `tools/viewer-common` target.
- Keep all existing behavior, exact scripted outputs, test names, target graph and
  installed surface unchanged; update only the shrink-only `header_ratio` reference
  ceiling and expected facts/spec counts.

**Non-Goals:**

- No shared frame loop, lifecycle init/shutdown, splash phase, event pacing, resource
  sampling loop, panel builders, table painters, modal helpers, scripted UI harness or
  step-table extraction; those are explicitly kept per-viewer or deferred in ADR 0056.
- No unified clock abstraction that changes `steady_clock` vs `CLOCK_MONOTONIC_RAW`
  semantics; only the identical `process_cpu_ns()` body moves.
- No change to viewer domain models, CLI/headless flows, layout/rendering order,
  ImGui window titles (strings stay byte-identical), scripted UI outputs, test names or
  script contents, coverage floors, or `include/nexigen/`/`src/` files.
- Do not create `tools/support/ui/`, a new CMake target/library, an installed header or a
  configure-baseline fixture change. Do not add a viewer duplication exception.

## Decisions

### D1. Shared pane descriptor in the GUI-free viewer layer

Add `tools/viewer-common/include/nexigen/viewer/pane_spec.hpp` (header-only, no ImGui or
GLFW includes, available through the existing `nexigen_viewer_common` PUBLIC include root
and transitively through viewer model libraries):

```cpp
namespace nexigen::viewer {
struct PaneSpec {
    std::string_view label{}; ///< Visible window label.
    std::string_view id{};    ///< Stable identifier used by the dispatcher.
};
} // namespace nexigen::viewer
```

It is a tool-private value type, matching the existing videoview `PaneSpec` field-for-field
and carrying no serialization/diagnostic contract (no `to_string`/formatter/JSON was
present and none is added). Each viewer keeps its own
`tools/nexigen-<viewer>/ui/pane_table.{hpp,cpp}` in its tool namespace:

```cpp
[[nodiscard]] std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept;
[[nodiscard]] std::string_view pane_label(std::string_view id) noexcept;
```

`pane_label()` returns the matching `label` or an empty `string_view` for an unknown id.
The table files include only `<array>`, `<span>`, `<string_view>` and
`<nexigen/viewer/pane_spec.hpp>`, so the existing headless viewer test targets can compile
them without linking any GUI dependency. The local table files are named `pane_table.*`
(not `pane_spec.*`) so they do not collide by basename with the shared
`pane_spec.hpp` in `check_viewer_duplication.py`; no exception row is added.

Fixed pane tables (draw order, labels byte-identical to current ImGui titles):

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

Table scope: fixed workspace panes only. Dynamic per-view windows
(`Can: …###canview-view-<id>`, `Log: …###logview-<id>`), modal/popup windows and
conditional auxiliary windows (`Configure channels`, `Import session`) are excluded and
keep their current titles; this boundary is documented in `pane_table.hpp` and ADR 0056.

### D2. Fixed titles and dock layout use `pane_label()`

Replace only the literal title strings of fixed panes in production code with
`std::string(pane_label("<id>")).c_str()` (or an equivalent local `std::string`):

- canview: `draw_toolbar`/`draw_channels` in `canview_config_ui.cpp`,
  `draw_inspector`/`draw_status`/`draw_heatmap` in `canview_views_ui.cpp`, and
  `build_dock_layout` in `canview_window.cpp` for `Toolbar`, `Channels & CANopen`,
  `Status`, `Inspector`, `Heatmap`.
- logview: `draw_global_toolbar`/`draw_sources` in `logview_controls.cpp`,
  `draw_inspector`/`draw_minimap`/`draw_status`/`draw_workspace` in
  `logview_panels.cpp`, and `draw_default_layout` in `logview_window.cpp` for `Toolbar`,
  `Sources`, `Minimap`, `Inspector`, `Status`.
- videoview: `draw_pane` in `videoview_window.cpp` uses `pane_label(id)` with the
  existing `"Pane"` fallback only when the id is unknown; dispatch and order are
  unchanged.

The resulting strings and ImGui IDs are byte-identical to the previous literals. Draw
order, `PushID`/`SameLine` scopes, docking geometry and scripted UI output are not
changed. `Workspace` has no default dock entry today and keeps that behavior; only its
`ImGui::Begin` title comes from the table.

### D3. Golden pane-list tests in existing headless test binaries

Extend the existing videoview pattern to canview and logview; no new CTest name or
executable:

- `tools/nexigen-videoview/tests/pane_list_test.cpp`: include `pane_table.hpp`; assert
  the 4 labels/ids in order and `pane_label` round-trip/unknown-empty (the existing
  `test_pane_list()` stays in `nexigen_videoview_tests`).
- `tools/nexigen-canview/tests/pane_list_test.cpp`: new `run_pane_list_tests()` using the
  existing `NX_CHECK`/`support/check.hpp`; assert the 5 canview labels/ids in order and
  `pane_label` behavior; declare/call from `tests/suite.hpp` + `tests/main.cpp`. Add
  `tests/pane_list_test.cpp` and `ui/pane_table.cpp` to `nexigen_canview_tests` sources
  and `${NEXIGEN_CANVIEW_DIR}/ui` to its private include dirs; add `ui/pane_table.cpp` to
  the GUI `nexigen-canview` target sources.
- `tools/nexigen-logview/tests/pane_list_test.cpp`: new `test_pane_list(int& checks,
  int& failures)` (declared in a small private `tests/pane_list_test.hpp`) using the
  existing logview check counters; assert the 6 logview labels/ids in order and
  `pane_label` behavior; call from `tests/logview_model_test.cpp` `main()`. Add
  `tests/pane_list_test.cpp` and `ui/pane_table.cpp` to `nexigen_logview_tests` sources
  and `${NEXIGEN_LOGVIEW_DIR}/ui` to its private include dirs; add `ui/pane_table.cpp` to
  `NEXIGEN_LOGVIEW_APP_SOURCES` inside `if(NEXIGEN_LOGVIEW_GUI)`.
- videoview CMake: replace `ui/pane_spec.cpp` with `ui/pane_table.cpp` in
  `nexigen_videoview_tests` and the GUI `nexigen-videoview` target; include dirs already
  contain `ui`.

The tests are headless: GUI-off viewer configurations must build and run
`nexigen_viewer_common_tests`, `nexigen_canview_tests`, `nexigen_logview_tests` and
`nexigen_videoview_tests` without linking ImGui/GLFW. They use the existing
`nexigen_viewer_common` include path exported by the linked viewer model libraries.

### D4. Shared process CPU-time sampling

Add `tools/viewer-common/include/nexigen/viewer/process_time.hpp` (header-only,
`inline`, GUI-free):

```cpp
namespace nexigen::viewer {
[[nodiscard]] inline std::uint64_t process_cpu_ns() noexcept {
    timespec value{};
    if (::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &value) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(value.tv_nsec);
}
} // namespace nexigen::viewer
```

Replace the three copies and their call sites:
`canview_core.cpp` definition removed; declaration removed from `canview_ui_state.hpp`;
`canview_window.cpp observe_resources` calls `viewer::process_cpu_ns()`;
`logview_controls.cpp` definition and `logview_ui_state.hpp` declaration removed;
`logview_window.cpp process_model_frame` calls `viewer::process_cpu_ns()`;
`videoview_window.cpp` anonymous copy removed and `apply_resource_guard` calls
`viewer::process_cpu_ns()`. Include `process_time.hpp` where used. Monotonic clocks remain
per viewer (see Context) and are recorded as "keep per-viewer" in ADR 0056. Extend
`tools/viewer-common/tests/viewer_common_test.cpp` with `test_pane_spec()` (default and
aggregate-initialized fields) and `test_process_cpu_ns()` (two samples are monotonic and
positive), so the shared header additions have direct headless tests.

### D5. Viewer UI inventory decisions (ADR 0056)

ADR `docs/adr/0056-viewer-ui-convergence.md` records the measured baseline, the code
change and this inventory; the decision is binding for this change:

| Concept / mechanism | Where it appears | Decision | Reason |
|---|---|---|---|
| Theme, splash image/render, ECO trigger, resource guard/mode | `viewer-common` (ADR 0027) | already unified; keep | Existing shared layer, duplication gate enforces single copies |
| Pane descriptor (`PaneSpec`) | canview/logview/videoview | **unify now** | Pure value type, no GUI/domain dependency, already proven in videoview; per-viewer tables stay local |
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

Revisit trigger for deferred rows: a fourth GUI viewer, or a concrete prototype showing
identical call shapes and no domain coupling; any extraction needs its own ADR, viewer
tests, `check_viewer_duplication.py` coverage and a reduction in duplication not
achievable by a local helper. No code extraction is performed for "keep" rows in this
change.

### D6. Build budget, guard rails and docs

- Four new `tools/` `.cpp` files (`canview` `ui/pane_table.cpp` + `tests/pane_list_test.cpp`;
  `logview` `ui/pane_table.cpp` + `tests/pane_list_test.cpp`) raise the `src`+`tools`
  denominator 395 → 399. `567 / 399 = 1.42105...`; because the metric prints to three
  decimals and the ceiling is shrink-only, update
  `quality/build-budget.tsv` `header_ratio` ceiling **1.436 → 1.422** (governed by ADR
  0056, recorded in `docs/agents/quality-gates.md` and ADR). The videoview rename is net
  zero `.cpp`; shared headers add no `.cpp`; no other budget row moves.
- No CMake target/library/link-edge/include-directory visibility/compile-definition/
  installed-file changes; only existing target source lists and private test include dirs
  change. Viewer targets are ignored by configure-baseline fixtures by design; verify
  `nexigen_configure_equivalence` in both COM modes anyway.
- Add the spec delta requirement to `quality/viewer-common`;
  `quality/traceability.tsv` row updated to add `nexigen_canview_tests`,
  `nexigen_logview_tests`, `nexigen_videoview_tests` and mention the shared pane
  descriptor, golden pane lists and process-time helper.
- Update `docs/agents/monitor-tool-recipe.md`: recipe section 6 marks golden pane list
  `[now]` (all three viewers use a headless golden pane-list test and share
  `nexigen::viewer::PaneSpec`); section 10 reuse map points to `tools/viewer-common`
  instead of the non-existent `tools/support/ui`; section 11 records the ADR 0056
  unify/keep decisions; refinement log gets a 2026-12-19 row after apply evidence is
  recorded. Update `docs/agents/quality-gates.md` (viewer-common contents and pane tests,
  `header_ratio` current/ceiling and history), `docs/architecture.md` (viewer-common
  paragraph, logview/canview/videoview viewer sections, remove the stale "shared UI kit
  in tools/support/ui remains deferred" wording and point to ADR 0056 and the pane
  tables; update the Mermaid diagram only where it names shared viewer helpers/PaneSpec),
  `GLOSSARY.md`/`GLOSSARY_RUS.md` (add pane table / golden pane list terms in the viewer
  or tools section; keep vocabulary gate green), and `CHANGELOG.md` under an Unreleased
  section.
- Facts: this change adds two requirements and three scenarios to `quality/viewer-common`
  (requirements 1 508 → 1 510; scenarios 4 301 → 4 304) and one ADR/archive after close
  (ADRs 54 → 55; archived_changes 322 → 323). `capabilities` stays 196; `headers_total`
  620 (567 public + 53 detail), `source_cpp` 249, `modules` 19, `cli_tools` 20 and
  targets/edges 32/68 stay unchanged because no `include/nexigen/` or `src/` file is
  added. `check_architecture_docs.py --root . --write` refreshes generated facts after
  archive; run it twice to confirm idempotence.

### D7. Verification plan

- Headless viewer builds with GUI off: configure `-DNEXIGEN_ENABLE_COM=ON` with
  `NEXIGEN_BUILD_CANVIEW=ON`, `NEXIGEN_CANVIEW_GUI=OFF`, likewise logview/videoview
  (or use `scripts/validate.sh --tier viewers --j 64`); build and run
  `nexigen_viewer_common_tests`, `nexigen_canview_tests`, `nexigen_logview_tests`,
  `nexigen_videoview_tests` and confirm no ImGui/GLFW link edge enters headless targets.
- GUI COM Debug/Release targeted build with all three viewers GUI ON (fresh tree e.g.
  `build-viewers-gui`, `cmake -S . -B build-viewers-gui -G Ninja
  -DCMAKE_BUILD_TYPE=Debug -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_BUILD_CANVIEW=ON
  -DNEXIGEN_CANVIEW_GUI=ON -DNEXIGEN_BUILD_LOGVIEW=ON -DNEXIGEN_LOGVIEW_GUI=ON
  -DNEXIGEN_BUILD_VIDEOVIEW=ON -DNEXIGEN_VIDEOVIEW_GUI=ON`); build the three viewer
  executables and their test targets with `-j 64`; run all `nexigen_canview_*`,
  `nexigen_logview_*`, `nexigen_videoview_*`, `nexigen_viewer_common*` CTests including
  every Xvfb scripted UI test with unchanged names/scripts/exact output strings.
- Static gates: `scripts/run-quality-gates.sh`; `check_complexity.py --threshold 15`
  global green; production scan (`lizard -C 12` excluding tests) for
  `tools/nexigen-canview`, `tools/nexigen-logview`, `tools/nexigen-videoview` and
  `tools/viewer-common` shows 0 warnings; `check_build_budget.py`,
  `check_viewer_duplication.py` (still 3 exceptions), `check_traceability.py`,
  `check_vocabulary.py`, `check_architecture_docs.py`, `check_public_surface.py`
  (567), `check_header_closure.py`, `check_layering.py`, `check_link_graph.py` (19
  modules, 32 targets, 68 edges), `check_configure_equivalence` both COM modes,
  `clang-format --dry-run --Werror` on touched C++ files.
- Coverage: `scripts/validate.sh --tier viewers --j 64`, both stock coverage tiers
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com --j 64`) sequentially
  with `-j 64`, and a viewer-enabled COM coverage tree (`NEXIGEN_BUILD_*VIEW=ON`, GUI
  off) to confirm the `canview`/`logview`/`videoview`/`tools` bucket floors are not
  regressed; extend existing tests if needed, never lower floors.
- Full sequential matrix `scripts/run-test-matrix.sh -j 64` on the final tree (Debug,
  Release `-O3 -march=native -flto` with latency gates, TSan
  `-DNEXIGEN_ENABLE_TSAN=ON`, ASan `-DNEXIGEN_ENABLE_ASAN=ON`; COM/COM-free). Record
  revision/date/host, commands/environment, cell wall times/totals/skips, all eight
  `PASS` and zero failures in `design.md` "Recorded evidence" and `CHANGELOG.md`; no
  generated logs committed. Canonical matrix cells keep optional viewers off, so the
  GUI-on targeted run above supplies UI-script evidence.
- Archive: inspect `git diff --name-status` for planned files only (no `include/nexigen/`,
  `src/`, fixtures or unrelated files), run `openspec validate viewer-ui-convergence
  --strict`, `graphify update .`, archive, then
  `python3 cmake/check_architecture_docs.py --root . --write` and verify facts above;
  re-run `--write`/check idempotently and verify the archived change validates strictly.

## Risks / Trade-offs

- **[Title string drift changes ImGui IDs/layout]** — All table labels are byte-identical
  to the current literals; tests pin them, and the GUI Xvfb scripts/smoke tests verify
  layout behavior. Do not reword labels while moving them.
- **[Headless test target accidentally pulls GUI]** — `ui/pane_table.cpp` and
  `pane_list_test.cpp` include only standard headers + the GUI-free shared header; the
  headless viewer tier and CMake inspection must confirm no ImGui/GLFW in headless test
  targets. Keep `pane_table.cpp` out of `pane_view`-like GUI-only code.
- **[`check_viewer_duplication.py` basename collision]** — Shared
  `include/nexigen/viewer/pane_spec.hpp` collides by basename with videoview's old
  `ui/pane_spec.hpp`; the rename to `ui/pane_table.{hpp,cpp}` resolves it without adding
  an exception. Verify gate output stays `3 exception(s)`.
- **[`header_ratio` ceiling cannot be guessed]** — Update the ceiling only from measured
  output after all four `.cpp` files land; if the denominator differs, record the actual
  measurement and rounded-up ceiling in ADR 0056 rather than relaxing the ceiling.
- **[Shared layer grows into a framework]** — Only `PaneSpec` and `process_cpu_ns` move;
  the inventory table records explicit "keep" decisions and revisit triggers; no generic
  UI framework or font/window helper is introduced.

## Recorded evidence

- **Baseline (2026-12-19, clean `fadcb65`):** 19 modules, 32 targets, 68 edges,
  620 headers (567 public + 53 detail), `source_cpp` 249, 196 capabilities,
  1 508 requirements, 4 301 scenarios, 54 ADRs, 322 archived changes, 20 CLI
  tools; 47 viewer CTest entries; `PaneSpec` only in videoview
  `ui/pane_spec.{hpp,cpp}` (19 + 23 lines); three duplicate `process_cpu_ns()`
  bodies; canview `ui/` 3 801 lines, logview `ui/` 3 428 lines;
  `header_ratio` measured 1.435 (567/395) / ceiling 1.436, `public_headers`
  567, `json_reach_share` 7.9 %, `json_direct_carriers` 16,
  `header_closure_over_50` 3; `check_viewer_duplication.py` 3 exceptions;
  complexity hard gate 15 green. Prototype in scratch worktree confirmed GUI-off
  test targets link no GLFW/OpenGL/ImGui, duplication gate stays at 3
  exceptions after the pane-table rename, and the pane labels are
  byte-identical to the previous literals.
- **Tested revision:** `fadcb65` + working tree; 2026-12-19 on
  `/home/v86e9/projects/nexigen-ecosystem/nexigen-cpp` (32 physical cores / 64
  threads, 122 GiB RAM; GCC 15.2, Ninja, ccache).
- **Headless GUI-off viewers:** `NEXIGEN_ICEORYX2_SOURCE_DIR=...
  scripts/validate.sh --tier viewers --j 64` green (viewers configure 0 s,
  build 4 s, ctest 2 s, 24/24 tests passed); `nexigen_viewer_common_tests`
  built/passed in `build-viewers`; duplication gate 3 exceptions;
  `nexigen_configure_equivalence` passed in COM `build-viewers` and reconfigured
  COM-free `build-verify`.
- **Targeted GUI COM Debug build:** fresh `build-viewers-gui` (all three
  `*_GUI=ON`, offline `FETCHCONTENT_SOURCE_DIR_*` overrides), configure 1.5 s,
  built with `-j 64`; all 47/47
  `nexigen_(canview|logview|videoview|viewer_common)` tests passed in 17.95 s
  including all 22 Xvfb GUI scripted UI tests with unchanged names/scripts/
  output strings (`canview` 19, `logview` 15, `videoview` 11, `viewer-common`
  2).
- **Static gates:** `scripts/run-quality-gates.sh` green (complexity hard gate
  15, naming, result-value, safety traceability, ratchet, flake, traceability,
  vocabulary 346 identifier forms, build budget, definitions support, layering,
  architecture docs, detail privacy, link graph 32 targets / 19 modules,
  JSON-free, header closure, COM dependencies, header prints, public surface
  567, module namespace, viewer duplication 3 exceptions, RTTI, JSON cycles,
  scenario map, JSON field vocabulary); `clang-format --dry-run --Werror` clean
  on all touched/new C++ files; production `lizard -C 12` scan over the four
  viewer tool trees reports 0 warnings (23 279 NLOC, 1 780 functions, mean CCN
  2.9).
- **Coverage:** stock `--tier coverage` 50/50 tests, total 27 711/28 953 = 95.7 %
  (tools 89.8 %); stock `--tier coverage-com` 129/129 tests, total
  39 827/41 863 = 95.1 % (tools 90.8 %, synchro 96.1 %); viewer-enabled COM
  coverage (`build-coverage-viewers`, all viewers GUI off) 154/154 tests,
  `canview` 89.8 % ≥ 89.2, `logview` 86.0 % ≥ 85.5, `videoview` 86.2 % ≥ 85.3,
  `tools` 91.1 % ≥ 90.8 (aggregate 93.4 % below stock 95 % total floor because
  viewer buckets enter the denominator outside stock `coverage-com` scope; no
  floor lowered).
- **Full matrix:** all eight cells PASS with zero failures
  (`NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`).
  `debug-nocom` 126/124/0/2 (skipped `can_vcan_smoke`,
  `nexigen_install_surface_test`), configure 0.2 s / build 0.0 s / ctest 96.8 s
  / wall 97 s; `debug-com` 233/232/0/1 (`can_vcan_smoke`),
  0.3 / 37.2 / 325.2 / 363 s; `release-nocom` 126/124/0/2,
  0.3 / 0.0 / 94.6 / 95 s; `release-com` 233/232/0/1,
  0.4 / 53.1 / 261.9 / 315 s; `tsan-nocom` 126/124/0/2,
  0.3 / 0.0 / 250.0 / 250 s; `tsan-com` 233/232/0/1,
  0.4 / 69.7 / 438.2 / 508 s; `asan-nocom` 126/124/0/2,
  0.2 / 0.0 / 293.8 / 294 s; `asan-com` 233/232/0/1,
  0.3 / 46.0 / 462.2 / 509 s. Canonical cells keep optional viewer GUI targets
  off; the GUI-on targeted run supplies the UI-script evidence.
- **Final facts (after archive 2026-12-19-viewer-ui-convergence):** capabilities
  196 unchanged; requirements 1 508 → 1 510; scenarios 4 301 → 4 304; ADRs
  54 → 55; archived changes 322 → 323; headers 620 (567 public + 53 detail),
  `source_cpp` 249, modules 19, `cli_tools` 20, targets 32 and edges 68
  unchanged; build budget `header_ratio` measured 1.421 (567/399) with ceiling
  1.422, `public_headers` 567, `json_reach_share` 7.9 %, `json_direct_carriers`
  16, `header_closure_over_50` 3. `check_architecture_docs.py --root . --write`
  was run twice after archive (second write updated 0 documents) and
  `openspec validate --archived --strict` flags
  `2026-12-19-viewer-ui-convergence` as valid with its tasks complete while
  older frozen archives remain untouched.
- **File sizes (new files):** shared `pane_spec.hpp` 22 and `process_time.hpp`
  24 lines; canview `ui/pane_table.{hpp,cpp}` 24/34 and
  `tests/pane_list_test.cpp` 40; logview `ui/pane_table.{hpp,cpp}` 24/35 and
  `tests/pane_list_test.{hpp,cpp}` 12/46; videoview `ui/pane_table.{hpp,cpp}`
  24/33 and `tests/pane_list_test.cpp` 28. No generated logs or summaries are
  committed.
