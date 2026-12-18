/// @file logview_modals.cpp
/// @brief Save, clone, open and colors modal windows.
#include "logview_ui_state.hpp"

#include <imgui.h>

namespace nexigen::logview {

void draw_save_modal(LogViewModel& model, UiState& state) {
    if (state.open_save) {
        ImGui::OpenPopup("Save selected records");
        state.open_save = false;
    }
    if (!ImGui::BeginPopupModal("Save selected records", nullptr,
                                ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    ImGui::InputText("path", state.save_path, sizeof(state.save_path));
    const char* formats[] = {"JSONL", "CSV", "TXT"};
    int current = static_cast<int>(state.save_format);
    if (ImGui::Combo("format", &current, formats, 3)) {
        state.save_format = static_cast<ExportFormat>(current);
    }
    if (ImGui::Button("Save")) {
        const ViewId target = state.save_view_id != 0U ? state.save_view_id : model.focused_id();
        const auto started = model.start_export(target, state.save_path, state.save_format);
        if (started) {
            state.status = "export started";
        } else if (model.exporting()) {
            state.status = "export failed: another export is already running";
        } else {
            state.status = "export failed to start (select records first)";
        }
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

/// @brief Draw the clone dialog header, mode radios and the copy-state label.
///
/// @param source View being cloned.
/// @param state UI state holding the selected clone mode.
void draw_clone_header(const LogView& source, UiState& state) {
    ImGui::Text("Clone: Log: %s", source.title().c_str());
    int mode = static_cast<int>(state.clone_mode);
    if (ImGui::RadioButton("LIVE", &mode, static_cast<int>(CloneMode::Live))) {
        state.clone_mode = CloneMode::Live;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("PAUSED", &mode, static_cast<int>(CloneMode::Paused))) {
        state.clone_mode = CloneMode::Paused;
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Copy state");
}

/// @brief Draw the clone dialog's copy-state checkboxes.
///
/// @param state UI state holding the clone options.
void draw_clone_options(UiState& state) {
    ImGui::Checkbox("Levels", &state.clone_options.levels);
    ImGui::SameLine();
    ImGui::Checkbox("Text filter", &state.clone_options.text);
    ImGui::Checkbox("Timestamp mode", &state.clone_options.timestamp_mode);
    ImGui::SameLine();
    ImGui::Checkbox("Delta mode", &state.clone_options.delta_mode);
    ImGui::Checkbox("Anomaly threshold", &state.clone_options.anomaly_threshold);
    ImGui::SameLine();
    ImGui::Checkbox("Selection", &state.clone_options.selection);
    ImGui::Checkbox("Bookmarks", &state.clone_options.bookmarks);
    ImGui::SameLine();
    ImGui::Checkbox("T0", &state.clone_options.t0);
    ImGui::Checkbox("Find query", &state.clone_options.find);
}

/// @brief Draw the mode hint and the last clone status line.
///
/// @param state UI state holding the mode and status text.
void draw_clone_hint(const UiState& state) {
    if (state.clone_mode == CloneMode::Live) {
        ImGui::TextDisabled("LIVE clone follows the shared tail and starts at the newest record.");
    } else {
        ImGui::TextDisabled("PAUSED clone copies at most 1 MiB of the newest records.");
    }
    if (!state.clone_status.empty()) {
        ImGui::TextColored(ImVec4(1.0F, 0.55F, 0.35F, 1.0F), "%s", state.clone_status.c_str());
    }
}

/// @brief Draw the clone/cancel buttons and apply the clone request.
///
/// @param model View model owning the clone operation.
/// @param state UI state carrying the request and receiving the outcome.
void draw_clone_actions(LogViewModel& model, UiState& state) {
    if (ImGui::Button("Clone")) {
        const ImGuiID target_dock = focused_dock_id(model);
        const auto created =
            model.clone_view(state.clone_target, state.clone_mode, state.clone_options);
        if (created) {
            state.pending_dock[*created] = target_dock;
            state.status = model.last_clone_status();
            if (state.status.empty()) {
                state.status = "clone created";
            }
            state.clone_status.clear();
            ImGui::CloseCurrentPopup();
        } else if (state.clone_mode == CloneMode::Live) {
            state.clone_status = model.live_view_count() >= kMaxLiveViews
                                     ? "LIVE view limit reached (8 including All)"
                                     : "view allocation failed";
        } else {
            state.clone_status = model.paused_view_count() >= kMaxPausedViews
                                     ? "PAUSED view limit reached (16)"
                                     : "snapshot allocation failed";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        ImGui::CloseCurrentPopup();
    }
}

void draw_clone_modal(LogViewModel& model, UiState& state) {
    if (state.clone_open) {
        ImGui::OpenPopup("Clone view");
        state.clone_open = false;
    }
    if (!ImGui::BeginPopupModal("Clone view", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    const LogView* source = model.view(state.clone_target);
    if (source == nullptr) {
        ImGui::TextUnformatted("The source view is no longer open.");
        if (ImGui::Button("Close")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
        return;
    }
    draw_clone_header(*source, state);
    draw_clone_options(state);
    draw_clone_hint(state);
    draw_clone_actions(model, state);
    ImGui::EndPopup();
}

void draw_open_modal(LogViewModel& model, UiState& state) {
    if (state.open_open) {
        ImGui::OpenPopup("Open log file");
        state.open_open = false;
    }
    if (state.input_test) {
        ImGui::SetNextWindowPos(ImVec2(500.0F, 550.0F), ImGuiCond_Always);
    }
    if (!ImGui::BeginPopupModal("Open log file", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    ImGui::InputText("path", state.open_path, sizeof(state.open_path));
    if (ui::open_requires_confirmation(state.live, model.ring().size())) {
        ImGui::TextColored(ImVec4(1.0F, 0.72F, 0.25F, 1.0F),
                           "Live capture is running; opening replaces the current history.");
    }
    const bool open_clicked = ImGui::Button("Open");
    if (state.capture_open_modal_rect) {
        state.open_modal_rect_min = ImGui::GetItemRectMin();
        state.open_modal_rect_max = ImGui::GetItemRectMax();
        state.open_modal_rect_valid = true;
        state.capture_open_modal_rect = false;
    }
    if (open_clicked) {
        const auto imported = ui::open_file(model, state.open_path);
        state.status = imported ? "import started" : "import failed";
        state.open_clicked = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void draw_colors_modal(LogViewModel& model, UiState& state) {
    if (state.open_colors) {
        ImGui::OpenPopup("Colors");
        state.open_colors = false;
    }
    if (!ImGui::BeginPopupModal("Colors", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }
    int mode = static_cast<int>(model.colors().mode());
    const char* modes[] = {"Combined", "Criticality"};
    if (ImGui::Combo("mode", &mode, modes, 2)) {
        model.colors().set_mode(static_cast<ColorMode>(mode));
    }
    for (std::size_t i = 0; i < 7U; ++i) {
        ImGui::PushID(static_cast<int>(i));
        LevelStyle& style = model.colors().level(static_cast<nexigen::core::LogLevel>(i));
        ImGui::ColorEdit4("text", &style.text.r, ImGuiColorEditFlags_AlphaBar);
        ImGui::ColorEdit4("background", &style.background.r, ImGuiColorEditFlags_AlphaBar);
        ImGui::PopID();
    }
    if (LogView* view = model.focused_view(); view != nullptr) {
        int threshold_ms = static_cast<int>(view->time().anomaly_threshold_ns / 1'000'000LL);
        if (ImGui::InputInt("anomaly threshold (ms)", &threshold_ms) && threshold_ms >= 0) {
            view->time().anomaly_threshold_ns =
                static_cast<std::int64_t>(threshold_ms) * 1'000'000LL;
        }
    }
    if (ImGui::Button("Reset")) {
        model.reset_colors();
    }
    ImGui::SameLine();
    if (ImGui::Button("Close")) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void draw_modals(LogViewModel& model, UiState& state) {
    draw_save_modal(model, state);
    draw_open_modal(model, state);
    draw_colors_modal(model, state);
    draw_clone_modal(model, state);
}

} // namespace nexigen::logview
