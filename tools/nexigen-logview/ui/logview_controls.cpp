/// @file logview_controls.cpp
/// @brief Toolbar, sources, navigation and per-view filter/control widgets.
#include "logview_ui_state.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include <imgui.h>
#include <imgui_internal.h>

namespace nexigen::logview {

constexpr const char* kLevelNames[] = {"Verbose", "Debug", "Info", "Warning",
                                       "Error",   "Fatal", "Off"};

ImVec4 to_imgui(const Rgba& color) {
    return ImVec4(color.r, color.g, color.b, color.a);
}

std::uint64_t monotonic_now_ns() noexcept {
    timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

std::uint64_t process_cpu_ns() noexcept {
    timespec ts{};
    if (::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

std::string parent_directory(const std::string& path) {
    const std::size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

std::string window_title(const LogView& view) {
    return std::format("Log: {}###logview-{}", view.title(), view.id());
}

ImGuiID focused_dock_id(LogViewModel& model) {
    const LogView* focused = model.focused_view();
    if (focused == nullptr) {
        return 0;
    }
    const ImGuiWindow* window = ImGui::FindWindowByName(window_title(*focused).c_str());
    return window != nullptr ? window->DockId : 0;
}

ViewUiState& ui_for(UiState& state, const LogView& view) {
    auto [it, inserted] = state.view_ui.try_emplace(view.id());
    if (inserted) {
        std::snprintf(it->second.filter_buf, sizeof(it->second.filter_buf), "%s",
                      view.filter().criteria().text.c_str());
        std::snprintf(it->second.find_buf, sizeof(it->second.find_buf), "%s",
                      view.find().query().c_str());
    }
    return it->second;
}

void begin_view_rebuild(LogViewModel& model, LogView& view) {
    model.begin_filter_rebuild(view);
}

/// @brief Draw the toolbar's action buttons and the restart badge.
///
/// @param model View model owning the reset operations.
/// @param state UI state receiving the dialog flags and status text.
void draw_toolbar_actions(LogViewModel& model, UiState& state) {
    if (ImGui::Button("Open")) {
        state.open_open = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        model.clear_history();
    }
    ImGui::SameLine();
    if (ImGui::Button("Colors")) {
        state.open_colors = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset colors")) {
        model.reset_colors();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset config")) {
        model.reset_configuration();
        state.view_ui.clear();
        state.status = model.restart_required()
                           ? "configuration reset; restart applies service/memory/thread defaults"
                           : "configuration reset";
    }
    if (model.restart_required()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0F, 0.55F, 0.30F, 1.0F), "RESTART");
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Service, memory budget, or thread placement changed; "
                              "restart the viewer to apply them.");
        }
    }
}

/// @brief Draw the ECO/NORMAL mode badge with its hover tooltip.
///
/// @param model View model supplying the resource guard state.
/// @param state UI state receiving the seen-ECO flag.
void draw_toolbar_mode(LogViewModel& model, UiState& state) {
    ImGui::SameLine();
    const bool eco = state.force_eco || model.guard().mode() == viewer::ResourceMode::Eco;
    if (eco) {
        state.seen_eco_badge = true;
    }
    ImGui::TextColored(eco ? ImVec4(1.0F, 0.72F, 0.25F, 1.0F) : ImVec4(0.55F, 0.80F, 0.95F, 1.0F),
                       "%s", eco ? "ECO" : "NORMAL");
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("mode=%s trigger=%s cpu=%.1f%% rate=%.0f/s", eco ? "eco" : "normal",
                          to_string(model.guard().trigger()).data(), model.guard().cpu_percent(),
                          model.guard().rate_ewma());
    }
}

