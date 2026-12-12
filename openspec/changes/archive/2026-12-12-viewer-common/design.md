# Design

## Context

See `proposal.md` for the measured duplication. Constraints that shape the approach:

- `cmake/GuiDependencies.cmake` already pins ImGui, GLFW and ImPlot once and is included only
  when a GUI tool is enabled; headless builds must stay free of OpenGL/GLFW/X11.
- Each viewer already splits into `model/` (pure logic, tested), `backend/` (capture thread),
  `ui/` (ImGui) and a CLI/headless pair — a good shape, just triplicated where the logic is
  generic.
- The near-identical files are plain C++ with no domain coupling: a theme (colors/fonts), a
  splash image loader (PNG via libpng), a trigger that stops the loop after inactivity, and a
  resource guard that tracks file descriptors/handles.
- The truly different parts are 5–29 % similar; sharing them would need an abstraction the
  recipe explicitly warns against ("copying is optional; decomposing is not").
- Tests: 38 files under the viewers, mostly per-viewer model tests; the shared layer gets its
  own test target.

## Goals / Non-Goals

**Goals:**

- One copy of the eight identical files and one `draw_splash`.
- A headless viewer test target that links no GUI dependency.
- A gate so the copies do not reappear, and a recipe rule for the next viewer.

**Non-Goals:**

- Sharing the windows, capture threads, CLI, headless drivers or domain models.
- Moving the CANopen decoders out of `canview` (separate change).
- Unifying `delta_mode`, `timestamp_mode`, `record_kind`, `cli.hpp`, `headless.hpp` in this
  change (40–55 % similar; a follow-up if a third shape appears).
- Changing any UI layout or behavior.

## Decisions

### D1. Location and targets

```
tools/viewer-common/
├── CMakeLists.txt
├── include/nexigen/viewer/        # public headers of the layer
│   ├── eco_trigger.hpp
│   ├── resource_guard.hpp
│   ├── resource_mode.hpp
│   ├── theme.hpp
│   └── splash_image.hpp
├── src/                           # theme.cpp, splash_image.cpp, resource_guard.cpp
├── tests/                         # one headless model test + one windowless palette
│                                  # test (needs an ImGui context, no window; GUI-gated)
└── assets/nexigen_splash.png      # the single splash bitmap
```

Two targets: `nexigen_viewer_common` (no GUI) and `nexigen_viewer_common_ui` (links
`nexigen_imgui`, `nexigen_glfw`, `PNG::PNG`, built only under the GUI gate). Namespace
`nexigen::viewer`.

*Alternative:* put the shared files under `tools/detail/`. Rejected: `tools/detail` is the
CLI/tool helper area; a viewer layer with headers and tests deserves its own directory and
target.

### D2. GUI-free core first, UI second

`eco_trigger`, `resource_guard`, `resource_mode` have no ImGui dependency and are used by the
headless paths and tests; they go to `nexigen_viewer_common`. `theme`, `splash_image` and
`draw_splash` need ImGui/GLFW and go to `nexigen_viewer_common_ui`. This preserves the
project's "headless builds stay free of the GUI stack" rule and keeps the viewer test binaries
light.

### D3. `draw_splash` becomes one function with the union of the parameters

The two current versions differ: one takes `const SplashImage&`, the other
`const SplashImage&, UiState&` (for fade timing). The shared version takes
`const SplashImage&, float alpha` and each caller computes the alpha from its own state; that
removes the duplicate without inventing a shared `UiState`. It paints the dark stage and the
aspect-fitted image into the background draw list (the `canview` shape) with the stage colour
kept as the former `canview` constant `IM_COL32(8, 10, 12, 255)`; `logview`'s former window
background `(0.06, 0.07, 0.08)` is not kept, and no test asserts pixels.

### D4. Migration is per file group, not per viewer

The migration moves one logical group at a time across all viewers that have it:

1. `eco_trigger` (3 copies),
2. `resource_guard` + `resource_mode` (3 copies each),
3. `theme` (2), `splash_image` (2), then `draw_splash`,
4. the gate and the recipe.

Each group is built and tested in the headless and GUI viewer trees before the next one
starts. The implemented change lands as one reviewable working-tree change with that group
order visible in the verification log, rather than as one commit per group; a per-viewer
migration would leave the tree with two locations for the same file for longer.

### D5. The duplication gate reads the shared payload by path

`cmake/check_viewer_duplication.py` compares each `tools/nexigen-<viewer>/` file with the
shared layer twice: by exact relative path (the per-viewer `CMakeLists.txt`), and by file name
against the shared payload under `include/nexigen/viewer/` and `src/` (a viewer's
`ui/theme.cpp` therefore finds the layer's `src/theme.cpp`, which a pure relative-path rule
would miss). It fails on a collision unless the pair is in
`cmake/viewer-duplication-exceptions.tsv` with a reason. It also fails when a shared file
disappears while a viewer still references it.

### D6. Tests move with the code

The shared layer gets a headless test target for the trigger, the guard and the resource mode
(the parts testable without a window), plus a windowless palette test for the theme (it needs
only an ImGui context and links the GUI target from a GUI tree). The splash loader needs an
OpenGL context and stays covered by the GUI splash smoke tests. The viewers keep their model
tests. Coverage for `tools/` is already scored, so the new files need tests from the first
commit.

## Risks / Trade-offs

- **[The shared layer grows into a framework]** → the rule in the recipe is "generic
  infrastructure only; domain stays with the viewer", and the gate plus review of new files
  keeps it small. Anything that needs a viewer's model does not belong there.
- **[Two targets complicate the build]** → the GUI target is included only under the existing
  `NEXIGEN_BUILD_*_GUI` gates; headless configurations see one more static library.
- **[`draw_splash` signature change surprises a caller]** → both call sites are updated in the
  same commit and the splash smoke test covers it.
- **[Exceptions list becomes a loophole]** → rows require a reason and the list is small by
  construction (the viewers' `tests/main.cpp` shape); a new row is reviewed.
- **[The remaining near-similar files stay duplicated]** → accepted and measured; a follow-up
  decides per file when a third shape appears.

## Migration Plan

1. Create the directory, targets and the GUI gate; build all three viewers against the empty
   layer.
2. Move the GUI-free group and the UI group in six commits; each keeps the full suite green.
3. Add the gate, the shared tests, and the recipe/ADR documentation.
4. Rollback: each group is an independent commit; the copies return with it.

## Open Questions

- Whether `delta_mode`/`timestamp_mode`/`record_kind` (40–55 % similar) should be unified in a
  follow-up. Decided after the first three viewers use the common layer for a cycle.
- Whether the CANopen decoders should move to `nexigen::canopen::decode` in the same series.
  Deferred: it needs an interface review, not a file move.
