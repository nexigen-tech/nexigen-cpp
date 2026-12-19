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

std::string view_window_label(const CanView& view) {
    std::string label = "Can: ";
    label += view.title();
    label += "###canview-view-";
    label += std::to_string(view.id());
    return label;
}

void open_clone_modal(UiState& state, const CanView& view, bool paused) {
    state.clone_paused = paused;
    std::snprintf(state.clone_title, sizeof(state.clone_title), "%s (%s)", view.title().c_str(),
                  paused ? "paused" : "live");
    state.clone_modal = true;
}

void open_rename_modal(UiState& state, const CanView& view) {
    std::snprintf(state.rename_title, sizeof(state.rename_title), "%s", view.title().c_str());
    state.rename_modal = true;
}

void draw_import_button(UiState& state) {
    ImGui::SameLine();
    if (ImGui::Button("Import session")) {
        state.show_import = true;
    }
}

void draw_view_toolbar_buttons(UiState& state, CanView& view) {
    const bool paused = view.paused();
    if (ImGui::Button(paused ? "Resume" : "Pause")) {
        view.set_paused(!view.paused());
        state.status = view.paused() ? "view paused" : "view resumed";
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", paused ? "PAUSED" : "LIVE");
    ImGui::SameLine();
    if (ImGui::Button("Clone LIVE")) {
        open_clone_modal(state, view, false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Clone PAUSED")) {
        open_clone_modal(state, view, true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Rename")) {
        open_rename_modal(state, view);
    }
}

void draw_toolbar_actions(UiState& state) {
    CanView* focused = state.model->ensure_focused();
    if (focused == nullptr) {
        if (ImGui::Button("Import session")) {
            state.show_import = true;
        }
        return;
    }
    draw_view_toolbar_buttons(state, *focused);
    draw_import_button(state);
}

void draw_toolbar(UiState& state, const CanViewConfig& /*config*/, const CliOptions& options) {
    const std::string title(pane_label("draw_toolbar"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted("nexigen-canview");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", state.status.c_str());
    ImGui::SameLine();
    draw_toolbar_actions(state);
    ImGui::SameLine();
    ImGui::Text("channels=%zu views=%zu", state.channels.size(), state.model->views().size());
    if (state.shared_time_warning) {
        ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F),
                           "warning: channel hardware clocks diverge");
    }
    if (!state.import_banner.empty()) {
        if (state.import_banner_warning) {
            ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "%s", state.import_banner.c_str());
        } else {
            ImGui::TextDisabled("%s", state.import_banner.c_str());
        }
    }
    if (options.ui_smoke) {
        ImGui::SameLine();
        ImGui::TextDisabled("smoke");
    }
    ImGui::End();
}

void draw_channel_rows(UiState& state, const CanViewConfig& /*config*/) {
    for (const auto& channel : state.channels) {
        bool visible = true;
        if (CanView* view = state.model->focused(); view != nullptr) {
            visible = view->filter().channel_visible(channel.channel_id);
        }
        if (ImGui::Checkbox(channel.name.c_str(), &visible)) {
            static_cast<void>(
                state.model->set_focused_channel_visible(channel.channel_id, visible));
        }
        ImGui::SameLine();
        ImGui::TextDisabled("id=%u %s", channel.channel_id, channel.enabled ? "enabled" : "off");
    }
}

void draw_configure_panel(UiState& state, const CanViewConfig& /*config*/) {
    if (!state.show_configure) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(360, 220), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Configure channels", &state.show_configure)) {
        for (const auto& channel : state.channels) {
            ImGui::Text("%s (id %u)", channel.name.c_str(), channel.channel_id);
        }
        if (state.channels.empty()) {
            ImGui::TextDisabled("no profiles");
        }
    }
    ImGui::End();
}

void draw_capture_controls(UiState& state) {
    if (state.capture != nullptr && ImGui::Button("Restart capture")) {
        state.capture->stop();
        state.status = state.capture->start() ? "capture restarted" : "capture restart failed";
    }
    if (state.capture == nullptr) {
        ImGui::TextDisabled("capture stopped");
    }
    ImGui::SameLine();
    if (ImGui::Button("Configure channels")) {
        state.show_configure = true;
    }
}

std::optional<std::uint32_t> parse_hex_u32(const char* text);

void reload_eds(UiState& state) {
    if (state.eds_library == nullptr) {
        return;
    }
    bool reloaded = false;
    for (std::uint16_t slot = 0; slot < CanOpenRegistry::capacity; ++slot) {
        const NodeBinding* binding = state.registry->at(slot);
        if (binding == nullptr || binding->eds_path.empty()) {
            continue;
        }
        const auto loaded = state.eds_library->load(binding->eds_path);
        if (loaded.reloaded) {
            reloaded = true;
        }
        for (const auto& diagnostic : loaded.diagnostics) {
            state.eds_diagnostics.push_back(diagnostic.message);
        }
        if (loaded.dictionary != nullptr) {
            static_cast<void>(state.registry->refresh_dictionary(
                binding->eds_path, loaded.dictionary, loaded.dictionary->content_hash()));
        }
    }
    state.decoder->rebuild();
    state.reindexer->begin(*state.ring, *state.router);
    refresh_registry_views(state);
    if (reloaded) {
        state.status = "warning: EDS changed; bindings refreshed";
        state.eds_diagnostics.push_back("EDS file changed; bindings refreshed");
    } else {
        state.status = "EDS unchanged";
    }
}

void draw_binding_row(UiState& state, std::uint16_t slot, const NodeBinding& binding) {
    ImGui::PushID(slot);
    ImGui::ColorButton("##colour", ImGui::ColorConvertU32ToFloat4(binding.colour),
                       ImGuiColorEditFlags_NoTooltip, ImVec2(14.0F, 14.0F));
    ImGui::SameLine();
    const std::uint64_t now_ns = monotonic_ns();
    const bool stale = binding.stale(now_ns);
    ImGui::Text("ch%u node%u %s [%s%s]", binding.channel_id, binding.node_id, binding.alias.c_str(),
                to_string(binding.nmt_state).data(), stale ? " stale" : "");
    if (binding.heartbeat_seen) {
        const std::uint64_t age =
            now_ns > binding.last_heartbeat_ns ? now_ns - binding.last_heartbeat_ns : 0U;
        ImGui::SameLine();
        ImGui::TextDisabled("hb %llu ms", age / 1'000'000ULL);
    }
    ImGui::SameLine();
    if (ImGui::Button("Open Node")) {
        const auto view = state.model->create_view(
            ViewKind::Node, binding.channel_id, binding.node_id,
            "Node " + std::to_string(binding.node_id), ViewDefaults{}, slot);
        if (view.has_value()) {
            state.model->focus(*view);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove")) {
        static_cast<void>(state.registry->unbind_slot(slot));
        state.decoder->rebuild();
        state.reindexer->begin(*state.ring, *state.router);
        refresh_registry_views(state);
        state.status = "binding removed";
    }
    ImGui::PopID();
}

void apply_binding(UiState& state, std::uint16_t channel, std::uint8_t node,
                   const std::string& path) {
    state.eds_diagnostics.clear();
    const auto loaded = state.eds_library->load(path);
    for (const auto& diagnostic : loaded.diagnostics) {
        state.eds_diagnostics.push_back(diagnostic.message);
    }
    const auto bound =
        state.registry->bind(channel, node, "", 0xFF4FC3F7U, loaded.dictionary, path, true);
    if (!bound.has_value()) {
        if (bound.error() == nexigen::core::ErrorCode::ResourceExhausted) {
            state.status = "binding limit reached (128)";
        } else if (bound.error() == nexigen::core::ErrorCode::Conflict) {
            state.status = "binding exists";
        } else {
            state.status = "binding rejected";
        }
        return;
    }
    state.decoder->rebuild();
    state.reindexer->begin(*state.ring, *state.router);
    refresh_registry_views(state);
    state.status = "binding added";
}

bool parse_bind_inputs(UiState& state, std::uint16_t& channel, std::uint8_t& node) {
    const auto parsed_channel = parse_hex_u32(state.eds_channel);
    std::uint32_t parsed_node = 0U;
    if (state.eds_node[0] != '\0') {
        const auto result = std::from_chars(
            state.eds_node, state.eds_node + std::strlen(state.eds_node), parsed_node);
        if (result.ec != std::errc{}) {
            parsed_node = 0U;
        }
    }
    if (!parsed_channel.has_value() || parsed_node == 0U || parsed_node >= 128U ||
        state.eds_path[0] == '\0') {
        state.status = "binding input is invalid";
        return false;
    }
    channel = static_cast<std::uint16_t>(*parsed_channel);
    node = static_cast<std::uint8_t>(parsed_node);
    return true;
}

void draw_bind_confirm(UiState& state) {
    if (!state.bind_confirm) {
        return;
    }
    ImGui::OpenPopup("Replace binding");
    if (ImGui::BeginPopupModal("Replace binding", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("A binding for ch%u node%u already exists.", state.bind_channel,
                    static_cast<unsigned>(state.bind_node));
        if (ImGui::Button("Replace")) {
            apply_binding(state, state.bind_channel, state.bind_node, state.bind_path);
            state.bind_confirm = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            state.bind_confirm = false;
            state.status = "binding cancelled";
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void draw_bind_form(UiState& state) {
    ImGui::SetNextItemWidth(60.0F);
    ImGui::InputText("Ch##eds", state.eds_channel, sizeof(state.eds_channel));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(60.0F);
    ImGui::InputText("Node##eds", state.eds_node, sizeof(state.eds_node));
    ImGui::SameLine();
    if (ImGui::Button("Bind EDS")) {
        std::uint16_t channel = 0U;
        std::uint8_t node = 0U;
        if (parse_bind_inputs(state, channel, node)) {
            if (state.registry->find(channel, node) != nullptr) {
                state.bind_channel = channel;
                state.bind_node = node;
                state.bind_path = state.eds_path;
                state.bind_confirm = true;
            } else {
                apply_binding(state, channel, node, state.eds_path);
            }
        }
    }
    ImGui::SetNextItemWidth(200.0F);
    ImGui::InputText("EDS path", state.eds_path, sizeof(state.eds_path));
    draw_bind_confirm(state);
}

void draw_minimap(UiState& state, CanView& view) {
    view.rebuild_minimap();
    const Minimap& map = view.minimap();
    if (map.visible == 0U) {
        ImGui::TextDisabled("no visible records");
        return;
    }
    const float width = std::max(120.0F, ImGui::GetContentRegionAvail().x);
    constexpr float height = 54.0F;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                        IM_COL32(24, 28, 32, 255));
    std::uint32_t peak = 1U;
    for (const std::uint32_t value : map.density) {
        peak = std::max(peak, value);
    }
    for (std::size_t index = 0U; index < Minimap::buckets; ++index) {
        if (map.density[index] == 0U) {
            continue;
        }
        const float x0 =
            origin.x + width * static_cast<float>(index) / static_cast<float>(Minimap::buckets);
        const float x1 = origin.x + width * static_cast<float>(index + 1U) /
                                        static_cast<float>(Minimap::buckets);
        const float bar =
            height * static_cast<float>(map.density[index]) / static_cast<float>(peak);
        draw->AddRectFilled(ImVec2(x0, origin.y + height - bar), ImVec2(x1, origin.y + height),
                            IM_COL32(90, 170, 230, 210));
    }
    const float viewport_start =
        width * static_cast<float>(view.scroll()) / static_cast<float>(map.visible);
    const float viewport_size =
        width * static_cast<float>(view.display_count()) / static_cast<float>(map.visible);
    draw->AddRect(
        ImVec2(origin.x + viewport_start, origin.y),
        ImVec2(origin.x + std::min(width, viewport_start + viewport_size), origin.y + height),
        IM_COL32(255, 200, 80, 230));
    ImGui::InvisibleButton("##minimap", ImVec2(width, height));
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0)) {
        const float ratio = std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0F, 1.0F);
        const std::size_t order = static_cast<std::size_t>(
            ratio * static_cast<float>(map.visible > 0U ? map.visible - 1U : 0U));
        view.set_scroll(order);
        view.set_auto_scroll(false);
        state.scroll_request = order;
    }
}

void draw_eds_and_minimap(UiState& state, const CanViewConfig& /*config*/) {
    if (state.registry != nullptr) {
        ImGui::SeparatorText("EDS bindings");
        if (ImGui::Button("Reload EDS")) {
            state.eds_diagnostics.clear();
            reload_eds(state);
        }
        for (const auto& diagnostic : state.eds_diagnostics) {
            ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "%s", diagnostic.c_str());
        }
        for (std::uint16_t slot = 0; slot < CanOpenRegistry::capacity; ++slot) {
            if (const NodeBinding* binding = state.registry->at(slot); binding != nullptr) {
                draw_binding_row(state, slot, *binding);
            }
        }
        draw_bind_form(state);
        if (state.reindexer != nullptr && state.reindexer->active()) {
            const auto progress = state.reindexer->progress();
            ImGui::Text("reindex %llu/%llu", static_cast<unsigned long long>(progress.scanned),
                        static_cast<unsigned long long>(progress.total));
        }
    }
    ImGui::SeparatorText("Minimap");
    if (CanView* view = state.model->focused(); view != nullptr) {
        draw_minimap(state, *view);
    }
}

std::optional<std::uint32_t> parse_hex_u32(const char* text) {
    if (text == nullptr || *text == '\0') {
        return std::nullopt;
    }
    std::string_view view{text};
    int base = 10;
    if (view.size() > 2U && view[0] == '0' && (view[1] == 'x' || view[1] == 'X')) {
        base = 16;
        view.remove_prefix(2U);
    }
    std::uint32_t value = 0;
    const auto result = std::from_chars(view.data(), view.data() + view.size(), value, base);
    if (result.ec != std::errc{} || result.ptr != view.data() + view.size()) {
        return std::nullopt;
    }
    return value;
}

void sync_filter_buffers(UiState& state, CanView& view) {
    if (state.filter_synced_id == view.id()) {
        return;
    }
    state.filter_synced_id = view.id();
    const auto& criteria = view.filter();
    std::snprintf(state.filter_text, sizeof(state.filter_text), "%s", criteria.text.c_str());
    std::snprintf(state.filter_id, sizeof(state.filter_id), "0x%x", criteria.id);
    std::snprintf(state.filter_mask, sizeof(state.filter_mask), "0x%x", criteria.id_mask);
    state.filter_errors = criteria.errors_only;
    state.filter_idle = criteria.show_bus_idle;
    state.filter_gaps = criteria.show_gaps;
    state.filter_origin_mask = criteria.origin_mask;
}

void apply_filter(UiState& state, CanView& view) {
    FilterCriteria& criteria = view.filter();
    criteria.set_text(state.filter_text);
    criteria.errors_only = state.filter_errors;
    criteria.show_bus_idle = state.filter_idle;
    criteria.show_gaps = state.filter_gaps;
    criteria.origin_mask = state.filter_origin_mask;
    if (const auto id = parse_hex_u32(state.filter_id); id.has_value()) {
        criteria.id = *id;
        criteria.id_filter_active = true;
    } else {
        criteria.id_filter_active = false;
    }
    if (const auto mask = parse_hex_u32(state.filter_mask); mask.has_value()) {
        criteria.id_mask = *mask;
    }
    view.begin_rebuild();
    state.status = "filter applied";
}

[[nodiscard]] CanRecordView overwrite_row_record(UiState& state, const OverwriteRow& row) {
    CanRecordView record{};
    record.seq = row.last_seq;
    record.message = &row.latest;
    record.meta = pack_frame_meta(CanRecordKind::Frame);
    if (state.router == nullptr || record.message->extended) {
        return record;
    }
    if (const auto route =
            state.router->lookup(record.message->channel_id, record.message->can_id, false);
        route.has_value()) {
        record.co_node_index = route->slot;
    }
    return record;
}

void apply_overwrite_find(UiState& state, CanView& view) {
    FilterCriteria matcher{};
    matcher.show_bus_idle = true;
    matcher.show_gaps = true;
    matcher.kind_mask = 0xFFU;
    matcher.origin_mask = 0xFFU;
    matcher.set_text(state.find_text);
    for (const auto& row : state.overwrite.rows()) {
        const CanRecordView record = overwrite_row_record(state, row);
        if (view.filter().matches(record) && matcher.matches(record)) {
            state.overwrite_matches.push_back(row.key);
        }
    }
    if (!state.overwrite_matches.empty()) {
        static_cast<void>(state.overwrite.toggle_key(state.overwrite_matches.front()));
    }
}

void apply_trace_find(UiState& state, CanView& view) {
    view.find().set_query(state.find_text);
    view.find().begin_rebuild(view.index());
    if (view.find().rebuilding()) {
        return;
    }
    if (const auto match = view.find().current(); match.has_value()) {
        view.select_only(*match);
    }
}

void apply_find(UiState& state, CanView& view) {
    state.overwrite_matches.clear();
    state.overwrite_cursor = 0U;
    if (view.table_mode() == TableMode::Overwrite) {
        apply_overwrite_find(state, view);
    } else {
        apply_trace_find(state, view);
    }
    state.status = "find applied";
}

void pump_find(CanView& view) {
    if (view.find().rebuilding()) {
        static_cast<void>(
            view.find().step_rebuild(view.source(), view.index(), view.labels(), 20'000U));
        if (!view.find().rebuilding()) {
            if (const auto match = view.find().current(); match.has_value()) {
                view.select_only(*match);
            }
        }
    }
}

void find_step(UiState& state, CanView& view, bool forward) {
    if (view.find().rebuilding()) {
        return;
    }
    if (view.table_mode() == TableMode::Overwrite) {
        if (state.overwrite_matches.empty()) {
            return;
        }
        state.overwrite_cursor =
            forward ? (state.overwrite_cursor + 1U) % state.overwrite_matches.size()
                    : (state.overwrite_cursor + state.overwrite_matches.size() - 1U) %
                          state.overwrite_matches.size();
        const OverwriteKey& key = state.overwrite_matches[state.overwrite_cursor];
        static_cast<void>(state.overwrite.toggle_key(key));
        return;
    }
    const auto match = forward ? view.find().next() : view.find().previous();
    if (match.has_value()) {
        view.select_only(*match);
    }
}

void draw_filter_controls(UiState& state, CanView& view) {
    ImGui::SeparatorText("Filter");
    ImGui::SetNextItemWidth(180.0F);
    ImGui::InputText("Text/hex", state.filter_text, sizeof(state.filter_text));
    ImGui::SameLine();
    if (ImGui::Button("Apply filter")) {
        apply_filter(state, view);
    }
    ImGui::SetNextItemWidth(90.0F);
    ImGui::InputText("ID", state.filter_id, sizeof(state.filter_id));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F);
    ImGui::InputText("Mask", state.filter_mask, sizeof(state.filter_mask));
    ImGui::Checkbox("Errors only", &state.filter_errors);
    ImGui::SameLine();
    ImGui::Checkbox("Bus idle", &state.filter_idle);
    ImGui::SameLine();
    ImGui::Checkbox("Gaps", &state.filter_gaps);
    bool external = (state.filter_origin_mask & 0x01U) != 0U;
    bool local = (state.filter_origin_mask & 0x02U) != 0U;
    bool unknown = (state.filter_origin_mask & 0x04U) != 0U;
    if (ImGui::Checkbox("External", &external)) {
        state.filter_origin_mask = static_cast<std::uint8_t>(
            external ? (state.filter_origin_mask | 0x01U) : (state.filter_origin_mask & ~0x01U));
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Local", &local)) {
        state.filter_origin_mask = static_cast<std::uint8_t>(
            local ? (state.filter_origin_mask | 0x02U) : (state.filter_origin_mask & ~0x02U));
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Unknown", &unknown)) {
        state.filter_origin_mask = static_cast<std::uint8_t>(
            unknown ? (state.filter_origin_mask | 0x04U) : (state.filter_origin_mask & ~0x04U));
    }
}

void draw_find_input(UiState& state, CanView& view) {
    ImGui::SetNextItemWidth(180.0F);
    if (state.focus_find) {
        ImGui::SetKeyboardFocusHere();
        state.focus_find = false;
    }
    if (ImGui::InputText("Query", state.find_text, sizeof(state.find_text)) &&
        ImGui::IsItemFocused()) {
        state.status = "query edited";
    }
    if (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter)) {
        apply_find(state, view);
    }
}

void draw_find_buttons(UiState& state, CanView& view) {
    ImGui::SameLine();
    if (ImGui::Button("Find")) {
        apply_find(state, view);
    }
    ImGui::SameLine();
    if (ImGui::Button("Next")) {
        find_step(state, view, true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Prev")) {
        find_step(state, view, false);
    }
}

void draw_cobid_conflicts(const UiState& state) {
    if (state.router == nullptr || state.router->conflicts().empty()) {
        return;
    }
    ImGui::SeparatorText("COB-ID conflicts");
    for (const auto& conflict : state.router->conflicts()) {
        ImGui::Text("ch%u 0x%x kept %u rejected %u", conflict.channel_id, conflict.can_id,
                    conflict.kept_slot, conflict.rejected_slot);
    }
}

void draw_find_controls(UiState& state, CanView& view) {
    ImGui::SeparatorText("Find");
    draw_find_input(state, view);
    draw_find_buttons(state, view);
    const std::size_t matches = view.table_mode() == TableMode::Overwrite
                                    ? state.overwrite_matches.size()
                                    : view.find().count();
    ImGui::TextDisabled("%zu matches", matches);
    ImGui::TextDisabled("%s", state.canopen_stats.to_string().c_str());
    draw_cobid_conflicts(state);
}

void draw_filter_find(UiState& state, CanView& view) {
    sync_filter_buffers(state, view);
    draw_filter_controls(state, view);
    draw_find_controls(state, view);
}

void draw_import_panel(UiState& state) {
    if (!state.show_import) {
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(420, 180), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Import session", &state.show_import)) {
        ImGui::SetNextItemWidth(320.0F);
        ImGui::InputText("Path", state.import_path, sizeof(state.import_path));
        if (state.import_running) {
            ImGui::TextDisabled("importing...");
            ImGui::SameLine();
            if (ImGui::Button("Cancel import")) {
                state.import_cancel.store(true, std::memory_order_relaxed);
            }
        } else {
            const bool enabled = state.import_path[0] != '\0';
            if (!enabled) {
                ImGui::BeginDisabled();
            }
            if (ImGui::Button("Import")) {
                start_import(state);
            }
            if (!enabled) {
                ImGui::EndDisabled();
            }
        }
        if (state.shared_time_warning) {
            ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F),
                               "warning: channel hardware clocks diverge");
        }
        if (!state.import_banner.empty()) {
            if (state.import_banner_warning) {
                ImGui::TextColored(ImVec4(1.0F, 0.7F, 0.2F, 1.0F), "%s",
                                   state.import_banner.c_str());
            } else {
                ImGui::TextDisabled("%s", state.import_banner.c_str());
            }
        }
    }
    ImGui::End();
}

void draw_channels(UiState& state, const CanViewConfig& config) {
    const std::string title(pane_label("draw_channels"));
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return;
    }
    draw_channel_rows(state, config);
    draw_capture_controls(state);
    draw_import_panel(state);
    draw_configure_panel(state, config);
    if (CanView* view = state.model->focused(); view != nullptr) {
        draw_filter_find(state, *view);
        int colour_mode = static_cast<int>(state.decoder != nullptr ? state.decoder->colour_mode()
                                                                    : NodeColourMode::Node);
        if (ImGui::Combo("Node colour", &colour_mode, "Node\0Criticality\0") &&
            state.decoder != nullptr) {
            state.decoder->set_colour_mode(static_cast<NodeColourMode>(colour_mode));
        }
    }
    draw_eds_and_minimap(state, config);
    ImGui::End();
}

} // namespace nexigen::canview
