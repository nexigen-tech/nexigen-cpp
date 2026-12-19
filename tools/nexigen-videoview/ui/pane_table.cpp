/// @file pane_table.cpp
/// @brief Fixed videoview pane table and label lookup.
#include "pane_table.hpp"

#include <array>

namespace nexigen::videoview {

namespace {

constexpr std::array<nexigen::viewer::PaneSpec, 4> kPanes{{
    {"Streams", "draw_stream_list"},
    {"Video", "draw_video"},
    {"Controls", "draw_controls"},
    {"Stats", "draw_stats"},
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

} // namespace nexigen::videoview