/// @brief Draw the view and record counters line.
///
/// @param model View model supplying the counters and rate.
void draw_toolbar_counters(const LogViewModel& model) {
    const auto counters = model.counters();
    ImGui::SameLine();
    ImGui::Text("views=%zu live=%zu paused=%zu total=%llu received=%llu synthetic=%llu "
                "evicted=%llu rate=%.0f/s",
                model.view_count(), model.live_view_count(), model.paused_view_count(),
                static_cast<unsigned long long>(counters.total),
                static_cast<unsigned long long>(counters.received),
                static_cast<unsigned long long>(counters.synthetic),
                static_cast<unsigned long long>(counters.evicted), model.rate());
}

/// @brief Draw the import and export progress bars with their cancel action.
///
/// @param model View model owning import/export progress.
void draw_toolbar_progress(LogViewModel& model) {
    if (model.importing()) {
        char overlay[96]{};
        std::snprintf(overlay, sizeof(overlay), "import %llu malformed",
                      static_cast<unsigned long long>(model.import_stats().malformed));
        ImGui::ProgressBar(static_cast<float>(model.import_progress()), ImVec2(-1.0F, 0.0F),
                           overlay);
    }
    if (model.exporting() || model.export_stats().active) {
        const ExportStats stats = model.export_stats();
        char overlay[96]{};
        std::snprintf(overlay, sizeof(overlay), "export %llu/%llu",
                      static_cast<unsigned long long>(stats.written),
                      static_cast<unsigned long long>(stats.total));
        ImGui::ProgressBar(static_cast<float>(stats.ratio()), ImVec2(-1.0F, 0.0F), overlay);
        if (stats.missing > 0U) {
            ImGui::TextColored(ImVec4(1.0F, 0.6F, 0.3F, 1.0F), "%llu records evicted before export",
                               static_cast<unsigned long long>(stats.missing));
        }
        if (model.exporting() && ImGui::Button("Cancel export")) {
            model.cancel_export();
        }
    }
}

void draw_global_toolbar(LogViewModel& model, UiState& state) {
    if (!ImGui::Begin("Toolbar")) {
        ImGui::End();
        return;
    }
    draw_toolbar_actions(model, state);
    draw_toolbar_mode(model, state);
    draw_toolbar_counters(model);
    draw_toolbar_progress(model);
    if (!state.status.empty()) {
        ImGui::TextUnformatted(state.status.c_str());
    }
    ImGui::End();
}

