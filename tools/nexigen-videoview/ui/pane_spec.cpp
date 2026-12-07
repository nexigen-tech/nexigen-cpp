// nexigen-videoview — pane table implementation (change video-streams).
#include "pane_spec.hpp"

#include <array>

namespace nexigen::videoview {

namespace {

constexpr std::array<PaneSpec, 4> kPanes{{
    {"Streams", "draw_stream_list"},
    {"Video", "draw_video"},
    {"Controls", "draw_controls"},
    {"Stats", "draw_stats"},
}};

} // namespace

std::span<const PaneSpec> pane_specs() noexcept {
    return kPanes;
}

} // namespace nexigen::videoview
