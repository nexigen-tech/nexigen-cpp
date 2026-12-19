// nexigen_viewer_common — shared GUI-free pane descriptor (change
// viewer-ui-convergence).
//
// Tool-private value type shared by the desktop viewers. It carries no GUI or
// domain dependency and no serialization/diagnostic contract: every viewer
// keeps its own fixed pane table and golden pane-list test.
#pragma once

#include <string_view>

namespace nexigen::viewer {

/// @brief One fixed workspace pane descriptor.
///
/// The descriptor pairs the visible window label with the stable identifier
/// used by the viewer's pane dispatcher and lookup helper.
struct PaneSpec {
    std::string_view label{}; ///< Visible window label.
    std::string_view id{};    ///< Stable identifier used by the dispatcher.
};

} // namespace nexigen::viewer