void draw_sources(LogViewModel& model, UiState& state) {
    if (state.focus_sources_next) {
        ImGui::SetNextWindowFocus();
        state.focus_sources_next = false;
    }
    if (!ImGui::Begin("Sources")) {
        ImGui::End();
        return;
    }
    const bool can_open_live = model.live_view_count() < kMaxLiveViews;
    if (ImGui::Button("All logs")) {
        const ImGuiID target_dock = focused_dock_id(model);
        const auto created = model.create_view(ViewKind::All, {});
        if (created) {
            state.pending_dock[*created] = target_dock;
        } else {
            state.status = "LIVE view limit reached (8 including All) or allocation failed";
        }
    }
    if (!can_open_live) {
        ImGui::SameLine();
        ImGui::TextDisabled("LIVE limit");
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Applications");
    const AppRegistry& apps = model.ring().apps();
    for (std::size_t slot = 0; slot < AppRegistry::capacity; ++slot) {
        const AppSlot& app = apps.at(slot);
        if (!app.used) {
            continue;
        }
        ImGui::PushID(static_cast<int>(slot));
        const ImVec4 color = to_imgui(model.colors().app_color(app.color_index));
        ImGui::ColorButton("##app_color", color,
                           ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker,
                           ImVec2(12.0F, 12.0F));
        ImGui::SameLine();
        ImGui::Text("%.*s (%llu)", static_cast<int>(app.text().size()), app.text().data(),
                    static_cast<unsigned long long>(app.record_count));
        ImGui::SameLine();
        if (ImGui::SmallButton("Open")) {
            const ImGuiID target_dock = focused_dock_id(model);
            const auto created = model.create_view(ViewKind::Source, std::string(app.text()));
            if (created) {
                state.pending_dock[*created] = target_dock;
            } else {
                state.status = "LIVE view limit reached (8 including All) or allocation failed";
            }
        }
        ImGui::PopID();
    }
    ImGui::End();
}

enum class NavIcon : std::uint8_t { First, Last, AutoScroll };

bool draw_nav_icon_button(const char* id, NavIcon icon, bool active, const char* tooltip,
                          UiState& state, std::size_t index) {
    ImGui::PushID(id);
    const float side = ImGui::GetFrameHeight();
    const bool pressed = ImGui::InvisibleButton("##nav", ImVec2(side, side));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    if (index < 3U) {
        state.navigation_hit_areas = std::max(state.navigation_hit_areas, index + 1U);
    }
    if (hovered) {
        draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_ButtonHovered), 2.0F);
    }
    const ImU32 color = ImGui::GetColorU32(active ? ImGuiCol_ButtonActive : ImGuiCol_Text);
    const float cx = (min.x + max.x) * 0.5F;
    const float cy = (min.y + max.y) * 0.5F;
    const float unit = side * 0.22F;
    if (icon == NavIcon::First) {
        draw->AddLine(ImVec2(cx - unit * 1.5F, cy - unit), ImVec2(cx - unit * 1.5F, cy + unit),
                      color, 2.0F);
        draw->AddTriangleFilled(ImVec2(cx - unit * 0.4F, cy - unit),
                                ImVec2(cx - unit * 0.4F, cy + unit), ImVec2(cx + unit, cy), color);
    } else if (icon == NavIcon::Last) {
        draw->AddTriangleFilled(ImVec2(cx - unit, cy - unit), ImVec2(cx - unit, cy + unit),
                                ImVec2(cx - unit * 0.4F, cy), color);
        draw->AddLine(ImVec2(cx + unit * 1.5F, cy - unit), ImVec2(cx + unit * 1.5F, cy + unit),
                      color, 2.0F);
    } else {
        draw->AddLine(ImVec2(cx, cy - unit * 1.4F), ImVec2(cx, cy + unit * 0.5F), color, 2.0F);
        draw->AddTriangleFilled(ImVec2(cx - unit * 0.7F, cy + unit * 0.2F),
                                ImVec2(cx + unit * 0.7F, cy + unit * 0.2F),
                                ImVec2(cx, cy + unit * 1.2F), color);
        draw->AddLine(ImVec2(cx - unit * 1.2F, cy + unit * 1.5F),
                      ImVec2(cx + unit * 1.2F, cy + unit * 1.5F), color, 2.0F);
    }
    if (hovered) {
        ImGui::SetTooltip("%s", tooltip);
    }
    ImGui::PopID();
    return pressed;
}

void draw_navigation_controls(LogView& view, UiState& state, ViewUiState& ui) {
    const bool capture_rects = state.view_test && view.id() == state.view_test_focus_id;
    if (draw_nav_icon_button("first", NavIcon::First, false, "First message (Ctrl+Home)", state,
                             0)) {
        ui::navigate_first(view, ui);
    }
    if (capture_rects) {
        state.nav_rect_min[0] = ImGui::GetItemRectMin();
        state.nav_rect_max[0] = ImGui::GetItemRectMax();
    }
    ImGui::SameLine();
    if (draw_nav_icon_button("last", NavIcon::Last, false, "Last message (Ctrl+End)", state, 1)) {
        ui::navigate_last(view, ui);
    }
    if (capture_rects) {
        state.nav_rect_min[1] = ImGui::GetItemRectMin();
        state.nav_rect_max[1] = ImGui::GetItemRectMax();
    }
    ImGui::SameLine();
    const char* tooltip = ui.auto_scroll ? "Auto-scroll: on (click to stop following)"
                                         : "Auto-scroll: off (click to follow latest)";
    if (draw_nav_icon_button("auto", NavIcon::AutoScroll, ui.auto_scroll, tooltip, state, 2)) {
        ui::toggle_auto_scroll(view, ui);
    }
    if (capture_rects) {
        state.nav_rect_min[2] = ImGui::GetItemRectMin();
        state.nav_rect_max[2] = ImGui::GetItemRectMax();
        state.nav_rects_valid = true;
    }
    state.seen_navigation_controls = true;
    if (ui.auto_scroll) {
        state.seen_auto_scroll_active = true;
    }
}

