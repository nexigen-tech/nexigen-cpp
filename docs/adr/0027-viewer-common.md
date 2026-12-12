# ADR 0027 — The shared viewer layer (`tools/viewer-common`)

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `tools/viewer-common/`, `tools/nexigen-canview/`, `tools/nexigen-logview/`,
  `tools/nexigen-videoview/`, `tools/CMakeLists.txt`,
  `cmake/check_viewer_duplication.py`, `cmake/viewer-duplication-exceptions.tsv`,
  `scripts/run-quality-gates.sh`, `docs/agents/monitor-tool-recipe.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `CHANGELOG.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/viewer-common`
- **Gate:** `cmake/check_viewer_duplication.py` (`nexigen_viewer_duplication_gate`)

## Context

The three desktop viewers are the largest block of code in the tree and the last
place without an architecture: `canview` 28 101 lines, `logview` 20 678,
`videoview` 6 121 — **54 900 lines**, of which the GUI windows alone are 6 826.
Each viewer grew its own copy of the same small helpers, and the copies have
already drifted: the `canview` resource guard is the only one with
`note_input()`, and `videoview` keeps a different private decomposition of the
same state machine.

The truly different parts are 1–29 % similar (`ui/*_window.cpp` 5 %,
`backend/capture_thread.cpp` 27 %, `cli.cpp` 15 %, `headless.cpp` 9 %,
`main.cpp` 11–29 %). Those are genuinely different programs and stay with their
viewer; the monitor-tool recipe's own rule applies — *copying is optional;
decomposing is not*.

## Baseline

Measured on 2026-12-12 against commit `ef0241d`, with a `difflib` comparison
over name-normalised files: every file is read as text, `canview`/`logview`/
`videoview` (case-insensitive) and `CanView`/`LogView`/`VideoView` are replaced
with `VIEWER`/`ViewerView`, the result is split into lines, and
`difflib.SequenceMatcher(None, a, b).ratio()` is taken over the line lists. Paths
are relative to each viewer. Viewer sizes are `wc -l` over every file under the
viewer directory (assets included).

| Viewer | Lines | Files (C++) |
|---|---:|---:|
| `nexigen-canview` | 28 101 | 129 |
| `nexigen-logview` | 20 678 | 68 |
| `nexigen-videoview` | 6 121 | 52 |

**26 C++ relative paths exist in two or three viewers.** Eight of them are
84–100 % identical; the remaining eighteen are 1–55 % similar and stay
per-viewer.

| File | Copies | Lines per copy | Similarity |
|---|---:|---:|---:|
| `ui/theme.cpp` | 2 | 56 | **100 %** |
| `ui/theme.hpp` | 2 | 9 | **100 %** |
| `ui/splash_image.cpp` | 2 | 94 | 98 % |
| `ui/splash_image.hpp` | 2 | 68 | **100 %** |
| `model/eco_trigger.hpp` | 3 | 90 / 87 / 89 | 97–98 % (`canview`/`logview`) |
| `model/resource_guard.cpp` | 3 | 143 / 127 / 141 | 84 % (`canview`/`logview`) |
| `model/resource_guard.hpp` | 3 | 109 / 102 / 108 | 97 % |
| `model/resource_mode.hpp` | 3 | 86 / 83 / 83 | 97 % |

Removing the duplicate copies deletes **1 054 lines**: the two extra copies of
the three GUI-free helpers (820 lines), the duplicate UI helper copies (227
lines; one moved copy replaces both), and the second `draw_splash` (7 lines). In
addition `draw_splash` is implemented twice (both windows, different signatures)
and `draw_minimap`/`draw_status` exist twice — the same rendering idea written
twice.

The remaining shared paths are not candidates: `model/delta_mode.hpp` 54 %,
`model/timestamp_mode.hpp` 54 %, `model/record_kind.hpp` 37 %, `headless.hpp`
35 %, `tests/main.cpp` 23 %, `cli.hpp` 10 %, `cli.cpp` 1 %, `headless.cpp` 7 %,
`backend/capture_thread.cpp` 1 %; the window sources (`ui/canview_window.cpp`
3 460 lines vs `ui/logview_window.cpp` 3 014) are 5 % similar.

The GUI dependencies are already pinned once in `cmake/GuiDependencies.cmake`
and included only when a GUI tool is enabled; headless builds never reach it.
The viewers follow that rule individually but share none of their own code.

## Decision

### D1. Location and targets

```
tools/viewer-common/
├── CMakeLists.txt                 # nexigen_viewer_common, nexigen_viewer_common_ui
├── assets/nexigen_splash.png      # the single splash bitmap
├── include/nexigen/viewer/
│   ├── eco_trigger.hpp
│   ├── resource_guard.hpp
│   ├── resource_mode.hpp
│   ├── theme.hpp
│   └── splash_image.hpp           # also declares draw_splash
├── src/{resource_guard,theme,splash_image}.cpp
└── tests/{viewer_common_test,viewer_common_ui_test}.cpp
```

Two targets in namespace `nexigen::viewer`:

- `nexigen_viewer_common` — static, no GUI. Links `nexigen_core` only. Built
  whenever at least one viewer is enabled.
- `nexigen_viewer_common_ui` — static, links `nexigen_imgui`, `nexigen_glfw`
  and `PNG::PNG`, created only when a viewer window is enabled, so a headless
  tree never reaches `imgui.h`, GLFW or OpenGL through this directory.

`tools/viewer-common` is added by `tools/CMakeLists.txt` only when a viewer
option is ON: the layer has no other consumer, and a tree without viewers does
not compile it.

*Alternative:* put the shared files under `tools/detail/`. Rejected:
`tools/detail` is the CLI/tool helper area; a viewer layer with headers and
tests deserves its own directory and target.

### D2. GUI-free core first, UI second

`eco_trigger`, `resource_guard` and `resource_mode` have no ImGui dependency and
are used by the headless paths and tests; they form the base target. `theme`,
`splash_image` and `draw_splash` need ImGui/GLFW and form the UI target. This
preserves the project's "headless builds stay free of the GUI stack" rule and
keeps the viewer test binaries light. The headless test target links only the
base target; the palette test links the UI target but opens no window (an ImGui
context is enough).

### D3. `draw_splash` becomes one function with the union of the parameters

The two implementations differed in signature and in how they drew: `canview`
painted the background draw list, `logview` opened a fullscreen window and set
`UiState::splash_aspect_fit`. The shared version takes
`(const SplashImage&, float alpha)` and paints the centred, aspect-fitted image
plus the dark stage into the background draw list with the tint alpha, so it
needs no shared `UiState` and works in any frame phase. The stage colour is the
former `canview` constant `IM_COL32(8, 10, 12, 255)`; `logview` previously used
its window background `(0.06, 0.07, 0.08)`, and no test asserts pixels. Each
caller computes its own opacity (both pass `1.0F` today) and updates its own
state; `logview` sets `splash_aspect_fit` itself.

### D4. Migration is per file group, not per viewer

Each step moves one logical group across every viewer that has it: the trigger,
then the guard and mode, then the theme, the splash image and the render, then
the gate and the recipe. Every step compiles and keeps the suite green; a
per-viewer migration would leave the tree with two locations for one file for
longer.

### D5. The duplication gate reads the shared payload by path

`cmake/check_viewer_duplication.py` compares each `tools/nexigen-<viewer>/` file
with the shared layer twice: by basename against the payload under
`include/nexigen/viewer/` and `src/` (a viewer's `ui/theme.cpp` therefore finds
`src/theme.cpp`), and by exact relative path for everything else (the
per-viewer `CMakeLists.txt`). A collision fails unless the pair is in
`cmake/viewer-duplication-exceptions.tsv` with a reason; stale rows fail. The
gate also fails when a viewer includes a `nexigen/viewer/...` header the layer
does not ship, and its `--self-test` covers the copy, the exception, the missing
reason, the stale row, the unknown viewer and the missing header. It runs in
`scripts/run-quality-gates.sh`, CI and as `nexigen_viewer_duplication_gate`.

### D6. Tests move with the code

`nexigen_viewer_common_tests` drives the trigger/mode vocabularies and the guard
state machine (entry, refresh, exit, the recompute gate, `note_input`, reset)
without a window. `nexigen_viewer_common_ui_tests` pins the theme palette and
style metrics, which the UI smoke tests cannot see. The per-viewer tests stay
with their viewer; the moved files keep their bodies verbatim, so the existing
guard tests in all three viewers are the behavior oracle.

## Alternatives considered

- **A fourth copy for `videoview`'s resource guard.** Rejected: it is the same
  state machine with a different private decomposition; the union keeps
  `canview`'s `note_input` and the behavior every existing test asserts.
- **Keeping the shared headers in each viewer's `model/` and only sharing the
  `.cpp`.** Rejected: the type identities and the JSON/`std::formatter` glue
  would stay duplicated and the gate could not name one owner.
- **Sharing by copying the layer into a new viewer at creation.** Rejected: the
  recipe now requires a new viewer to start on the layer (`check_viewer_duplication.py`).

## Consequences

- A change to a shared file compiles one translation unit and relinks the
  library and its consumers; no viewer translation unit is rebuilt. Verified by
  touching `src/theme.cpp`: one compile, `nexigen_viewer_common_ui` re-archived,
  the two viewer executables relinked.
- Two targets, one of them behind the existing viewer GUI gates. A headless
  configure sees one more static library and the headless tests; the GUI target
  is absent (`ninja -t targets` shows no `nexigen_viewer_common_ui`).
- The `tools/` header-to-`.cpp` ratio moved from 1.5703 to 1.5791 because the
  change removes eight more tool translation units than it adds (the duplicate
  implementations). `quality/build-budget.tsv` records the new measured value;
  the 1.4 target and its date are unchanged.
- The duplicate `draw_splash` is gone; `canview` and `logview` each keep their
  own splash loop and counters, and logview's splash test still asserts the
  aspect-fit flag, which its caller now sets.

## Measured result

Measured on 2026-12-12 after the migration, same method as the baseline:

| Metric | Before | After |
|---|---:|---:|
| `canview` C++ lines | 21 160 | 20 491 |
| `logview` C++ lines | 13 772 | 13 121 |
| `videoview` C++ lines | 5 939 | 5 518 |
| Viewer C++ total | 40 871 | 39 130 |
| Shared C++ relative paths | 26 | 18 |
| Copies of `resource_guard.cpp` | 3 | 1 |
| `draw_splash` definitions | 2 | 1 |
| Shared layer (source + headers) | — | 681 lines |
| Shared layer tests | — | 240 lines |

Net repository change: 1 741 viewer lines removed, 681 shared lines added, so
about **1 060 lines less** and one owner for each of the eight files (the
estimate was 1 054).

## Non-goals

- Sharing the windows, capture threads, command line, headless drivers or domain
  models: they are 1–29 % similar and stay with their viewer.
- Unifying `delta_mode`, `timestamp_mode`, `record_kind`, `cli.hpp` and
  `headless.hpp` (23–55 % similar): a follow-up decides per file when a third
  shape appears.
- Moving the CANopen decoders (2 300 lines) out of `canview` into
  `nexigen::canopen`: a separate change with its own interface review.

## Open questions

- Whether the near-similar enums should be unified after the three viewers use
  the layer for a cycle.
- Whether the CANopen decoders should move to `nexigen::canopen::decode` in the
  same series. Deferred: it needs an interface review, not a file move.

