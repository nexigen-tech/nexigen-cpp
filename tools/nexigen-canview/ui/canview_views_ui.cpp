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
#include "pane_table.hpp"
#include "record_meta.hpp"
#include "status_snapshot.hpp"
#include "validate_for_view.hpp"

#include <GL/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <implot.h>

namespace nexigen::canview {

void request_view_close(UiState& state, const CanView& view) {
    if (state.model->views().size() > 1U) {
        state.close_view = view.id();
    } else {
        state.status = "at least one view must remain open";
    }
}

void draw_view_context_menu(UiState& state, CanView& view) {
    if (!ImGui::BeginPopupContextWindow("view-context")) {
        return;
    }
    if (ImGui::MenuItem("Rename...")) {
        open_rename_modal(state, view);
    }
    if (ImGui::MenuItem("Clone LIVE")) {
        open_clone_modal(state, view, false);
    }
    if (ImGui::MenuItem("Clone PAUSED")) {
        open_clone_modal(state, view, true);
    }
    ImGui::EndPopup();
}

void draw_view(UiState& state, CanView& view, const CanViewConfig& config) {
    const std::string title = view_window_label(view);
    bool open = true;
    if (state.focus_request == view.id()) {
        ImGui::SetNextWindowFocus();
        state.focus_request.reset();
    }
    if (!ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        if (!open) {
            request_view_close(state, view);
        }
        return;
    }
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        state.model->focus(view.id());
    }
    draw_view_context_menu(state, view);
    if (view.orphaned()) {
        ImGui::TextColored(ImVec4(1.0F, 0.55F, 0.2F, 1.0F), "binding missing; view orphaned");
    }
    draw_trace(state, view, config);
    if (view.table_mode() == TableMode::Overwrite) {
        draw_overwrite(state, view);
    }
    ImGui::End();
    if (!open) {
        request_view_close(state, view);
    }
}

void draw_frame_tab(UiState& state, const std::optional<CanRecordView>& record,
                    const std::optional<std::uint64_t>& seq) {
    if (!record.has_value() || record->message == nullptr) {
        ImGui::TextDisabled("select a record");
        return;
    }
    const auto& message = *record->message;
    ImGui::Text("seq %llu", static_cast<unsigned long long>(*seq));
    ImGui::Text("channel %u  id 0x%x  dlc %u", message.channel_id, message.can_id,
                static_cast<unsigned>(message.dlc));
    ImGui::Text("hw_ts %llu", static_cast<unsigned long long>(message.hardware_timestamp_ns));
    if (!record->is_frame()) {
        ImGui::Text("kind %s reason=%s count=%llu exact=%s", to_string(record->kind()).data(),
                    to_string(meta_gap_reason(record->meta)).data(),
                    static_cast<unsigned long long>(record->gap_count()),
                    meta_count_exact(record->meta) ? "yes" : "at least");
    } else {
        ImGui::Text("data %s", payload_to_hex(message).c_str());
    }
    if (ImGui::Button("Copy data")) {
        ImGui::SetClipboardText(payload_to_hex(message).c_str());
        state.status = "record copied";
    }
}

void draw_bit_tab(UiState& state, CanView& view, const std::optional<CanRecordView>& record) {
    if (!record.has_value() || record->message == nullptr) {
        ImGui::TextDisabled("select a record");
        return;
    }
    state.bit_activity.build(view.source(), record->message->channel_id, record->message->can_id,
                             record->message->extended);
    if (!state.bit_activity.available()) {
        ImGui::TextDisabled("no frames");
        return;
    }
    ImGui::Text("frames=%u bytes=%zu low_confidence=%d", state.bit_activity.frame_count(),
                state.bit_activity.bytes(), state.bit_activity.low_confidence() ? 1 : 0);
    for (std::size_t byte = 0; byte < state.bit_activity.bytes(); ++byte) {
        char line[16]{};
        for (std::size_t bit = 0; bit < 8U; ++bit) {
            line[bit] = state.bit_activity.at(byte, bit).transitions > 0U ? '#' : '.';
        }
        ImGui::Text("%02zu: %s", byte, line);
    }
}

struct DecodedSelection {
    std::optional<CoDecoded> decoded{};
    std::optional<OfflineDecodeSource> source{};
    bool hash_mismatch{false};
};