/// @brief Draw the live/paused state badge and the pause action.
///
/// @param view View whose state is shown.
/// @param state UI state receiving the pause-badge observation.
void draw_view_state_badge(LogView& view, UiState& state) {
    if (view.live()) {
        if (ImGui::Button(view.paused() ? "Resume" : "Pause")) {
            view.set_paused(!view.paused());
        }
        ImGui::SameLine();
        if (view.paused()) {
            state.seen_pause_badge = true;
            ImGui::TextColored(ImVec4(1.0F, 0.65F, 0.25F, 1.0F), "PAUSED (%llu new)",
                               static_cast<unsigned long long>(view.new_since_pause()));
            if (view.overwritten_while_paused() > 0U) {
                ImGui::SameLine();
                ImGui::TextColored(
                    ImVec4(1.0F, 0.40F, 0.40F, 1.0F), "(%llu overwritten)",
                    static_cast<unsigned long long>(view.overwritten_while_paused()));
            }
        } else {
            ImGui::TextColored(ImVec4(0.36F, 0.85F, 0.58F, 1.0F), "LIVE");
        }
    } else {
        ImGui::TextColored(ImVec4(1.0F, 0.65F, 0.25F, 1.0F), "PAUSED SNAPSHOT");
    }
}

/// @brief Select a navigation target and request that its row be revealed.
void select_and_reveal(LogView& view, ViewUiState& ui, std::optional<std::uint64_t> seq) {
    if (!seq.has_value()) {
        return;
    }
    view.select_only(*seq);
    ui.scroll_to = seq;
}

/// @brief Draw the clone and save buttons of one view.
void draw_view_clone_save_actions(LogView& view, UiState& state) {
    ImGui::SameLine();
    if (ImGui::Button("Clone")) {
        state.clone_open = true;
        state.clone_target = view.id();
        state.clone_mode = CloneMode::Live;
        state.clone_options = CloneOptions{};
        state.clone_status.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Save selected")) {
        state.open_save = true;
        state.save_view_id = view.id();
    }
}

/// @brief Draw the bookmark and attention navigation buttons of one view.
void draw_view_bookmark_attention_actions(LogView& view, ViewUiState& ui) {
    ImGui::SameLine();
    if (ImGui::Button("Prev B")) {
        select_and_reveal(view, ui, view.previous_bookmark(view.last_selected()));
    }
    ImGui::SameLine();
    if (ImGui::Button("Next B")) {
        select_and_reveal(view, ui, view.next_bookmark(view.last_selected()));
    }
    ImGui::SameLine();
    if (ImGui::Button("Prev W/E")) {
        select_and_reveal(view, ui, view.previous_attention(view.last_selected()));
    }
    ImGui::SameLine();
    if (ImGui::Button("Next W/E")) {
        select_and_reveal(view, ui, view.next_attention(view.last_selected()));
    }
}

/// @brief Draw the time-anchor clear button when a T0 anchor is set.
void draw_clear_anchor_action(LogView& view) {
    if (!view.time().anchor_ns.has_value()) {
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear T0")) {
        view.time().clear_anchor();
    }
}

/// @brief Draw the navigation controls, clone/save and bookmark actions.
///
/// @param view View acted on.
/// @param state UI state receiving the dialog flags.
/// @param ui Per-view UI state receiving the scroll request.
void draw_view_actions(LogView& view, UiState& state, ViewUiState& ui) {
    ImGui::SameLine();
    draw_navigation_controls(view, state, ui);
    draw_view_clone_save_actions(view, state);
    draw_view_bookmark_attention_actions(view, ui);
    draw_clear_anchor_action(view);
}

