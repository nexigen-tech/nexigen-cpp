/// @file logview_table.cpp
/// @brief Records table, row rendering, tooltips and context menus.
#include "logview_ui_state.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include <imgui.h>

#include "time_formatter.hpp"

namespace nexigen::logview {

std::optional<std::uint64_t> previous_frame(const LogView& view, std::size_t index) {
    while (index > 0U) {
        --index;
        const std::uint64_t seq = view.display_at(index);
        if (const auto record = view.history().find(seq);
            record.has_value() && record->is_frame()) {
            return record->frame->timestamp_ns;
        }
    }
    return std::nullopt;
}

void select_row(LogView& view, std::uint64_t seq) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyShift) {
        view.select_to(seq);
    } else if (io.KeyCtrl) {
        view.toggle_selection(seq);
    } else {
        view.select_only(seq);
    }
}

struct RowContext {
    std::uint64_t previous_stamp{0};
    bool have_previous{false};
};

void draw_table_header() {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("B", ImGuiTableColumnFlags_WidthFixed, 22.0F);
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 80.0F);
    ImGui::TableSetupColumn("Timestamp", ImGuiTableColumnFlags_WidthFixed, 190.0F);
    ImGui::TableSetupColumn("Delta", ImGuiTableColumnFlags_WidthFixed, 110.0F);
    ImGui::TableSetupColumn("Application", ImGuiTableColumnFlags_WidthFixed, 120.0F);
    ImGui::TableSetupColumn("Context", ImGuiTableColumnFlags_WidthFixed, 70.0F);
    ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, 75.0F);
    ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
}

std::int64_t row_delta(const LogView& view, const RecordView& record,
                       const RowContext& context) noexcept {
    if (!record.is_frame()) {
        return 0;
    }
    if (view.delta_mode() == DeltaMode::PerApplication) {
        return record.prev_same_app_ns;
    }
    if (view.delta_mode() == DeltaMode::FromAnchor && view.time().anchor_ns.has_value()) {
        return static_cast<std::int64_t>(record.frame->timestamp_ns) -
               static_cast<std::int64_t>(*view.time().anchor_ns);
    }
    if (view.delta_mode() == DeltaMode::PreviousVisible && context.have_previous) {
        return static_cast<std::int64_t>(record.frame->timestamp_ns) -
               static_cast<std::int64_t>(context.previous_stamp);
    }
    return 0;
}

void draw_message_cell(const LogView& view, const RecordView& record) {
    const std::string& query = view.find().query();
    if (!record.is_frame()) {
        ImGui::Text("[gap] %llu lost (%s)", static_cast<unsigned long long>(record.gap_count),
                    to_string(record.kind).data());
        return;
    }
    const std::string_view message = record.frame->payload_text();
    if (query.empty() || !view.find().contains(record.seq) || message.empty()) {
        if (message.empty()) {
            ImGui::TextUnformatted("");
        } else {
            ImGui::TextUnformatted(message.data(), message.data() + message.size());
        }
        return;
    }
    std::size_t cursor = 0;
    for (;;) {
        const std::size_t hit = message.find(query, cursor);
        if (hit == std::string_view::npos) {
            if (cursor < message.size()) {
                ImGui::TextUnformatted(message.data() + cursor, message.data() + message.size());
            }
            break;
        }
        if (hit > cursor) {
            ImGui::TextUnformatted(message.data() + cursor, message.data() + hit);
            ImGui::SameLine(0.0F, 0.0F);
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.92F, 0.35F, 1.0F));
        ImGui::TextUnformatted(message.data() + hit, message.data() + hit + query.size());
        ImGui::PopStyleColor();
        cursor = hit + query.size();
        if (cursor < message.size()) {
            ImGui::SameLine(0.0F, 0.0F);
        }
    }
}

void draw_row_tooltip(const RecordView& record, UiState& state) {
    state.hovered_seq = record.seq;
    ImGui::BeginTooltip();
    if (record.is_frame()) {
        const std::string_view message = record.frame->payload_text();
        ImGui::TextUnformatted(message.data(), message.data() + message.size());
    } else {
        ImGui::Text("[gap] %llu lost (%s)", static_cast<unsigned long long>(record.gap_count),
                    to_string(record.kind).data());
    }
    ImGui::Separator();
    ImGui::TextDisabled("Ctrl+C copies this record; right-click for more");
    ImGui::EndTooltip();
}

