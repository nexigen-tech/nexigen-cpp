# Spec Delta

## ADDED Requirements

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
