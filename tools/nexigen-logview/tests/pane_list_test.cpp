/// @file pane_list_test.cpp
/// @brief Golden pane-list test for the fixed logview workspace panes.
#include "pane_list_test.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <string_view>

#include "pane_table.hpp"

namespace nexigen::logview::tests {

namespace {

void check(bool condition, const char* expression, int line, int& checks, int& failures) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, line, expression);
    }
}

} // namespace

void test_pane_list(int& checks, int& failures) {
#define NX_CHECK(condition) check((condition), #condition, __LINE__, checks, failures)
    constexpr std::array<std::string_view, 6> expected_labels{
        {"Toolbar", "Sources", "Workspace", "Inspector", "Minimap", "Status"}};
    constexpr std::array<std::string_view, 6> expected_ids{{"draw_global_toolbar", "draw_sources",
                                                            "draw_workspace", "draw_inspector",
                                                            "draw_minimap", "draw_status"}};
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
#undef NX_CHECK
}

} // namespace nexigen::logview::tests