/// @brief Open the scripted row menu and handle right-click selection.
///
/// @param model View model receiving focus.
/// @param view View whose row was right-clicked.
/// @param record Row record under the cursor.
/// @param state UI state carrying the scripted menu request.
void prepare_row_context_menu(LogViewModel& model, LogView& view, const RecordView& record,
                              UiState& state) {
    if (state.menu_open_for_tests && state.menu_target_seq.has_value() &&
        *state.menu_target_seq == record.seq) {
        ImGui::OpenPopup("row-menu");
        state.menu_open_for_tests = false;
        state.menu_target_seq.reset();
    }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        model.focus_view(view.id());
        view.select_only(record.seq);
    }
}

/// @brief Copy one row's message text to the clipboard.
///
/// @param record Row whose message is copied.
/// @param state UI state receiving the copy observation.
void copy_message_to_clipboard(const RecordView& record, UiState& state) {
    if (record.is_frame()) {
        const std::string text(record.frame->payload_text());
        ImGui::SetClipboardText(text.c_str());
    } else {
        char text[96]{};
        std::snprintf(text, sizeof(text), "[gap] %llu lost (%s)",
                      static_cast<unsigned long long>(record.gap_count),
                      to_string(record.kind).data());
        ImGui::SetClipboardText(text);
    }
    state.status = "message copied";
    state.menu_message_copied = true;
}

/// @brief Draw and handle the Copy-message context-menu item.
///
/// @param record Row whose message is copied.
/// @param state UI state receiving the menu rect and copy observation.
void draw_message_menu_section(const RecordView& record, UiState& state) {
    const bool copy_message = ImGui::MenuItem("Copy message");
    if (state.capture_menu_rects && !state.menu_message_rect_valid) {
        state.menu_message_rect_min = ImGui::GetItemRectMin();
        state.menu_message_rect_max = ImGui::GetItemRectMax();
        state.menu_message_rect_valid = true;
    }
    if (copy_message) {
        copy_message_to_clipboard(record, state);
    }
}

/// @brief Draw and handle the Copy-full-record context-menu item.
///
/// @param model View model supplying the copy action.
/// @param view View whose row is selected and copied.
/// @param record Row whose full record is copied.
/// @param state UI state receiving the menu rect and copy observation.
void draw_record_menu_section(LogViewModel& model, LogView& view, const RecordView& record,
                              UiState& state) {
    const bool copy_record = ImGui::MenuItem("Copy full record");
    if (state.capture_menu_rects && !state.menu_record_rect_valid) {
        state.menu_record_rect_min = ImGui::GetItemRectMin();
        state.menu_record_rect_max = ImGui::GetItemRectMax();
        state.menu_record_rect_valid = true;
    }
    if (copy_record) {
        model.focus_view(view.id());
        view.select_only(record.seq);
        const std::string text = ui::copy_selected(model);
        if (!text.empty()) {
            ImGui::SetClipboardText(text.c_str());
            state.status = "record copied";
            state.menu_record_copied = true;
        }
    }
}

/// @brief Draw the row context menu and dispatch its copy actions.
///
/// @param model View model supplying focus and record copy.
/// @param view View whose row owns the menu.
/// @param record Row record under the cursor.
/// @param state UI state carrying the scripted menu request and observations.
void draw_row_context_menu(LogViewModel& model, LogView& view, const RecordView& record,
                           UiState& state) {
    prepare_row_context_menu(model, view, record, state);
    if (!ImGui::BeginPopupContextItem("row-menu")) {
        return;
    }
    draw_message_menu_section(record, state);
    draw_record_menu_section(model, view, record, state);
    ImGui::EndPopup();
}

void capture_row_rect(const LogView& view, const RecordView& record, UiState& state) {
    const bool active =
        state.input_test || (state.view_test && view.id() == state.view_test_focus_id);
    if (!active || !state.capture_row_rects || state.row_rect_count >= state.row_rect_min.size()) {
        return;
    }
    state.row_rect_min[state.row_rect_count] = ImGui::GetItemRectMin();
    state.row_rect_max[state.row_rect_count] = ImGui::GetItemRectMax();
    state.row_seqs[state.row_rect_count] = record.seq;
    ++state.row_rect_count;
}

