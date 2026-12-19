# quality/viewer-common Specification

## Purpose

Defines the shared layer for the desktop viewers: what belongs in it, how it is split between
GUI-owning and GUI-free parts, what stays with each viewer, and how the repository prevents
the copies from coming back.

## Requirements

### Requirement: The viewer layer has a GUI-free core and a GUI-only part

The shared viewer layer SHALL provide a target that carries no GUI dependency (trigger,
resource guard and resource mode state) and a separate target that carries the GUI types
(theme, splash image and splash rendering). A headless build and a viewer's non-GUI tests
SHALL link only the first target and SHALL NOT inherit OpenGL, GLFW or X11.

#### Scenario: Headless builds stay GUI-free

- **WHEN** the tree is configured with every GUI viewer disabled and the viewer tests are built
- **THEN** no target in the build links the GUI target, and the configure reports no OpenGL, GLFW or X11 dependency

#### Scenario: The GUI part is built only with a viewer

- **WHEN** a GUI viewer is enabled
- **THEN** the GUI target is built and linked into that viewer, and no other target links it

### Requirement: Files identical across viewers exist only in the shared layer

A file that two or more viewers carry with the same relative path and essentially the same
content (theme, splash image, eco trigger, resource guard, resource mode) SHALL live only in
the shared layer. A viewer SHALL include the shared header instead of carrying a copy.

#### Scenario: A viewer no longer carries the theme

- **WHEN** the files under `tools/nexigen-*/ui/` are listed
- **THEN** `theme.cpp` and `theme.hpp` exist only under `tools/viewer-common/`

#### Scenario: The resource guard has one implementation

- **WHEN** the resource guard implementation is searched for
- **THEN** exactly one definition exists, in the shared layer, and all three viewers use it

#### Scenario: Splash rendering is written once

- **WHEN** the splash rendering function is searched for
- **THEN** it is defined once in the GUI part of the shared layer

### Requirement: A viewer keeps only its own behavior

A viewer SHALL keep its window, capture thread, command line, headless driver, entry point and
domain model. The shared layer SHALL NOT depend on a specific viewer or on a viewer's domain
model.

#### Scenario: The shared layer has no viewer dependency

- **WHEN** the include graph of the shared layer is inspected
- **THEN** it includes no header from `tools/nexigen-canview`, `tools/nexigen-logview` or `tools/nexigen-videoview`

#### Scenario: Windows remain viewer-specific

- **WHEN** the window sources are compared across viewers
- **THEN** each viewer has its own window source and none is shared

### Requirement: Duplication is checked

The repository SHALL fail the check when a viewer file duplicates a shared file — the same
relative path, or the same file name as a shared payload under `include/` or `src/` — unless
the pair is recorded as an intentional exception with a reason. A new viewer SHOULD start from
the shared layer; the monitor-tool recipe states this.

#### Scenario: A copied file fails the check

- **WHEN** a viewer adds `ui/theme.cpp` again while the shared layer owns it
- **THEN** the duplication check fails and names the viewer file and the shared file

#### Scenario: An exception is recorded

- **WHEN** a viewer legitimately needs a same-named file that is not the shared one (for example the per-viewer `CMakeLists.txt`)
- **THEN** the exception list carries a reason and the check passes for that pair

#### Scenario: A new viewer follows the recipe

- **WHEN** a fourth viewer is added
- **THEN** the recipe requires it to use the shared layer from its first commit, and the check verifies it

### Requirement: The shared viewer vocabulary follows the serialization contract

The layer's `EcoTrigger` and `ResourceMode` enums SHALL provide canonical `to_string` and
`from_string`, a `std::formatter` specialization and non-throwing ADL `to_json`/`from_json`
under `JSON_NOEXCEPTION=1`; hostile JSON SHALL leave the target unchanged. `ResourceGuard`,
`ResourceGuardConfig` and `SplashImage` SHALL provide a `to_string()` member and a free
`to_string(const T&)`.

#### Scenario: Enum names round-trip through text, formatter and JSON

- **WHEN** every `EcoTrigger` and `ResourceMode` value passes through `to_string`, `from_string`, the formatter and `to_json`/`from_json`
- **THEN** the canonical lowercase name and the original value are recovered

#### Scenario: Hostile enum JSON is ignored

- **WHEN** `from_json` receives a non-string value or an unknown name
- **THEN** the target keeps its previous value and no exception escapes

#### Scenario: Diagnostics render the guard and the splash image

- **WHEN** `ResourceGuard`, `ResourceGuardConfig` and an empty `SplashImage` are rendered
- **THEN** the member and free `to_string` return the same text with their state

### Requirement: The shared viewer layer owns the GUI-free pane descriptor

The shared viewer layer SHALL provide the GUI-free `PaneSpec` descriptor (`label`, `id`) in `nexigen/viewer/pane_spec.hpp`, available through `nexigen_viewer_common` with no OpenGL, GLFW or ImGui dependency.

#### Scenario: Shared pane descriptor stays GUI-free

- **WHEN** the shared layer headers and viewer test targets are compiled with every GUI viewer disabled
- **THEN** `nexigen/viewer/pane_spec.hpp` is available through `nexigen_viewer_common`, defines `nexigen::viewer::PaneSpec` with `label` and `id`, and no headless target linking the shared layer inherits OpenGL, GLFW or ImGui

### Requirement: Viewers pin fixed panes with a golden pane list

Each GUI viewer SHALL keep its own fixed pane table in draw order and expose `pane_specs()` and `pane_label(id)`. Fixed pane window titles and default dock-layout names SHALL use the table labels. Dynamic per-view windows, modal/popup windows and conditional auxiliary panels SHALL stay outside the table. Every viewer SHALL ship a headless golden pane-list test pinning its exact labels, ids and order.

#### Scenario: Golden pane lists pin each viewer's fixed panes

- **WHEN** `nexigen_canview_tests`, `nexigen_logview_tests` and `nexigen_videoview_tests` run without a display
- **THEN** each viewer's `pane_specs()` matches its checked-in expected labels, ids and order (`canview`: Toolbar, Channels & CANopen, Inspector, Status, Heatmap; `logview`: Toolbar, Sources, Workspace, Inspector, Minimap, Status; `videoview`: Streams, Video, Controls, Stats) and `pane_label()` round-trips every id with an empty result for an unknown id

#### Scenario: Fixed pane titles and dock names come from the pane table

- **WHEN** a viewer draws its fixed panes and builds its default dock layout
- **THEN** each fixed window title and dock target uses the `PaneSpec` label from that viewer's pane table, and existing scripted UI test names, scripts and exact output lines remain unchanged