/// @brief Draw the level visibility checkboxes.
///
/// @param model View model owning the rebuild scheduling.
/// @param view View whose filter is edited.
void draw_level_filters(LogViewModel& model, LogView& view) {
    ImGui::Separator();
    for (std::size_t i = 0; i < 7U; ++i) {
        if (i > 0U) {
            ImGui::SameLine();
        }
        bool visible = view.filter().criteria().levels[i];
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Checkbox(kLevelNames[i], &visible)) {
            view.filter().criteria().levels[i] = visible;
            begin_view_rebuild(model, view);
        }
        ImGui::PopID();
    }
}

/// @brief Draw the message text filter input.
///
/// @param model View model owning the rebuild scheduling.
/// @param view View whose filter is edited.
/// @param ui Per-view UI state holding the filter buffer.
void draw_text_filter(LogViewModel& model, LogView& view, ViewUiState& ui) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(220.0F);
    if (ImGui::InputTextWithHint("##filter", "message filter", ui.filter_buf,
                                 sizeof(ui.filter_buf))) {
        view.filter().criteria().text = ui.filter_buf;
        begin_view_rebuild(model, view);
    }
}

/// @brief Record one source-mask change and refresh the active-filter flag.
void update_source_mask(LogView& view, std::size_t slot, bool visible, bool& changed) {
    view.filter().criteria().apps[slot] = visible;
    bool any_hidden = false;
    for (const bool shown : view.filter().criteria().apps) {
        any_hidden = any_hidden || !shown;
    }
    view.filter().criteria().app_filter_active = any_hidden;
    changed = true;
}

/// @brief Draw one checkbox row per used application source.
void draw_source_popup_entries(LogViewModel& model, LogView& view, bool& changed) {
    for (std::size_t slot = 0; slot < AppRegistry::capacity; ++slot) {
        const AppSlot& app = model.ring().apps().at(slot);
        if (!app.used) {
            continue;
        }
        ImGui::PushID(static_cast<int>(slot));
        bool visible = view.filter().criteria().apps[slot];
        if (ImGui::Checkbox("##source", &visible)) {
            update_source_mask(view, slot, visible, changed);
        }
        ImGui::SameLine();
        ImGui::Text("%.*s", static_cast<int>(app.text().size()), app.text().data());
        ImGui::PopID();
    }
}

/// @brief Draw the Show-all and Hide-all source mask buttons.
void draw_source_popup_buttons(LogView& view, bool& changed) {
    if (ImGui::Button("Show all")) {
        view.filter().criteria().apps.fill(true);
        view.filter().criteria().app_filter_active = false;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Hide all")) {
        view.filter().criteria().apps.fill(false);
        view.filter().criteria().app_filter_active = true;
        changed = true;
    }
}

/// @brief Draw the source-selection popup for an All view.
void draw_sources_popup(LogViewModel& model, LogView& view) {
    if (!ImGui::BeginPopup("sources")) {
        return;
    }
    ImGui::TextUnformatted("Visible sources");
    bool changed = false;
    draw_source_popup_entries(model, view, changed);
    draw_source_popup_buttons(view, changed);
    if (changed) {
        begin_view_rebuild(model, view);
    }
    ImGui::EndPopup();
}

/// @brief Draw the source filter button and its popup.
///
/// @param model View model supplying the application registry.
/// @param view View whose source mask is edited.
/// @param state UI state handling the auto-open request.
void draw_source_filter(LogViewModel& model, LogView& view, UiState& state) {
    if (view.kind() != ViewKind::All) {
        ImGui::SameLine();
        ImGui::TextDisabled("source: %s", view.source().c_str());
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Sources...")) {
        ImGui::OpenPopup("sources");
    }
    if (state.auto_open_sources_popup) {
        ImGui::OpenPopup("sources");
        state.auto_open_sources_popup = false;
    }
    draw_sources_popup(model, view);
}

