# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "Viewer trees" means
`build-viewers` (headless model/runtime tests), a GUI tree with `NEXIGEN_BUILD_CANVIEW=ON`,
`NEXIGEN_BUILD_LOGVIEW=ON`, `NEXIGEN_BUILD_VIDEOVIEW=ON`, and one Sanitizer tree. The full
suite is the behavior oracle: the viewers are UI code, so a layout change is visible only if a
test asserts it — the moved files must therefore keep their bodies verbatim.

## 1. Baseline and skeleton

- [x] 1.1 Record the baseline in the ADR draft: the three viewer sizes (28 099 / 20 676 / 6 121), the 26 shared relative paths, the eight files at 84–100 % similarity with their line counts, the 1 054 removable lines, and the window/capture/cli similarity figures; verify each number reproduces with the similarity method recorded in the ADR (difflib over name-normalised files, paths relative to each viewer).
- [x] 1.2 Create `tools/viewer-common/` with `include/nexigen/viewer/`, `src/`, `tests/`, a CMake file defining `nexigen_viewer_common` (no GUI) and `nexigen_viewer_common_ui` (behind the GUI gate, links `nexigen_imgui`, `nexigen_glfw`, `PNG::PNG`), and wire it into `tools/CMakeLists.txt`; verify the configure succeeds in headless and GUI trees and that the GUI target is absent from a headless configure.
- [x] 1.3 Add a headless test target for the shared layer (a placeholder test that passes) and register it in CTest; verify `ctest -R viewer_common` runs in the headless tree without linking the GUI target.

## 2. Move the GUI-free group

- [x] 2.1 Move `model/eco_trigger.hpp` into `include/nexigen/viewer/` verbatim (three copies deleted), update the three viewers' includes, and verify all three build, their trigger tests pass and the file exists in exactly one place.
- [x] 2.2 Move `model/resource_guard.{hpp,cpp}` and `model/resource_mode.hpp` into the shared layer (three copies each), update the viewers, and verify the guard tests pass in all three and the resource-mode parsing behaves identically.
- [x] 2.3 Add shared tests for the trigger, the guard and the resource mode (the parts testable without a window); verify they pass in the headless tree and raise the `tools` coverage floor if the gate asks.

## 3. Move the GUI group

- [x] 3.1 Move `ui/theme.{hpp,cpp}` into the UI target (two copies deleted) and update `canview` and `logview`; verify both GUI trees build and the theme looks unchanged (the colours are asserted by a small unit test on the palette table).
- [x] 3.2 Move `ui/splash_image.{hpp,cpp}` into the UI target and verify the splash renders from the bundled PNG in both GUI trees.
- [x] 3.3 Replace the two `draw_splash` implementations with one in the UI target that takes `const SplashImage&` and `float alpha`; update both call sites to compute their alpha; verify the splash smoke tests pass and no viewer defines `draw_splash` any more.

## 4. Gate and recipe

- [x] 4.1 Implement `cmake/check_viewer_duplication.py` (relative-path collisions between `tools/nexigen-*/` and `tools/viewer-common/`, exceptions with a reason, a reference to a missing shared file fails) with a self-test; verify it passes on the migrated tree and fails when `ui/theme.cpp` is copied back.
- [x] 4.2 Wire the gate into `scripts/run-quality-gates.sh`, CI and a CTest entry; verify the runner prints the line and the test reports skipped without Python.
- [x] 4.3 Update `docs/agents/monitor-tool-recipe.md` (a new viewer starts on `viewer-common` for the listed files; add a refinement-log entry), `docs/agents/architecture-rules.md` (the tools layer may share generic infrastructure and must not depend on one viewer), and `docs/agents/quality-gates.md` (new gate row); verify all three name the directory, the targets and the gate.

## 5. Verify, record, close

- [x] 5.1 Verify no viewer still carries a copy: list `tools/nexigen-*/ui` and `tools/nexigen-*/model` and confirm the eight shared files are absent; verify all three viewers and the full suite pass in the GUI and Sanitizer trees.
- [x] 5.2 Measure the result: viewer line counts (expect about 1 050 fewer), the number of shared paths, and the build of a shared-file change (one target instead of three); record before/after in the ADR.
- [x] 5.3 Write `docs/adr/0027-viewer-common.md` (the layer, the GUI/non-GUI split, the `draw_splash` union, the gate, the non-goals); verify the ADR names the gate so the traceability check accepts it.
- [x] 5.4 Update `CHANGELOG.md`, `docs/architecture.md` (tools layer diagram), `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.5 Run `openspec validate viewer-common --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green, the coverage floors hold for `tools`, and no other baseline changed.

## Workflow follow-up

- Archive the change after review (`openspec archive viewer-common`); archiving syncs `quality/viewer-common` into `openspec/specs/`.
- Open separate changes for the CANopen decoder extraction and, if a third shape appears, the `delta_mode`/`timestamp_mode`/`record_kind` unification.