/// @brief Decode from offline session enrichment when present.
DecodedSelection load_offline_decoded(UiState& state, const std::optional<std::uint64_t>& seq) {
    DecodedSelection out{};
    if (state.offline != nullptr && seq.has_value() && state.import_result.has_value()) {
        if (const auto it = state.offline_index.find(*seq);
            it != state.offline_index.end() && it->second < state.import_result->records.size()) {
            const auto offline = state.offline->decode(state.import_result->records[it->second]);
            if (offline.source != OfflineDecodeSource::None) {
                out.decoded = offline.decoded;
                out.source = offline.source;
                out.hash_mismatch = offline.hash_mismatch;
            }
        }
    }
    return out;
}

/// @brief Decode a live/external frame through the decoder and summary journal.
DecodedSelection load_live_decoded(UiState& state, const std::optional<CanRecordView>& record) {
    DecodedSelection out{};
    if (state.decoder == nullptr || !record.has_value() || record->message == nullptr ||
        !record->is_frame()) {
        return out;
    }
    CanOpenDecoder::CompletedWrite write{};
    const CanOpenDecoder::CompletedWrite* write_ptr = nullptr;
    if (state.summary != nullptr) {
        if (const CoSummaryEntry* entry = state.summary->find(record->seq);
            entry != nullptr && entry->kind == CoSummaryEntry::completed_write) {
            write.index = entry->index;
            write.subindex = entry->subindex;
            write.size = entry->size;
            write_ptr = &write;
        }
    }
    out.decoded = state.decoder->present(*record->message, record->co_map_epoch, write_ptr);
    return out;
}

DecodedSelection load_decoded(UiState& state, const std::optional<std::uint64_t>& seq,
                              const std::optional<CanRecordView>& record) {
    DecodedSelection out = load_offline_decoded(state, seq);
    if (out.decoded.has_value()) {
        return out;
    }
    const DecodedSelection live = load_live_decoded(state, record);
    if (live.decoded.has_value()) {
        out.decoded = live.decoded;
    }
    return out;
}

bool canopen_tab_available(const DecodedSelection& selection) {
    return selection.decoded.has_value() &&
           selection.decoded->status != CoDecodeStatus::Unavailable &&
           selection.decoded->status != CoDecodeStatus::Invalid;
}

void draw_canopen_source(const DecodedSelection& selection) {
    if (!selection.source.has_value()) {
        return;
    }
    ImGui::Text("source: %s", *selection.source == OfflineDecodeSource::Exported
                                  ? "exported"
                                  : "rebuilt from EDS");
    if (selection.hash_mismatch) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "EDS hash mismatch");
    }
}

void draw_canopen_nmt(const NodeBinding* binding) {
    if (binding == nullptr) {
        return;
    }
    const std::uint64_t now_ns = monotonic_ns();
    const std::uint64_t age = binding->heartbeat_seen && now_ns > binding->last_heartbeat_ns
                                  ? now_ns - binding->last_heartbeat_ns
                                  : 0U;
    ImGui::Text("NMT %s heartbeat %s age %llu ms", to_string(binding->nmt_state).data(),
                binding->stale(now_ns) ? "stale" : "fresh", age / 1'000'000ULL);
}

void draw_canopen_decoded(const DecodedSelection& selection) {
    ImGui::TextWrapped("%s", co_inspector_text(*selection.decoded).c_str());
    if (selection.decoded->mapping_stale) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "mapping epoch stale");
    }
}

void draw_canopen_tab(const DecodedSelection& selection, const NodeBinding* binding) {
    if (!canopen_tab_available(selection)) {
        ImGui::TextDisabled("no CANopen route for this record");
        return;
    }
    draw_canopen_source(selection);
    draw_canopen_nmt(binding);
    draw_canopen_decoded(selection);
}

const NodeBinding* inspector_binding(UiState& state, const std::optional<CanRecordView>& record,
                                     const DecodedSelection& decoded) {
    if (record.has_value() && record->message != nullptr && state.registry != nullptr &&
        record->co_node_index < CanOpenRegistry::capacity) {
        if (const NodeBinding* binding = state.registry->at(record->co_node_index);
            binding != nullptr) {
            return binding;
        }
    }
    if (record.has_value() && record->message != nullptr && state.offline != nullptr &&
        decoded.decoded.has_value()) {
        return state.offline->registry().find(record->message->channel_id,
                                              decoded.decoded->node_id);
    }
    return nullptr;
}

