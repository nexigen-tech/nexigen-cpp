#include "canview_ui_state.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "canopen/canopen_reindex.hpp"
#include "record_meta.hpp"
#include "status_snapshot.hpp"
#include "validate_for_view.hpp"

#include <GL/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>

namespace nexigen::canview {

void draw_clone_fields(UiState& state) {
    ImGui::SetNextItemWidth(320.0F);
    ImGui::InputText("Tab title", state.clone_title, sizeof(state.clone_title));
    ImGui::Checkbox("Selection", &state.clone_options.selection);
    ImGui::Checkbox("Bookmarks", &state.clone_options.bookmarks);
    ImGui::Checkbox("T0", &state.clone_options.t0);
    ImGui::Checkbox("Filter", &state.clone_options.filter);
    ImGui::Checkbox("Table/time", &state.clone_options.table_time);
}

void create_clone(UiState& state) {
    CanView* focused = state.model->focused();
    if (focused == nullptr) {
        return;
    }
    std::string title = state.clone_title;
    if (title.empty()) {
        title = state.clone_paused ? "PAUSED clone" : "LIVE clone";
    }
    CloneAdjustments adjustments{};
    const auto clone = state.model->clone_view(focused->id(), state.clone_paused, std::move(title),
                                               state.clone_options, ViewDefaults{}, &adjustments);
    state.status = clone.has_value() ? "clone created" : "clone limit reached";
    if (clone.has_value()) {
        state.model->focus(*clone);
        state.focus_request = *clone;
        state.status = state.clone_paused ? "paused clone created" : "live clone created";
    }
    state.clone_summary = adjustments.any() ? adjustments.to_string() : "";
    if (!state.clone_summary.empty()) {
        state.status += ": " + state.clone_summary;
    }
}

void draw_clone_modal(UiState& state) {
    if (!state.clone_modal) {
        return;
    }
    ImGui::OpenPopup("Clone view");
    if (ImGui::BeginPopupModal("Clone view", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        draw_clone_fields(state);
        if (ImGui::Button("Create")) {
            create_clone(state);
            state.clone_modal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            state.clone_modal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void apply_rename(UiState& state) {
    CanView* focused = state.model->focused();
    if (focused == nullptr) {
        state.status = "rename failed: no focused view";
        return;
    }
    const auto renamed = state.model->rename_view(focused->id(), state.rename_title);
    if (renamed) {
        state.status = "view renamed";
        state.rename_modal = false;
        return;
    }
    state.status = "rename failed: empty title";
}

/// @brief Draw the rename input and its actions.
/// @return `true` when the modal should close.
bool draw_rename_actions(UiState& state) {
    ImGui::SetNextItemWidth(320.0F);
    const bool submitted =
        ImGui::InputText("Tab title", state.rename_title, sizeof(state.rename_title),
                         ImGuiInputTextFlags_EnterReturnsTrue);
    const bool valid = state.rename_title[0] != '\0';
    if (!valid) {
        ImGui::BeginDisabled();
    }
    if ((ImGui::Button("Apply") || (submitted && valid)) && valid) {
        apply_rename(state);
    }
    if (!valid) {
        ImGui::EndDisabled();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        state.rename_modal = false;
    }
    return !state.rename_modal;
}

void draw_rename_modal(UiState& state) {
    if (!state.rename_modal) {
        return;
    }
    ImGui::OpenPopup("Rename view");
    if (ImGui::BeginPopupModal("Rename view", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        if (draw_rename_actions(state)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void handle_toggle_hotkeys(CanView& view) {
    if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
        view.set_paused(!view.paused());
    }
    if (ImGui::IsKeyPressed(ImGuiKey_M)) {
        view.set_table_mode(view.table_mode() == TableMode::Trace ? TableMode::Overwrite
                                                                  : TableMode::Trace);
    }
}

void handle_bookmark_hotkey(CanView& view) {
    if (!ImGui::IsKeyPressed(ImGuiKey_F2)) {
        return;
    }
    if (const auto seq = view.last_selected(); seq.has_value()) {
        static_cast<void>(view.toggle_bookmark(*seq));
    }
}

void handle_t0_hotkey(CanView& view) {
    if (!ImGui::IsKeyPressed(ImGuiKey_T)) {
        return;
    }
    const auto seq = view.last_selected();
    if (!seq.has_value()) {
        return;
    }
    if (const auto record = view.source().find(*seq); record.has_value()) {
        view.set_t0(*record);
    }
}

void handle_gap_hotkey(UiState& state, CanView& view) {
    if (!ImGui::IsKeyPressed(ImGuiKey_G)) {
        return;
    }
    view.set_table_mode(TableMode::Trace);
    static_cast<void>(state.overwrite.consume_gap());
}

void handle_view_hotkeys(CanView& view, UiState& state) {
    handle_toggle_hotkeys(view);
    handle_bookmark_hotkey(view);
    handle_t0_hotkey(view);
    handle_gap_hotkey(state, view);
}

bool nav_record_matches(const CanView& view, const CanRecordView& record, bool want_error) {
    if (!want_error) {
        return view.is_bookmarked(record.seq);
    }
    if (record.message == nullptr) {
        return false;
    }
    return record.message->kind == nexigen::wire::can::CanMessageKind::Error ||
           record.message->kind == nexigen::wire::can::CanMessageKind::Overload ||
           has_flag(record.meta, RecordFlags::InvalidStruct) ||
           (record.is_frame() &&
            TimePresenter::is_anomalous(record.delta_same_id_ns, view.anomaly_threshold_ns()));
}

void jump_to_nav_match(CanView& view, bool want_error, bool backward) {
    const std::size_t count = view.display_count();
    for (std::size_t step = 1U; step <= count; ++step) {
        const std::size_t order =
            backward ? (view.scroll() + count - step) % count : (view.scroll() + step) % count;
        const std::uint64_t seq = view.display_at(order);
        const auto record = view.source().find(seq);
        if (record.has_value() && nav_record_matches(view, *record, want_error)) {
            view.select_only(seq);
            view.set_scroll(order);
            return;
        }
    }
}

void handle_nav_hotkeys(UiState& state, CanView& view) {
    const std::size_t count = view.display_count();
    if (count == 0U) {
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F3) || ImGui::IsKeyPressed(ImGuiKey_F4)) {
        const bool want_error = ImGui::IsKeyPressed(ImGuiKey_F4);
        if (view.table_mode() == TableMode::Overwrite) {
            view.set_table_mode(TableMode::Trace);
        }
        jump_to_nav_match(view, want_error, ImGui::GetIO().KeyShift);
    }
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Home)) {
        request_scroll(state, view, 0U);
    }
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_End)) {
        request_scroll(state, view, count - 1U);
        view.set_auto_scroll(true);
    }
}

void copy_hovered_record(UiState& state, CanView& view) {
    const auto seq = state.hovered_seq.has_value() ? state.hovered_seq : view.last_selected();
    if (!seq.has_value()) {
        return;
    }
    const auto record = view.source().find(*seq);
    if (!record.has_value() || record->message == nullptr) {
        return;
    }
    const std::string text = trace_record_text(state, *record);
    ImGui::SetClipboardText(text.c_str());
    state.status = "record copied";
}

void focus_find(UiState& state, CanView& /*view*/) {
    state.focus_find = true;
}

void select_all_visible(UiState& state, CanView& view) {
    if (view.table_mode() == TableMode::Overwrite) {
        for (const auto& row : state.overwrite.rows()) {
            if (overwrite_row_visible(state, view, row)) {
                state.overwrite.select_key(row.key);
            }
        }
        return;
    }
    view.select_all_displayed();
}

struct ClipboardHotkey {
    ImGuiKey key;
    void (*action)(UiState&, CanView&);
};

void handle_clipboard_hotkeys(UiState& state, CanView& view) {
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.KeyCtrl) {
        return;
    }
    static constexpr std::array<ClipboardHotkey, 3> hotkeys{{
        {ImGuiKey_C, copy_hovered_record},
        {ImGuiKey_F, focus_find},
        {ImGuiKey_A, select_all_visible},
    }};
    for (const auto& hotkey : hotkeys) {
        if (ImGui::IsKeyPressed(hotkey.key)) {
            hotkey.action(state, view);
        }
    }
}

void handle_hotkeys(UiState& state) {
    CanView* view = state.model->focused();
    if (view == nullptr || ImGui::GetIO().WantTextInput) {
        return;
    }
    handle_view_hotkeys(*view, state);
    handle_nav_hotkeys(state, *view);
    handle_clipboard_hotkeys(state, *view);
}

} // namespace nexigen::canview