void draw_timestamp_cell(const LogView& view, const RecordView& record) {
    const FormattedTime stamp = TimeFormatter::format_timestamp(record.frame->timestamp_ns,
                                                                view.timestamp_mode(), view.time());
    if (!stamp.unknown) {
        ImGui::TextUnformatted(stamp.text.data());
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.55F, 0.35F, 1.0F));
    ImGui::TextUnformatted(stamp.text.data());
    ImGui::PopStyleColor();
}

void draw_app_cell(LogViewModel& model, const RecordView& record, bool critical) {
    if (!record.is_frame()) {
        ImGui::TextUnformatted("-");
        return;
    }
    const std::size_t slot = model.ring().apps().find(record.frame->app_id_text());
    if (slot >= AppRegistry::capacity) {
        ImGui::TextUnformatted("-");
        return;
    }
    const ImVec4 app_color =
        to_imgui(model.colors().app_color(model.ring().apps().color_index(slot)));
    const std::string_view app_text = model.ring().apps().at(slot).text();
    if (model.colors().mode() == ColorMode::Combined && !critical) {
        ImGui::PushStyleColor(ImGuiCol_Text, app_color);
        ImGui::TextUnformatted(app_text.data(), app_text.data() + app_text.size());
        ImGui::PopStyleColor();
    } else {
        ImGui::TextUnformatted(app_text.data(), app_text.data() + app_text.size());
    }
}

/// @brief Draw the delta cell of one record and track the previous stamp.
///
/// @param view View supplying delta mode and time settings.
/// @param record Row record being drawn.
/// @param context Previous-visible timestamp context updated for frames.
void draw_delta_cell(const LogView& view, const RecordView& record, RowContext& context) {
    if (!record.is_frame()) {
        ImGui::TextUnformatted("-");
        return;
    }
    if (view.time().mixed_boot) {
        ImGui::TextUnformatted("-");
        return;
    }
    const std::int64_t delta = row_delta(view, record, context);
    if (TimeFormatter::is_anomalous(delta, view.time().anomaly_threshold_ns)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.55F, 0.35F, 1.0F));
        ImGui::TextUnformatted(TimeFormatter::format_delta(delta).text.data());
        ImGui::PopStyleColor();
    } else {
        ImGui::TextUnformatted(TimeFormatter::format_delta(delta).text.data());
    }
    context.previous_stamp = record.frame->timestamp_ns;
    context.have_previous = true;
}

/// @brief Draw the selected/bookmark cell, tooltip and context menu of one row.
///
/// @param model View model receiving focus and context-menu actions.
/// @param view View owning the row.
/// @param state UI state receiving hover and row-rect observations.
/// @param record Row record being drawn.
/// @param selected Whether the row is selected.
/// @param bookmarked Whether the row is bookmarked.
/// @param row_height Row height passed to the selectable.
void draw_row_selection_cell(LogViewModel& model, LogView& view, UiState& state,
                             const RecordView& record, bool selected, bool bookmarked,
                             float row_height) {
    const bool clicked = ImGui::Selectable(
        "##row", selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
        ImVec2(0.0F, row_height));
    if (clicked) {
        model.focus_view(view.id());
        select_row(view, record.seq);
    }
    capture_row_rect(view, record, state);
    if (ImGui::IsItemHovered()) {
        draw_row_tooltip(record, state);
    }
    draw_row_context_menu(model, view, record, state);
    ImGui::SameLine();
    ImGui::TextUnformatted(bookmarked ? "B" : " ");
}

/// @brief Draw the timestamp, delta, app, level and message cells of one row.
///
/// @param model View model supplying app and color lookups.
/// @param view View owning the row.
/// @param record Row record being drawn.
/// @param critical Whether criticality coloring applies.
/// @param level Row log level.
/// @param context Previous-visible timestamp context updated for frames.
void draw_record_cells(LogViewModel& model, LogView& view, const RecordView& record, bool critical,
                       const nexigen::core::LogLevel level, RowContext& context) {
    ImGui::TableSetColumnIndex(1);
    ImGui::Text("%llu", static_cast<unsigned long long>(record.seq));
    ImGui::TableSetColumnIndex(2);
    draw_timestamp_cell(view, record);
    ImGui::TableSetColumnIndex(3);
    draw_delta_cell(view, record, context);
    ImGui::TableSetColumnIndex(4);
    draw_app_cell(model, record, critical);
    ImGui::TableSetColumnIndex(5);
    ImGui::TextUnformatted("-");
    ImGui::TableSetColumnIndex(6);
    ImGui::TextUnformatted(nexigen::core::to_string(level).data());
    ImGui::TableSetColumnIndex(7);
    draw_message_cell(view, record);
}