void draw_inspector(UiState& state) {
    const std::string title(pane_label("draw_inspector"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    CanView* view = state.model->focused();
    if (view == nullptr) {
        ImGui::TextDisabled("no focused view");
        ImGui::End();
        return;
    }
    const auto seq = view->last_selected();
    const auto record = seq.has_value() ? view->source().find(*seq) : std::nullopt;
    const DecodedSelection decoded = load_decoded(state, seq, record);
    const NodeBinding* binding = inspector_binding(state, record, decoded);
    if (ImGui::BeginTabBar("inspector-tabs")) {
        if (ImGui::BeginTabItem("Frame")) {
            draw_frame_tab(state, record, seq);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("CANopen")) {
            draw_canopen_tab(decoded, binding);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Bit Activity")) {
            draw_bit_tab(state, *view, record);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void draw_export_controls(UiState& state, CanView& view) {
    ImGui::SeparatorText("Export");
    ImGui::SetNextItemWidth(260.0F);
    ImGui::InputText("Path##export", state.export_path, sizeof(state.export_path));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F);
    ImGui::Combo("Format", &state.export_format, "JSONL\0CSV\0TXT\0");
    if (ImGui::Button("Save selected")) {
        if (view.table_mode() == TableMode::Overwrite) {
            export_selected_keys(state, false);
        } else {
            export_trace_selection(state, view);
        }
    }
    if (view.table_mode() == TableMode::Overwrite) {
        ImGui::SameLine();
        if (ImGui::Button("All frames")) {
            export_selected_keys(state, true);
        }
    }
    if (state.export_writer != nullptr) {
        const auto progress = state.export_writer->progress();
        const std::uint64_t skipped = progress.skipped + state.export_skipped;
        ImGui::Text("export %llu/%llu skipped=%llu",
                    static_cast<unsigned long long>(progress.written),
                    static_cast<unsigned long long>(state.export_total),
                    static_cast<unsigned long long>(skipped));
        ImGui::SameLine();
        if (ImGui::Button("Cancel export")) {
            state.export_writer->cancel();
            state.export_writer.reset();
            state.export_decoder.reset();
            state.export_router = nullptr;
            state.export_registry.reset();
            state.status = "export cancelled";
        }
    }
}

void draw_status_channels(UiState& state) {
    for (const auto& channel : state.channels) {
        const UiState::LiveStatus& live = state.live_status[channel.channel_id % 32];
        const char* state_text = "waiting";
        if (state.capture == nullptr && !live.seen) {
            state_text = "offline";
        } else if (!channel.enabled) {
            state_text = "disabled";
        } else if (live.seen) {
            state_text = "live";
        }
        ImGui::Text("channel %s id=%u %s", channel.name.c_str(), channel.channel_id, state_text);
        if (live.seen) {
            ImGui::Text("  status %s rx=%llu tx=%llu drop=%llu",
                        nexigen::wire::can::to_string(live.status).c_str(),
                        static_cast<unsigned long long>(live.status.rx_count),
                        static_cast<unsigned long long>(live.status.tx_count),
                        static_cast<unsigned long long>(live.status.dropped_count));
        }
        if (channel.nominal_bitrate == 0U && channel.data_bitrate == 0U) {
            ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "  bitrate: n/a");
        }
    }
}

void draw_status_io(UiState& state) {
    if (state.import_result.has_value()) {
        for (const auto& channel : state.import_result->header.channels) {
            if (const auto* status =
                    SessionImporter::status_for(*state.import_result, channel.channel_id);
                status != nullptr) {
                ImGui::Text("imported status %s: %s rx=%llu tx=%llu", channel.name.c_str(),
                            nexigen::wire::can::to_string(status->status).c_str(),
                            static_cast<unsigned long long>(status->status.rx_count),
                            static_cast<unsigned long long>(status->status.tx_count));
            }
        }
    }
    if (state.import_running) {
        ImGui::Text("import: running");
    } else if (state.import_result.has_value()) {
        ImGui::Text("import: %zu records, malformed=%zu", state.import_result->records.size(),
                    state.import_result->malformed);
    }
    if (CanView* focused = state.model->focused(); focused != nullptr) {
        const auto progress = focused->index().progress();
        if (progress.active) {
            ImGui::Text("filter rebuild %llu/%llu",
                        static_cast<unsigned long long>(progress.scanned),
                        static_cast<unsigned long long>(progress.total));
        }
        if (focused->find().rebuilding()) {
            ImGui::Text("find %zu/%zu", focused->find().scanned(), focused->find().total());
        }
        draw_export_controls(state, *focused);
    }
}

void draw_status(UiState& state, const CanViewConfig& /*config*/) {
    const std::string title(pane_label("draw_status"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    CaptureStats capture_stats{};
    if (state.capture != nullptr) {
        capture_stats = state.capture->stats();
    }
    StatusSources sources{};
    sources.capture = state.capture != nullptr ? &capture_stats : nullptr;
    sources.ring = state.ring.get();
    sources.overwrite = &state.overwrite;
    sources.eds = state.eds_library.get();
    sources.reindex = state.reindexer.get();
    sources.export_writer = state.export_writer.get();
    sources.import = state.import_result.has_value() ? &*state.import_result : nullptr;
    sources.rejected = &state.rejected;
    const auto snapshot = collect_status(sources);
    ImGui::TextWrapped("%s", snapshot.to_string().c_str());
    ImGui::Text("time base: %s",
                nexigen::chrono::TimeBaseClock::attached() ? "attached" : "unavailable");
    ImGui::Text("ECO: %s trigger=%s cpu=%.1f%% rate=%.0f", to_string(state.guard.mode()).data(),
                to_string(state.guard.trigger()).data(), state.guard.cpu_percent(),
                state.guard.rate_ewma());
    if (state.plan.degraded) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "degraded 16 MiB mode");
    }
    ImGui::Text("plan: ring=%zu paused=%zu overwrite=%zu heatmap=%zu eds=%d",
                state.plan.ring_capacity, state.plan.paused_snapshots, state.plan.overwrite_rows,
                state.plan.heatmap_columns, state.plan.eds_enabled ? 1 : 0);
    if (state.shared_time_warning) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "shared timebase: clocks diverge");
    }
    if (!state.clone_summary.empty()) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "clone: %s",
                           state.clone_summary.c_str());
    }
    draw_status_channels(state);
    draw_status_io(state);
    ImGui::End();
}