/// @brief Draw the find input and its match counter.
///
/// @param model View model owning the find operation.
/// @param view View whose find state is driven.
/// @param ui Per-view UI state holding the find buffer.
void draw_find_controls(LogViewModel& model, LogView& view, ViewUiState& ui) {
    ImGui::SetNextItemWidth(220.0F);
    if (ui.focus_find) {
        ImGui::SetKeyboardFocusHere();
        ui.focus_find = false;
    }
    if (ImGui::InputTextWithHint("##find", "find (Ctrl+F)", ui.find_buf, sizeof(ui.find_buf),
                                 ImGuiInputTextFlags_EnterReturnsTrue)) {
        model.begin_find(view, ui.find_buf);
        while (view.find().active()) {
            static_cast<void>(view.find().step(view.filter(), view.history(), 1'000'000U));
        }
        model.focus_view(view.id());
        if (const auto seq = view.find().next(); seq.has_value()) {
            view.select_only(*seq);
            ui.scroll_to = seq;
        }
    }
    if (view.find().count() > 0U) {
        ImGui::SameLine();
        ImGui::Text("%zu matches", view.find().count());
    } else if (!view.find().query().empty() && !view.find().active()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.9F, 0.5F, 0.4F, 1.0F), "0 matches");
    }
}

/// @brief Draw the timestamp, delta and anomaly threshold controls.
///
/// @param view View whose display modes are edited.
void draw_time_controls(LogView& view) {
    ImGui::SameLine();
    int timestamp_mode = static_cast<int>(view.timestamp_mode());
    ImGui::SetNextItemWidth(110.0F);
    if (ImGui::Combo("##time", &timestamp_mode, "Absolute\0Since boot\0Relative T0\0")) {
        view.timestamp_mode() = static_cast<TimestampMode>(timestamp_mode);
    }
    ImGui::SameLine();
    int delta_mode = static_cast<int>(view.delta_mode());
    ImGui::SetNextItemWidth(120.0F);
    if (ImGui::Combo("##delta", &delta_mode, "Previous\0Per app\0From T0\0")) {
        view.delta_mode() = static_cast<DeltaMode>(delta_mode);
    }
    ImGui::SameLine();
    int threshold_ms = static_cast<int>(view.time().anomaly_threshold_ns / 1'000'000LL);
    ImGui::SetNextItemWidth(80.0F);
    if (ImGui::InputInt("##anomaly", &threshold_ms) && threshold_ms >= 0) {
        view.time().anomaly_threshold_ns = static_cast<std::int64_t>(threshold_ms) * 1'000'000LL;
    }
}

/// @brief Draw the filter rebuild progress bar.
///
/// @param view View whose rebuild is reported.
void draw_rebuild_progress(LogView& view) {
    if (view.filter().rebuilding()) {
        const FilterIndex::Progress progress = view.filter().progress();
        char overlay[96]{};
        std::snprintf(overlay, sizeof(overlay), "filter rebuild %llu/%llu",
                      static_cast<unsigned long long>(progress.scanned),
                      static_cast<unsigned long long>(progress.total));
        ImGui::ProgressBar(static_cast<float>(progress.ratio()), ImVec2(-1.0F, 0.0F), overlay);
    }
}

/// @brief Draw the visible/total record counters line.
///
/// @param model View model supplying the rate.
/// @param view View whose counters are shown.
/// @param state UI state receiving the counters-seen observation.
void draw_view_counters(const LogViewModel& model, const LogView& view, UiState& state) {
    ImGui::Text("visible=%zu total=%zu %s rate=%.0f/s", view.display_count(), view.history().size(),
                view.live() ? "LIVE" : "PAUSED", model.rate());
    state.seen_view_counters = true;
}

void draw_local_controls(LogViewModel& model, LogView& view, UiState& state, ViewUiState& ui) {
    draw_view_state_badge(view, state);
    draw_view_actions(view, state, ui);
    draw_level_filters(model, view);
    draw_text_filter(model, view, ui);
    draw_source_filter(model, view, state);
    draw_find_controls(model, view, ui);
    draw_time_controls(view);
    draw_rebuild_progress(view);
    draw_view_counters(model, view, state);
}

} // namespace nexigen::logview
