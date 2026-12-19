/// @file pane_table.hpp
/// @brief Fixed videoview pane table (frame-loop order) and label lookup.
///
/// The table covers fixed workspace panes only; the frame loop dispatches the
/// rows in order.
#pragma once

#include <span>
#include <string_view>

#include <nexigen/viewer/pane_spec.hpp>

namespace nexigen::videoview {

/// @brief Pane table in draw order.
/// @return The fixed four-pane table.
[[nodiscard]] std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept;

/// @brief Look up the visible label of a fixed pane id.
/// @param id Stable pane identifier.
/// @return The pane label, or an empty view when the id is unknown.
[[nodiscard]] std::string_view pane_label(std::string_view id) noexcept;

} // namespace nexigen::videoview