void rebuild_heatmap(UiState& state, const CanViewConfig& /*config*/) {
    const std::uint64_t now = monotonic_ns();
    if (now - state.last_heatmap_ns <= 250'000'000ULL || state.ring->tail() <= state.ring->head()) {
        return;
    }
    state.last_heatmap_ns = now;
    std::array<ChannelTiming, 32> timings{};
    for (const auto& channel : state.channels) {
        timings[channel.channel_id % 32] =
            ChannelTiming{channel.nominal_bitrate, channel.data_bitrate, channel.fd};
    }
    std::uint64_t newest = 0U;
    if (const auto record = state.ring->find(state.ring->tail() - 1U);
        record.has_value() && record->message != nullptr) {
        newest = record->message->hardware_timestamp_ns;
    }
    const std::uint64_t start = newest > 10'000'000'000ULL ? newest - 10'000'000'000ULL : 0U;
    state.heatmap.rebuild(*state.source, &state.time, HeatmapAxis::SharedHardware, start,
                          newest + 1U, state.heatmap_channel, timings);
}

int heatmap_channel_index(const UiState& state) {
    for (std::size_t index = 0; index < state.channels.size(); ++index) {
        if (state.channels[index].channel_id == state.heatmap_channel) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

void draw_heatmap_channel_combo(UiState& state) {
    const int selected = heatmap_channel_index(state);
    ImGui::SetNextItemWidth(140.0F);
    if (!ImGui::BeginCombo("Channel",
                           selected >= 0
                               ? state.channels[static_cast<std::size_t>(selected)].name.c_str()
                               : "?")) {
        return;
    }
    for (std::size_t index = 0; index < state.channels.size(); ++index) {
        const bool active = state.channels[index].channel_id == state.heatmap_channel;
        if (ImGui::Selectable(state.channels[index].name.c_str(), active)) {
            state.heatmap_channel = state.channels[index].channel_id;
            state.last_heatmap_ns = 0U;
        }
    }
    ImGui::EndCombo();
}

void draw_heatmap_axis_controls(UiState& state) {
    int axis = static_cast<int>(state.heatmap.axis());
    if (ImGui::Combo("Axis", &axis, "UTC\0HW lanes\0Shared HW\0")) {
        state.heatmap.set_axis(static_cast<HeatmapAxis>(axis));
        state.last_heatmap_ns = 0U;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step -")) {
        state.heatmap.step_finer();
        state.last_heatmap_ns = 0U;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step +")) {
        state.heatmap.step_coarser();
        state.last_heatmap_ns = 0U;
    }
}

void draw_heatmap_follow(UiState& state) {
    ImGui::SameLine();
    bool follow = state.heatmap.follow();
    if (ImGui::Checkbox("Follow", &follow)) {
        state.heatmap.set_follow(follow);
    }
    ImGui::Text("effective step: %.3f ms (requested %.3f ms)",
                static_cast<double>(state.heatmap.effective_step_ns()) / 1'000'000.0,
                static_cast<double>(state.heatmap.requested_step_ns()) / 1'000'000.0);
}

void draw_heatmap_controls(UiState& state) {
    if (!state.channels.empty()) {
        draw_heatmap_channel_combo(state);
        ImGui::SameLine();
    }
    draw_heatmap_axis_controls(state);
    draw_heatmap_follow(state);
}

[[nodiscard]] std::vector<double> collect_heatmap_values(UiState& state, std::size_t& missing) {
    std::vector<double> values(state.heatmap.column_count(),
                               std::numeric_limits<double>::quiet_NaN());
    for (std::size_t column = 0; column < values.size(); ++column) {
        const auto load = state.heatmap.load(column, state.heatmap_channel);
        if (load.missing_bitrate && !load.measured_available) {
            ++missing;
            continue;
        }
        values[column] = load.estimated_available ? load.estimated : load.measured;
    }
    return values;
}

void draw_heatmap_missing_warning(std::size_t missing) {
    if (missing == 0U) {
        return;
    }
    ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F),
                       "n/a: %zu column(s) have no configured bitrate", missing);
}