void draw_record_row(LogViewModel& model, LogView& view, UiState& state, const RecordView& record,
                     float row_height, RowContext& context) {
    char row_id[32]{};
    std::snprintf(row_id, sizeof(row_id), "##row%llu", static_cast<unsigned long long>(record.seq));
    ImGui::PushID(row_id);
    const bool selected = view.is_selected(record.seq);
    const bool bookmarked = view.is_bookmarked(record.seq);
    const bool is_frame = record.is_frame();
    const nexigen::core::LogLevel level = record.frame->log_level;
    const LevelStyle& style = model.colors().level(level);
    const bool critical =
        model.colors().mode() == ColorMode::Criticality && ColorManager::is_critical(level);
    ImVec4 text_color = to_imgui(style.text);
    const bool is_anchor =
        view.time().anchor_ns.has_value() && is_frame &&
        static_cast<std::int64_t>(record.frame->timestamp_ns) == *view.time().anchor_ns;
    if (is_anchor) {
        text_color = ImVec4(0.45F, 0.90F, 1.0F, 1.0F);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, critical ? to_imgui(style.text) : text_color);
    ImGui::TableNextRow();
    if (style.background.a > 0.01F) {
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                               ImGui::GetColorU32(to_imgui(style.background)));
    }
    ImGui::TableSetColumnIndex(0);
    draw_row_selection_cell(model, view, state, record, selected, bookmarked, row_height);
    draw_record_cells(model, view, record, critical, level, context);
    ImGui::PopStyleColor();
    ImGui::PopID();
}

/// @brief Detect drag or navigation keys scrolling away from the tail.
///
/// @param at_bottom Whether the table is already scrolled to the tail.
/// @return `true` when the table is not at the bottom and drag/keys moved away.
bool drag_or_key_scroll_away(bool at_bottom) {
    if (at_bottom) {
        return false;
    }
    if (ImGui::IsWindowHovered() && ImGui::IsAnyMouseDown()) {
        return true;
    }
    return ImGui::IsWindowFocused() &&
           (ImGui::IsKeyPressed(ImGuiKey_PageUp) || ImGui::IsKeyPressed(ImGuiKey_UpArrow));
}

/// @brief Detect manual scroll input away from the bottom of the table.
///
/// @param at_bottom Whether the table is already scrolled to the tail.
/// @return `true` when drag, navigation keys or upward wheel moved away.
bool manual_scroll_away_from_bottom(bool at_bottom) {
    const bool drag_or_key_scroll = drag_or_key_scroll_away(at_bottom);
    const bool wheel_away = ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel > 0.0F;
    return drag_or_key_scroll || wheel_away;
}

/// @brief Reveal the pending scroll target, consuming it when the table has rows.
///
/// @param view View supplying displayed row order.
/// @param ui Per-view UI state carrying the scroll target.
/// @param rows Number of displayed rows.
/// @param row_height Height of one displayed row.
/// @return `true` when the pending target path was taken.
bool reveal_pending_row(const LogView& view, ViewUiState& ui, int rows, float row_height) {
    if (!ui.scroll_to.has_value() || rows <= 0) {
        return false;
    }
    const std::size_t display_limit = static_cast<std::size_t>(rows);
    for (std::size_t i = 0; i < display_limit; ++i) {
        if (view.display_at(i) == *ui.scroll_to) {
            ImGui::SetScrollY(static_cast<float>(i) * row_height);
            break;
        }
    }
    ui.scroll_to.reset();
    return true;
}

void apply_table_scroll(LogView& view, ViewUiState& ui, int rows, float row_height) {
    const float scroll_max = ImGui::GetScrollMaxY();
    const float scroll = ImGui::GetScrollY();
    const bool at_bottom = scroll + 1.0F >= scroll_max;
    if (ui::manual_scroll_disables_auto_scroll(ui.auto_scroll,
                                               manual_scroll_away_from_bottom(at_bottom))) {
        ui.auto_scroll = false;
    }
    if (reveal_pending_row(view, ui, rows, row_height)) {
        return;
    }
    if (ui::auto_scroll_active(ui.auto_scroll, view.live(), view.paused())) {
        ImGui::SetScrollY(scroll_max);
    }
}

