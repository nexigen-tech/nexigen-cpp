/// @file pane_list_test.cpp
/// @brief Golden pane-list test for the fixed canview workspace panes.
#include <array>
#include <cstddef>
#include <string_view>

#include "pane_table.hpp"
#include "suite.hpp"
#include "support/check.hpp"

namespace {

namespace canview = nexigen::canview;

void test_pane_table() {
    constexpr std::array<std::string_view, 5> expected_labels{
        {"Toolbar", "Channels & CANopen", "Inspector", "Status", "Heatmap"}};
    constexpr std::array<std::string_view, 5> expected_ids{
        {"draw_toolbar", "draw_channels", "draw_inspector", "draw_status", "draw_heatmap"}};
    const auto panes = canview::pane_specs();
    NX_CHECK(panes.size() == expected_labels.size());
    for (std::size_t index = 0; index < panes.size() && index < expected_labels.size(); ++index) {
        NX_CHECK(panes[index].label == expected_labels[index]);
        NX_CHECK(panes[index].id == expected_ids[index]);
    }
    for (const auto& pane : panes) {
        NX_CHECK(canview::pane_label(pane.id) == pane.label);
    }
    NX_CHECK(canview::pane_label("unknown").empty());
}

} // namespace

namespace canview_test {

void run_pane_list_tests() {
    test_pane_table();
}

} // namespace canview_test