void handle_heatmap_click(UiState& state, std::size_t column) {
    const auto target = state.heatmap.click_record(column);
    if (!target.has_value()) {
        return;
    }
    if (CanView* focused = state.model->focused(); focused != nullptr) {
        static_cast<void>(focused->focus_record(*target));
    }
}

void draw_heatmap_hover(UiState& state, std::size_t column_count) {
    if (!ImPlot::IsPlotHovered()) {
        return;
    }
    const double mouse = ImPlot::GetPlotMousePos().x;
    if (mouse < 0.0 || mouse >= static_cast<double>(column_count)) {
        return;
    }
    const auto column = static_cast<std::size_t>(mouse);
    const auto load = state.heatmap.load(column, state.heatmap_channel);
    if (load.missing_bitrate && !load.measured_available) {
        ImGui::SetTooltip("n/a: missing bitrate");
        return;
    }
    if (ImGui::IsMouseClicked(0)) {
        handle_heatmap_click(state, column);
    }
}

void draw_heatmap_plot(UiState& state) {
    std::size_t missing = 0U;
    const std::vector<double> values = collect_heatmap_values(state, missing);
    draw_heatmap_missing_warning(missing);
    if (!ImPlot::BeginPlot("Bus load", ImVec2(-1, 180))) {
        return;
    }
    ImPlot::PlotHeatmap("load", values.data(), 1, static_cast<int>(values.size()), 0.0, 1.0,
                        nullptr, ImPlotPoint{0.0, 0.0},
                        ImPlotPoint{static_cast<double>(values.size()), 1.0});
    draw_heatmap_hover(state, values.size());
    ImPlot::EndPlot();
}

void draw_heatmap(UiState& state, const CanViewConfig& config) {
    const std::string title(pane_label("draw_heatmap"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    rebuild_heatmap(state, config);
    draw_heatmap_controls(state);
    if (state.heatmap.column_count() == 0U) {
        ImGui::TextDisabled("no bus-load data");
    } else {
        draw_heatmap_plot(state);
    }
    ImGui::End();
}

} // namespace nexigen::canview