/// @brief Draw one Log window.
/// @return `true` when the window close button was pressed.
/// @brief Apply pending dock, float and focus requests to the next window.
///
/// @param view View whose window is about to be created.
/// @param state UI state carrying the pending requests.
void apply_pending_window_state(const LogView& view, UiState& state) {
    if (const auto pending = state.pending_dock.find(view.id());
        pending != state.pending_dock.end()) {
        if (pending->second != 0) {
            ImGui::SetNextWindowDockID(pending->second, ImGuiCond_Always);
        }
        state.pending_dock.erase(pending);
    }
    if (state.float_view == view.id()) {
        ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
        state.float_view = 0;
        state.seen_floating_view = true;
    }
    if (state.focus_next_view == view.id()) {
        ImGui::SetNextWindowFocus();
        state.focus_next_view = 0;
    }
}

/// @brief Update docked/focused bookkeeping for the current log window.
///
/// @param model View model receiving the focus request.
/// @param view View owning the window.
/// @param state UI state receiving the dock/focus observations.
void update_log_window_focus(LogViewModel& model, LogView& view, UiState& state) {
    if (ImGui::IsWindowDocked()) {
        ++state.docked_views;
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        model.focus_view(view.id());
        state.log_view_focused = true;
    }
}

/// @brief Draw the clipped records table of one view.
///
/// @param model View model supplying the row renderer.
/// @param view View whose history is displayed.
/// @param state UI state receiving hover and row-rect observations.
/// @param ui Per-view UI state carrying the scroll request.
void draw_records_table(LogViewModel& model, LogView& view, UiState& state, ViewUiState& ui) {
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg |
                                      ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("records", 8, flags)) {
        return;
    }
    draw_table_header();
    state.hovered_seq.reset();
    const std::size_t display = view.display_count();
    const int rows = static_cast<int>(std::min<std::size_t>(display, 2'000'000'000U));
    ImGuiListClipper clipper;
    clipper.Begin(rows, ImGui::GetTextLineHeightWithSpacing());
    const float row_height = ImGui::GetTextLineHeightWithSpacing();
    RowContext context{};
    if (rows > 0 && view.delta_mode() == DeltaMode::PreviousVisible && clipper.DisplayStart > 0) {
        if (const auto stamp = previous_frame(view, static_cast<std::size_t>(clipper.DisplayStart));
            stamp.has_value()) {
            context.previous_stamp = *stamp;
            context.have_previous = true;
        }
    }
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const std::uint64_t seq = view.display_at(static_cast<std::size_t>(row));
            if (const auto record = view.history().find(seq); record.has_value()) {
                draw_record_row(model, view, state, *record, row_height, context);
            }
        }
    }
    apply_table_scroll(view, ui, rows, row_height);
    ImGui::EndTable();
}

bool draw_log_view(LogViewModel& model, LogView& view, UiState& state) {
    ViewUiState& ui = ui_for(state, view);
    const std::string title = window_title(view);
    apply_pending_window_state(view, state);
    bool open = true;
    if (!ImGui::Begin(title.c_str(), &open)) {
        ImGui::End();
        return !open;
    }
    update_log_window_focus(model, view, state);
    draw_local_controls(model, view, state, ui);
    draw_records_table(model, view, state, ui);
    ImGui::End();
    return !open;
}

std::int64_t selected_delta(const LogView& view, const RecordView& record) {
    if (!record.is_frame()) {
        return 0;
    }
    if (view.delta_mode() == DeltaMode::PerApplication) {
        return record.prev_same_app_ns;
    }
    if (view.delta_mode() == DeltaMode::FromAnchor && view.time().anchor_ns.has_value()) {
        return static_cast<std::int64_t>(record.frame->timestamp_ns) -
               static_cast<std::int64_t>(*view.time().anchor_ns);
    }
    if (view.delta_mode() == DeltaMode::PreviousVisible) {
        for (std::size_t i = 0; i < view.display_count(); ++i) {
            if (view.display_at(i) == record.seq) {
                if (const auto stamp = previous_frame(view, i); stamp.has_value()) {
                    return static_cast<std::int64_t>(record.frame->timestamp_ns) -
                           static_cast<std::int64_t>(*stamp);
                }
                break;
            }
        }
    }
    return 0;
}

} // namespace nexigen::logview
