/// @file pane_table.hpp
/// @brief Fixed canview workspace pane table (draw order) and label lookup.
///
/// The table covers fixed workspace panes only. Dynamic per-view windows,
/// modal/popup windows and conditional auxiliary windows keep their own names.
#pragma once

#include <span>
#include <string_view>

#include <nexigen/viewer/pane_spec.hpp>

namespace nexigen::canview {

/// @brief Fixed canview workspace pane table in draw order.
/// @return The five fixed panes.
[[nodiscard]] std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept;

/// @brief Look up the visible label of a fixed pane id.
/// @param id Stable pane identifier.
/// @return The pane label, or an empty view when the id is unknown.
[[nodiscard]] std::string_view pane_label(std::string_view id) noexcept;

} // namespace nexigen::canview
