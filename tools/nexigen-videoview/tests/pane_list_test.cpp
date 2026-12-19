// nexigen-videoview — golden pane-list test (change video-streams).
#include <array>
#include <cstddef>
#include <string_view>

#include "pane_table.hpp"
#include "suite.hpp"

namespace nexigen::videoview::tests {

void test_pane_list() {
    constexpr std::array<std::string_view, 4> expected_labels{
        {"Streams", "Video", "Controls", "Stats"}};
    constexpr std::array<std::string_view, 4> expected_ids{
        {"draw_stream_list", "draw_video", "draw_controls", "draw_stats"}};
    const auto panes = pane_specs();
    NX_CHECK(panes.size() == expected_labels.size());
    for (std::size_t index = 0; index < panes.size() && index < expected_labels.size(); ++index) {
        NX_CHECK(panes[index].label == expected_labels[index]);
        NX_CHECK(panes[index].id == expected_ids[index]);
    }
    for (const auto& pane : panes) {
        NX_CHECK(pane_label(pane.id) == pane.label);
    }
    NX_CHECK(pane_label("unknown").empty());
}

} // namespace nexigen::videoview::tests
