# Proposal

## Why

The three viewers are the largest block of code in the tree and the last place without an
architecture: `canview` 28 099 lines, `logview` 20 676, `videoview` 6 121 — **54 896 lines**,
of which the GUI windows alone are 7 499. Measured on 2026-12-12 (normalised for the viewer
name, `difflib` similarity):

- **26 relative paths exist in two or three viewers.**
- **Eight of them are 84–100 % identical:**

| File | Copies | Lines | Similarity |
|---|---:|---:|---|
| `ui/theme.cpp` | 2 | 56 | **100 %** |
| `ui/theme.hpp` | 2 | 9 | **100 %** |
| `ui/splash_image.cpp` | 2 | 94 | 98 % |
| `ui/splash_image.hpp` | 2 | 68 | **100 %** |
| `model/eco_trigger.hpp` | 3 | 266 | 97 % |
| `model/resource_guard.cpp` | 3 | 411 | 84 % |
| `model/resource_guard.hpp` | 3 | 319 | 97 % |
| `model/resource_mode.hpp` | 3 | 252 | 97 % |

Removing the duplicate copies would delete **1 054 lines** at zero semantic risk. In
addition, `draw_splash` is implemented in both windows (each with its own signature), and
`draw_minimap`/`draw_status` exist twice — the same rendering idea written twice.

The parts that are **not** duplicated are equally clear: `ui/*_window.cpp` are 5 % similar
(3 460 vs 3 014 lines), `backend/capture_thread.cpp` 27–29 %, `cli.cpp` 15 %, `headless.cpp`
9 %, `main.cpp` 11 %. Those are genuinely different programs, and the recipe's own guidance
applies: *copying is optional; decomposing is not*.

The project already shares the GUI dependencies (`cmake/GuiDependencies.cmake` pins ImGui,
GLFW, ImPlot once) and explicitly requires headless builds to stay free of OpenGL/GLFW/X11.
The viewers follow that rule individually but share nothing of their own code.

## What Changes

- Add **`tools/viewer-common/`** with two targets:
  - `nexigen_viewer_common` — no GUI dependency: `eco_trigger`, `resource_guard`,
    `resource_mode` (and the near-similar mode/kind enums if they unify cleanly);
  - `nexigen_viewer_common_ui` — GUI only: `theme`, `splash_image`, and one shared
    `draw_splash`.
  The UI target links `nexigen_imgui` and `nexigen_glfw` and is built only when a GUI viewer
  is enabled; headless builds and viewer tests link only the base target.
- Move the eight identical files there and delete the copies; viewers include the shared
  headers. `draw_splash` moves to the UI target once and both windows call it.
- Keep in each viewer what is genuinely its own: the window, `capture_thread`, `cli`,
  `headless`, `main`, and the domain model (`model/` 76 / 52 / 29 files).
- Add a **duplication gate**: no file under `tools/nexigen-<viewer>/` may share a relative
  path with `tools/viewer-common/`, and a new file above a recorded size that duplicates a
  common file fails. The vetted exceptions (viewer-specific files with the same relative path)
  are listed with a reason.
- Record the extraction rule in `docs/agents/monitor-tool-recipe.md` (the recipe that governs
  new viewers): a new viewer starts on `viewer-common` for these files from its first commit.
- Update `docs/agents/architecture-rules.md` (tools layer may have a shared library; it must
  not depend on a specific viewer), the changelog, the glossary, and add an ADR.

Non-goals: sharing the windows, the capture threads, the CLI or the domain models;
moving the 23 CANopen decoder files (2 300 lines) out of `canview` into `nexigen::canopen`
(a separate change that needs its own interface review); changing any viewer behavior or UI
layout.

## Capabilities

### New Capabilities

- `quality/viewer-common`: the shared viewer layer (which files live there, the GUI/non-GUI
  split, that viewers do not carry copies, and the rule a new viewer follows).

### Modified Capabilities

None.

## Impact

- **Performance / latency / memory:** none. Viewers are host tools, not hot-path code; the
  moved files are UI state and resource guards. No behavior change.
- **Compile time:** negligible either way; the shared targets compile once instead of 2–3
  times, and a change to `theme` no longer rebuilds three tools.
- **Observability:** none.
- **APIs:** internal to `tools/`; no installed header and no library target changes. The new
  targets are tool-private and not exported.
- **Code:** new `tools/viewer-common/{include,src,tests}`, deletions of eight duplicate files
  across three viewers, `tools/CMakeLists.txt`, three viewer `CMakeLists.txt`, and the
  `draw_splash` call sites.
- **Docs:** ADR (next free number), `docs/agents/monitor-tool-recipe.md` (refinement log),
  `docs/agents/architecture-rules.md`, `docs/architecture.md` (tools layer), `CHANGELOG.md`,
  `GLOSSARY.md` / `GLOSSARY_RUS.md`.

## Measured effect

- −1 054 lines of duplicates (1.9 % of the viewers, ~19 % of the three `model/` and `ui/`
  helper layers), three copies of `eco_trigger`/`resource_guard`/`resource_mode` reduced to
  one.
- One `draw_splash` instead of two.
- A new viewer starts with the shared layer already in place, which is exactly what the
  monitor-tool recipe was written to make possible.
