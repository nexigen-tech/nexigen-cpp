/// @file pane_table.cpp
/// @brief Fixed logview workspace pane table and label lookup.
#include "pane_table.hpp"

#include <array>

namespace nexigen::logview {

namespace {

constexpr std::array<nexigen::viewer::PaneSpec, 6> kPanes{{
    {"Toolbar", "draw_global_toolbar"},
    {"Sources", "draw_sources"},
    {"Workspace", "draw_workspace"},
    {"Inspector", "draw_inspector"},
    {"Minimap", "draw_minimap"},
    {"Status", "draw_status"},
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

} // namespace nexigen::logview
