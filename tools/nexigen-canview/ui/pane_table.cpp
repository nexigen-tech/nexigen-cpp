/// @file pane_table.cpp
/// @brief Fixed canview workspace pane table and label lookup.
#include "pane_table.hpp"

#include <array>

namespace nexigen::canview {

namespace {

constexpr std::array<nexigen::viewer::PaneSpec, 5> kPanes{{
    {"Toolbar", "draw_toolbar"},
    {"Channels & CANopen", "draw_channels"},
    {"Inspector", "draw_inspector"},
    {"Status", "draw_status"},
    {"Heatmap", "draw_heatmap"},
}};

} // namespace

std::span<const nexigen::viewer::PaneSpec> pane_specs() noexcept {
    return kPanes;
}

std::string_view pane_label(std::string_view id) noexcept {
    for (const auto& pane : kPanes) {
        if (pane.id == id) {
            return pane.label;
        }
    }
    return {};
}

} // namespace nexigen::canview
