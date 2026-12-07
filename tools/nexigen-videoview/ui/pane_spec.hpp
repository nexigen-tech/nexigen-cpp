// nexigen-videoview — pane table (change video-streams).
#pragma once

#include <span>
#include <string_view>

namespace nexigen::videoview {

/// @brief One pane in the fixed frame-loop sequence.
struct PaneSpec {
    std::string_view label{}; ///< Visible label.
    std::string_view id{};    ///< Stable identifier used by the dispatcher.
};

/// @brief Pane table in draw order.
/// @return The fixed four-pane table.
[[nodiscard]] std::span<const PaneSpec> pane_specs() noexcept;

} // namespace nexigen::videoview
