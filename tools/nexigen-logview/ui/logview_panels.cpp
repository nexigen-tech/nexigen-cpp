/// @file logview_panels.cpp
/// @brief Inspector, minimap, status and workspace panels.
#include "logview_ui_state.hpp"

#include <imgui.h>

#include "pane_table.hpp"
#include "time_formatter.hpp"

namespace nexigen::logview {

void draw_inspector(LogViewModel& model, UiState& state) {
    if (state.input_test && state.input_phase < 5) {
        ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImVec2(800.0F, 80.0F), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(700.0F, 400.0F), ImGuiCond_Always);
        ImGui::SetNextWindowCollapsed(false);
        ImGui::SetNextWindowFocus();
    }
    const std::string title(pane_label("draw_inspector"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    LogView* view = model.focused_view();
    const auto selected = view != nullptr ? view->last_selected() : std::nullopt;
    if (!selected.has_value()) {
        ImGui::TextUnformatted("Select a record to inspect.");
        ImGui::End();
        return;
    }
    const auto record = view->history().find(*selected);
    if (!record.has_value()) {
        ImGui::TextUnformatted("The selected record has been evicted.");
        ImGui::End();
        return;
    }
    state.inspected_seq = record->seq;
    const FormattedTime stamp = TimeFormatter::format_timestamp(
        record->frame->timestamp_ns, view->timestamp_mode(), view->time());
    const FormattedTime delta = TimeFormatter::format_delta(selected_delta(*view, *record));
    ImGui::Text("index: %llu", static_cast<unsigned long long>(record->seq));
    ImGui::Text("kind: %s", to_string(record->kind).data());
    ImGui::Text("timestamp: %s", stamp.text.data());
    ImGui::Text("delta: %s", delta.text.data());
    ImGui::Text("application: %.*s", static_cast<int>(record->frame->app_id_text().size()),
                record->frame->app_id_text().data());
    ImGui::Text("context: %u", record->frame->context_id);
    state.seen_inspector_meta = true;
    ImGui::Text("level: %s", nexigen::core::to_string(record->frame->log_level).data());
    ImGui::Text("thread: %u  pid: %u", record->frame->thread_id, record->frame->pid);
    ImGui::Text("publisher drop counter: %u", record->frame->dropped_counter);
    ImGui::Text("wire version: %u", record->frame->version);
    if (payload_may_be_truncated(*record->frame)) {
        ImGui::TextColored(ImVec4(1.0F, 0.68F, 0.30F, 1.0F),
                           "Payload is at capacity; the producer may have truncated it.");
    }
    ImGui::Separator();
    ImGui::TextWrapped("%.*s", static_cast<int>(record->frame->payload_text().size()),
                       record->frame->payload_text().data());
    if (ImGui::Button("Copy record")) {
        const std::string text = ui::copy_selected(model);
        if (!text.empty()) {
            ImGui::SetClipboardText(text.c_str());
            state.copied = true;
        }
    }
    if (state.capture_copy_rect) {
        state.copy_rect_min = ImGui::GetItemRectMin();
        state.copy_rect_max = ImGui::GetItemRectMax();
        state.copy_rect_valid = true;
        state.capture_copy_rect = false;
    }
    ImGui::End();
}

void draw_minimap(LogViewModel& model) {
    const std::string title(pane_label("draw_minimap"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y),
                        IM_COL32(18, 20, 24, 255));
    if (const LogView* view = model.focused_view(); view != nullptr) {
        const Minimap& minimap = view->minimap();
        for (std::size_t i = 0; i < Minimap::bucket_count; ++i) {
            const MinimapBucket& bucket = minimap.at(i);
            if (bucket.errors == 0U && bucket.fatals == 0U && bucket.bookmarks == 0U) {
                continue;
            }
            const float y0 = origin.y + size.y * static_cast<float>(i) / 1024.0F;
            const float y1 = origin.y + size.y * static_cast<float>(i + 1U) / 1024.0F;
            if (bucket.fatals > 0U) {
                draw->AddRectFilled(ImVec2(origin.x, y0), ImVec2(origin.x + size.x, y1),
                                    IM_COL32(220, 45, 55, 190));
            } else if (bucket.errors > 0U) {
                draw->AddRectFilled(ImVec2(origin.x, y0), ImVec2(origin.x + size.x, y1),
                                    IM_COL32(230, 120, 50, 170));
            }
            if (bucket.bookmarks > 0U) {
                draw->AddRectFilled(ImVec2(origin.x + size.x - 6.0F, y0),
                                    ImVec2(origin.x + size.x, y1), IM_COL32(240, 210, 70, 230));
            }
        }
    }
    ImGui::Dummy(size);
    ImGui::End();
}

void draw_status(LogViewModel& model, UiState& state) {
    const std::string title(pane_label("draw_status"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    ImGui::Text("service: %s", model.runtime_service_name().c_str());
    ImGui::Text("memory budget: %u MiB", model.runtime_memory_mb());
    ImGui::Text("live: %s", state.live ? "attached" : "unavailable (offline)");
    ImGui::Text("time base: %s",
                model.base_time().time_base_attached ? "attached" : "sampled offset");
    ImGui::Text("publishers: %u", state.capture_stats.publishers);
    ImGui::Text("received: %llu  lost: %llu  rejected: %llu",
                static_cast<unsigned long long>(state.capture_stats.received),
                static_cast<unsigned long long>(state.capture_stats.overflow),
                static_cast<unsigned long long>(state.capture_stats.rejected));
    ImGui::Text("hand-off: %zu / 65536", state.capture_stats.ingress_size);
    ImGui::Text("last transport error: %d", state.capture_stats.last_error);
    ImGui::Text("imported: %llu malformed: %llu mixed boot: %s",
                static_cast<unsigned long long>(model.import_stats().imported),
                static_cast<unsigned long long>(model.import_stats().malformed),
                model.import_stats().mixed_boot ? "yes" : "no");
    ImGui::Text("history: %llu / %zu  evictions: %llu",
                static_cast<unsigned long long>(model.ring().size()), model.ring().capacity(),
                static_cast<unsigned long long>(model.ring().evictions()));
    ImGui::Text("selected: %llu",
                static_cast<unsigned long long>(
                    model.focused_view() != nullptr ? model.focused_view()->selected_count() : 0U));
    ImGui::End();
}

void draw_workspace(LogViewModel& model, UiState& state) {
    if (model.view_count() != 0U) {
        return;
    }
    const std::string title(pane_label("draw_workspace"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted("No log views are open.");
    ImGui::TextUnformatted("Open `All logs` or an application from the Sources panel.");
    if (ImGui::Button("Open All logs")) {
        const auto created = model.create_view(ViewKind::All, {});
        if (!created) {
            state.status = "LIVE view limit reached (8 including All)";
        }
    }
    ImGui::End();
}

} // namespace nexigen::logview
