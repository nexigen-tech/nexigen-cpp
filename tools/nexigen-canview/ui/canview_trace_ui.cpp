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

const NodeBinding* binding_for(UiState& state, const nexigen::wire::can::CanMessage& message) {
    if (state.router == nullptr || state.registry == nullptr || message.extended) {
        return nullptr;
    }
    const auto route = state.router->lookup(message.channel_id, message.can_id, false);
    if (!route.has_value() || route->slot >= CanOpenRegistry::capacity) {
        return nullptr;
    }
    return state.registry->at(route->slot);
}

std::string node_service_text(UiState& state, const nexigen::wire::can::CanMessage& message) {
    if (state.router == nullptr || message.extended) {
        return "-";
    }
    const auto route = state.router->lookup(message.channel_id, message.can_id, false);
    if (!route.has_value()) {
        return "-";
    }
    return std::format("{} {}", route->node_id, to_string(route->service));
}

std::uint32_t row_colour(UiState& state, const nexigen::wire::can::CanMessage& message) {
    const NodeBinding* binding = binding_for(state, message);
    if (state.decoder != nullptr && state.decoder->colour_mode() == NodeColourMode::Criticality &&
        (message.kind == nexigen::wire::can::CanMessageKind::Error ||
         message.kind == nexigen::wire::can::CanMessageKind::Overload)) {
        return 0xFFE53935U;
    }
    return binding != nullptr ? binding->colour : 0xFFFFFFFFU;
}

// Pass a copied width only together with an explicit column sizing policy.
// ImGui asserts when a table keeps its default sizing policy and a width is
// supplied, which is exactly what the Overwrite table used to do.
void setup_table_column(const char* label, float width) {
    const ImGuiTableColumnFlags flags =
        width > 0.0F ? ImGuiTableColumnFlags_WidthFixed : ImGuiTableColumnFlags_None;
    ImGui::TableSetupColumn(label, flags, width);
}

void setup_trace_columns(bool show_hw, bool show_utc, std::span<const float> widths) {
    std::size_t index = 0U;
    const auto add = [&](const char* label) {
        const float width = index < widths.size() ? widths[index] : 0.0F;
        setup_table_column(label, width);
        ++index;
    };
    add(" ");
    add("#");
    if (show_hw) {
        add("HW time");
    }
    if (show_utc) {
        add("UTC (est.)");
    }
    add("Delta");
    add("Ch");
    add("Node/Service");
    add("ID");
    add("Kind");
    add("Flags");
    add("Len");
    add("Data");
}

void setup_overwrite_columns(std::span<const float> widths) {
    static constexpr std::array<const char*, 10> labels{
        "Ch", "ID", "Count", "Msg/s", "dt cur", "dt min", "dt max", "dt avg", "Jitter", "Data"};
    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float width = index < widths.size() ? widths[index] : 0.0F;
        setup_table_column(labels[index], width);
    }
}

[[nodiscard]] std::span<const float> take_table_layout(CanView& view, TableMode mode) {
    return view.consume_table_layout_request() ? view.table_widths(mode) : std::span<const float>{};
}

[[nodiscard]] ImGuiTableFlags table_flags(const CanView& view, ImGuiTableFlags base) {
    return view.table_layout_copied() ? (base | ImGuiTableFlags_NoSavedSettings) : base;
}

void capture_table_widths(CanView& view, TableMode mode) {
    ImGuiTable* table = ImGui::GetCurrentTable();
    if (table == nullptr || table->ColumnsCount <= 0) {
        return;
    }
    std::array<float, CanView::max_table_columns> widths{};
    const std::size_t count =
        std::min<std::size_t>(static_cast<std::size_t>(table->ColumnsCount), widths.size());
    for (std::size_t index = 0; index < count; ++index) {
        const float width = table->Columns[static_cast<int>(index)].WidthGiven;
        widths[index] = width > 0.0F ? width : 0.0F;
    }
    view.set_table_widths(mode, std::span<const float>{widths.data(), count});
}

void session_start_range(const UiState& state, std::uint64_t& minimum, std::uint64_t& maximum,
                         std::size_t& count) {
    for (std::size_t channel = 0; channel < TimeContext::channels; ++channel) {
        if (!state.time.session_started[channel]) {
            continue;
        }
        const std::uint64_t start = state.time.session_start[channel];
        if (count == 0U || start < minimum) {
            minimum = start;
        }
        if (count == 0U || start > maximum) {
            maximum = start;
        }
        ++count;
    }
}

bool shared_timebase_diverges(std::uint64_t minimum, std::uint64_t maximum, std::size_t count) {
    return count > 1U && maximum > minimum && maximum - minimum > 1'000'000'000ULL;
}

void check_shared_timebase(UiState& state) {
    if (!state.time.assume_shared_timebase || state.shared_time_warning) {
        return;
    }
    std::uint64_t minimum = 0U;
    std::uint64_t maximum = 0U;
    std::size_t count = 0U;
    session_start_range(state, minimum, maximum, count);
    if (shared_timebase_diverges(minimum, maximum, count)) {
        state.shared_time_warning = true;
        state.status = "warning: channel hardware clocks diverge";
    }
}

std::string gap_text(const CanRecordView& record) {
    if (record.is_frame()) {
        return std::string(to_string(record.kind()));
    }
    return std::format("{} {} #{}", to_string(record.kind()),
                       to_string(meta_gap_reason(record.meta)), record.gap_count());
}

void draw_hw_time_cell(UiState& state, CanView& view, const CanRecordView& record, int& column) {
    ImGui::TableSetColumnIndex(column++);
    const auto cell = TimePresenter::hardware(record, view.timestamp_mode(), view, state.time);
    ImGui::TextUnformatted(cell.text.data());
    if (!cell.available && ImGui::IsItemHovered() && cell.reason[0] != '\0') {
        ImGui::SetTooltip("%s", cell.reason.data());
    }
}

void draw_utc_time_cell(UiState& state, const CanRecordView& record, int& column) {
    ImGui::TableSetColumnIndex(column++);
    const auto cell = TimePresenter::utc(record, state.time);
    ImGui::TextUnformatted(cell.text.data());
    if (!ImGui::IsItemHovered()) {
        return;
    }
    const auto anchor = TimePresenter::anchor(record, state.time);
    if (!anchor.has_value()) {
        ImGui::SetTooltip("%s", cell.reason.data());
        return;
    }
    const std::uint64_t age = record.message->hardware_timestamp_ns > anchor->valid_from_hw_ns
                                  ? record.message->hardware_timestamp_ns - anchor->valid_from_hw_ns
                                  : 0U;
    ImGui::SetTooltip(
        "source=%s offset=%lld ns drift=%d ppb age=%llu ns epoch=%u",
        core::enum_name(static_cast<nexigen::wire::can::CanTimestampSource>(anchor->source)).data(),
        static_cast<long long>(anchor->utc_offset_ns), static_cast<int>(anchor->drift_ppb),
        static_cast<unsigned long long>(age), static_cast<unsigned>(anchor->epoch));
}

void draw_delta_cell(UiState& state, CanView& view, const CanRecordView& record,
                     const CanRecordView* previous, int& column) {
    ImGui::TableSetColumnIndex(column++);
    const auto delta = TimePresenter::delta(record, previous, view.delta_mode(), view, state.time);
    const bool anomalous =
        delta.available && TimePresenter::is_anomalous(delta.value, view.anomaly_threshold_ns());
    ImGui::TextColored(anomalous ? ImVec4(1.0F, 0.65F, 0.2F, 1.0F)
                                 : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                       "%s", delta.text.data());
    if (!delta.available && ImGui::IsItemHovered() && delta.reason[0] != '\0') {
        ImGui::SetTooltip("%s", delta.reason.data());
    }
}

void draw_trace_data_cell(UiState& state, const CanRecordView& record, int column) {
    ImGui::TableSetColumnIndex(column);
    const auto& message = *record.message;
    const ImU32 colour = row_colour(state, message);
    if (record.is_frame()) {
        ImGui::TextColored(ImColor(colour).Value, "%s", payload_to_grouped_hex(message).c_str());
    } else {
        ImGui::TextColored(ImColor(colour).Value, "reason=%s count=%llu exact=%s",
                           to_string(meta_gap_reason(record.meta)).data(),
                           static_cast<unsigned long long>(record.gap_count()),
                           meta_count_exact(record.meta) ? "yes" : "at least");
    }
}

void select_trace_range(CanView& view, std::uint64_t first, std::uint64_t last) {
    std::size_t first_order = view.display_count();
    std::size_t last_order = view.display_count();
    for (std::size_t order = 0; order < view.display_count(); ++order) {
        const std::uint64_t seq = view.display_at(order);
        if (seq == first) {
            first_order = order;
        }
        if (seq == last) {
            last_order = order;
        }
    }
    if (first_order == view.display_count() || last_order == view.display_count()) {
        return;
    }
    view.clear_selection();
    const std::size_t begin = std::min(first_order, last_order);
    const std::size_t end = std::max(first_order, last_order);
    for (std::size_t order = begin; order <= end; ++order) {
        const std::uint64_t seq = view.display_at(order);
        if (seq != 0U) {
            view.toggle_selection(seq);
        }
    }
}

void handle_trace_click(CanView& view, std::uint64_t seq) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeyCtrl) {
        view.toggle_selection(seq);
        return;
    }
    if (io.KeyShift) {
        if (const auto anchor = view.last_selected(); anchor.has_value()) {
            select_trace_range(view, *anchor, seq);
            return;
        }
    }
    view.select_only(seq);
}

std::string trace_record_text(const UiState& state, const CanRecordView& record) {
    const auto& message = *record.message;
    std::string text = std::format(
        "seq={} kind={} ch={}({}) id=0x{:x} dlc={} hw_ts={}", record.seq, to_string(record.kind()),
        message.channel_id, channel_name(state.channels, message.channel_id), message.can_id,
        static_cast<unsigned>(message.dlc), message.hardware_timestamp_ns);
    if (!record.is_frame()) {
        text += std::format(" reason={} count={} exact={}", to_string(meta_gap_reason(record.meta)),
                            record.gap_count(), meta_count_exact(record.meta) ? "yes" : "at least");
    } else {
        text += " data=" + payload_to_hex(message);
    }
    return text;
}

void draw_trace_tooltip(UiState& state, const CanRecordView& record) {
    state.hovered_seq = record.seq;
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 48.0F);
    const std::string text = trace_record_text(state, record);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    ImGui::TextDisabled("Ctrl+C copies this record; right-click for more");
    ImGui::EndTooltip();
}

void draw_trace_context_menu(UiState& state, CanView& view, const CanRecordView& record) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        view.select_only(record.seq);
    }
    if (!ImGui::BeginPopupContextItem("trace-row-menu")) {
        return;
    }
    if (ImGui::MenuItem("Copy message")) {
        if (record.is_frame()) {
            const std::string payload = payload_to_hex(*record.message);
            ImGui::SetClipboardText(payload.c_str());
            state.status = "message copied";
        } else {
            const std::string text = trace_record_text(state, record);
            ImGui::SetClipboardText(text.c_str());
            state.status = "gap copied";
        }
    }
    if (ImGui::MenuItem("Copy full record")) {
        const std::string text = trace_record_text(state, record);
        ImGui::SetClipboardText(text.c_str());
        state.status = "record copied";
    }
    ImGui::EndPopup();
}

void draw_trace_row(UiState& state, CanView& view, const CanViewConfig& /*config*/,
                    const CanRecordView& record, const CanRecordView* previous, bool show_hw,
                    bool show_utc) {
    const auto& message = *record.message;
    ImGui::PushID(static_cast<int>(record.seq));
    if (view.find().contains(record.seq)) {
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(90, 80, 20, 180));
    }
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const char* bookmark = view.is_bookmarked(record.seq) ? "*" : " ";
    if (ImGui::Selectable(bookmark, view.is_selected(record.seq),
                          ImGuiSelectableFlags_SpanAllColumns)) {
        handle_trace_click(view, record.seq);
    }
    const bool row_hovered = ImGui::IsItemHovered();
    draw_trace_context_menu(state, view, record);
    ImGui::TableSetColumnIndex(1);
    ImGui::Text("%llu", static_cast<unsigned long long>(record.seq));
    int column = 2;
    if (show_hw) {
        draw_hw_time_cell(state, view, record, column);
    }
    if (show_utc) {
        draw_utc_time_cell(state, record, column);
    }
    draw_delta_cell(state, view, record, previous, column);
    ImGui::TableSetColumnIndex(column++);
    ImGui::Text("%u", message.channel_id);
    ImGui::TableSetColumnIndex(column++);
    ImGui::TextUnformatted(node_service_text(state, message).c_str());
    ImGui::TableSetColumnIndex(column++);
    ImGui::Text("0x%x", message.can_id);
    ImGui::TableSetColumnIndex(column++);
    ImGui::TextUnformatted(gap_text(record).c_str());
    ImGui::TableSetColumnIndex(column++);
    ImGui::TextUnformatted(flags_text(record.meta).c_str());
    ImGui::TableSetColumnIndex(column++);
    ImGui::Text("%u", static_cast<unsigned>(message.dlc));
    draw_trace_data_cell(state, record, column);
    if (row_hovered) {
        draw_trace_tooltip(state, record);
    }
    ImGui::PopID();
}

void export_trace_selection(UiState& state, const CanView& view);

void request_scroll(UiState& state, CanView& view, std::size_t order) {
    const std::size_t count = view.display_count();
    const std::size_t clamped = count == 0U ? 0U : std::min(order, count - 1U);
    view.set_scroll(clamped);
    view.set_auto_scroll(false);
    state.scroll_request = clamped;
}

void draw_scroll_controls(UiState& state, CanView& view) {
    const std::size_t count = view.display_count();
    if (ImGui::Button("First")) {
        request_scroll(state, view, 0U);
    }
    ImGui::SameLine();
    if (ImGui::Button("PgUp")) {
        const std::size_t step = count > 10U ? count / 10U : 1U;
        request_scroll(state, view, view.scroll() > step ? view.scroll() - step : 0U);
    }
    ImGui::SameLine();
    if (ImGui::Button("PgDn")) {
        const std::size_t step = count > 10U ? count / 10U : 1U;
        request_scroll(state, view, view.scroll() + step);
    }
    ImGui::SameLine();
    if (ImGui::Button("Last")) {
        request_scroll(state, view, count == 0U ? 0U : count - 1U);
        view.set_auto_scroll(true);
    }
}

void draw_view_state_controls(UiState& state, CanView& view) {
    if (ImGui::Button(view.paused() ? "Resume" : "Pause")) {
        view.set_paused(!view.paused());
        state.status = view.paused() ? "view paused" : "view resumed";
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", view.paused() ? "PAUSED" : "LIVE");
    ImGui::SameLine();
    draw_scroll_controls(state, view);
}

void draw_table_mode_controls(CanView& view) {
    ImGui::SameLine();
    if (ImGui::Button("Trace")) {
        view.set_table_mode(TableMode::Trace);
    }
    ImGui::SameLine();
    if (ImGui::Button("Overwrite")) {
        view.set_table_mode(TableMode::Overwrite);
    }
}

void draw_time_display_controls(CanView& view) {
    ImGui::SameLine();
    bool auto_scroll = view.auto_scroll();
    if (ImGui::Checkbox("Auto-scroll", &auto_scroll)) {
        view.set_auto_scroll(auto_scroll);
    }
    ImGui::SameLine();
    int timestamp = static_cast<int>(view.timestamp_mode());
    if (ImGui::Combo("Timestamp", &timestamp, "Driver\0Since start\0T0\0")) {
        view.set_timestamp_mode(static_cast<TimestampMode>(timestamp));
    }
    ImGui::SameLine();
    int columns = static_cast<int>(view.time_columns());
    if (ImGui::Combo("Time", &columns, "HW\0UTC\0Both\0")) {
        view.set_time_columns(static_cast<TimeColumnMode>(columns));
    }
    ImGui::SameLine();
    int delta = static_cast<int>(view.delta_mode());
    if (ImGui::Combo("Delta", &delta, "Previous\0Per ID\0T0\0")) {
        view.set_delta_mode(static_cast<DeltaMode>(delta));
    }
}

void draw_trace_export_controls(UiState& state, CanView& view) {
    if (view.table_mode() != TableMode::Trace) {
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Save selected")) {
        export_trace_selection(state, view);
    }
}

bool draw_trace_controls(UiState& state, CanView& view) {
    draw_view_state_controls(state, view);
    draw_table_mode_controls(view);
    draw_time_display_controls(view);
    draw_trace_export_controls(state, view);
    return view.table_mode() == TableMode::Overwrite;
}

bool begin_trace_table(UiState& state, CanView& view, bool show_hw, bool show_utc) {
    ImGuiTableFlags flags = table_flags(
        view, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                  ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit);
    const int column_count = 10 + (show_hw ? 1 : 0) + (show_utc ? 1 : 0);
    ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, ImVec4(0.24F, 0.27F, 0.32F, 1.0F));
    ImGui::PushStyleColor(ImGuiCol_TableBorderLight, ImVec4(0.16F, 0.18F, 0.22F, 1.0F));
    if (!ImGui::BeginTable("trace", column_count, flags)) {
        ImGui::PopStyleColor(2);
        return false;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    const std::span<const float> widths = take_table_layout(view, TableMode::Trace);
    setup_trace_columns(show_hw, show_utc, widths);
    ImGui::TableHeadersRow();
    if (state.scroll_request.has_value()) {
        const float row_height = ImGui::GetTextLineHeightWithSpacing();
        ImGui::SetScrollY(static_cast<float>(*state.scroll_request) * row_height);
        state.scroll_request.reset();
    }
    return true;
}

void draw_trace_rows(UiState& state, CanView& view, const CanViewConfig& config, bool show_hw,
                     bool show_utc) {
    std::optional<CanRecordView> previous{};
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(view.display_count()), ImGui::GetTextLineHeightWithSpacing());
    while (clipper.Step()) {
        for (int row_index = clipper.DisplayStart; row_index < clipper.DisplayEnd; ++row_index) {
            const std::uint64_t seq = view.display_at(static_cast<std::size_t>(row_index));
            const auto record = view.source().find(seq);
            if (!record.has_value() || record->message == nullptr) {
                // Keep the clipper's row count aligned: every clipped index
                // must submit exactly one TableNextRow().
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("evicted %llu", static_cast<unsigned long long>(seq));
                continue;
            }
            draw_trace_row(state, view, config, *record,
                           previous.has_value() ? &*previous : nullptr, show_hw, show_utc);
            if (record->is_frame()) {
                previous = *record;
            }
        }
    }
}

void draw_trace(UiState& state, CanView& view, const CanViewConfig& config) {
    if (draw_trace_controls(state, view)) {
        return;
    }
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
        ImGui::GetIO().MouseWheel != 0.0F) {
        view.set_auto_scroll(false);
    }
    const bool show_hw = view.time_columns() != TimeColumnMode::UtcOnly;
    const bool show_utc = view.time_columns() != TimeColumnMode::HwOnly;
    if (!begin_trace_table(state, view, show_hw, show_utc)) {
        return;
    }
    draw_trace_rows(state, view, config, show_hw, show_utc);
    if (view.auto_scroll()) {
        ImGui::SetScrollY(ImGui::GetScrollMaxY());
    }
    capture_table_widths(view, TableMode::Trace);
    ImGui::EndTable();
    ImGui::PopStyleColor(2);
}

bool overwrite_row_visible(const UiState& state, const CanView& view, const OverwriteRow& row) {
    CanRecordView record{};
    record.seq = row.last_seq;
    record.message = &row.latest;
    record.meta = pack_frame_meta(CanRecordKind::Frame);
    if (state.router != nullptr && !row.latest.extended) {
        if (const auto route =
                state.router->lookup(row.latest.channel_id, row.latest.can_id, false);
            route.has_value()) {
            record.co_node_index = route->slot;
        }
    }
    return view.filter().matches(record);
}

void select_overwrite_range(UiState& state, const std::vector<const OverwriteRow*>& visible,
                            const OverwriteKey& key) {
    if (!state.overwrite_anchor.has_value()) {
        static_cast<void>(state.overwrite.toggle_key(key));
        state.overwrite_anchor = key;
        return;
    }
    std::size_t first = visible.size();
    std::size_t last = visible.size();
    for (std::size_t index = 0; index < visible.size(); ++index) {
        if (visible[index]->key == *state.overwrite_anchor) {
            first = index;
        }
        if (visible[index]->key == key) {
            last = index;
        }
    }
    if (first == visible.size() || last == visible.size()) {
        static_cast<void>(state.overwrite.toggle_key(key));
        state.overwrite_anchor = key;
        return;
    }
    state.overwrite.clear_selection();
    const std::size_t begin = std::min(first, last);
    const std::size_t end = std::max(first, last);
    for (std::size_t index = begin; index <= end; ++index) {
        state.overwrite.select_key(visible[index]->key);
    }
    state.overwrite_anchor = key;
}

void draw_overwrite_payload(const OverwriteRow& row, std::uint64_t now_ns) {
    for (std::size_t byte = 0U; byte < row.latest.dlc && byte < 64U; ++byte) {
        if (byte > 0U) {
            const float gap = ImGui::GetFontSize() * ((byte % 4U == 0U) ? 0.55F : 0.28F);
            ImGui::SameLine(0.0F, gap);
        }
        const bool fading = row.byte_fading(byte, now_ns, 1'500'000'000ULL);
        ImGui::TextColored(fading ? ImVec4(0.4F, 1.0F, 0.6F, 1.0F)
                                  : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                           "%02x", static_cast<unsigned>(row.latest.data[byte]));
    }
}

void draw_overwrite_controls(UiState& state, CanView& view) {
    if (ImGui::Button("Save selected")) {
        export_selected_keys(state, false);
    }
    ImGui::SameLine();
    if (ImGui::Button("All frames")) {
        export_selected_keys(state, true);
    }
    if (state.overwrite.gap_pending()) {
        ImGui::SameLine();
        if (ImGui::Button("Next gap")) {
            static_cast<void>(state.overwrite.consume_gap());
            view.set_table_mode(TableMode::Trace);
        }
    }
}

[[nodiscard]] std::vector<const OverwriteRow*> collect_visible_overwrite_rows(const UiState& state,
                                                                              const CanView& view) {
    std::vector<const OverwriteRow*> visible;
    visible.reserve(state.overwrite.rows().size());
    for (const auto& row : state.overwrite.rows()) {
        if (overwrite_row_visible(state, view, row)) {
            visible.push_back(&row);
        }
    }
    return visible;
}

void draw_overwrite_row(UiState& state, CanView& view, const OverwriteRow& row,
                        const std::vector<const OverwriteRow*>& visible, std::uint64_t now_ns) {
    ImGui::PushID(static_cast<int>(row.key.channel_id));
    ImGui::PushID(static_cast<int>(row.key.can_id));
    ImGui::PushID(row.key.extended ? 1 : 0);
    ImGui::PushID(static_cast<int>(row.key.kind));
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    const bool selected = state.overwrite.is_key_selected(row.key);
    if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_SpanAllColumns)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.KeyShift) {
            select_overwrite_range(state, visible, row.key);
        } else if (io.KeyCtrl) {
            static_cast<void>(state.overwrite.toggle_key(row.key));
            state.overwrite_anchor = row.key;
        } else {
            state.overwrite.clear_selection();
            state.overwrite.select_key(row.key);
            state.overwrite_anchor = row.key;
        }
        view.select_only(row.last_seq);
    }
    ImGui::SameLine();
    ImGui::Text("%u", row.key.channel_id);
    ImGui::TableSetColumnIndex(1);
    ImGui::Text("0x%x", row.key.can_id);
    ImGui::TableSetColumnIndex(2);
    ImGui::Text("%llu", static_cast<unsigned long long>(row.count));
    const auto stats = row.stats(now_ns);
    ImGui::TableSetColumnIndex(3);
    ImGui::Text("%llu", static_cast<unsigned long long>(stats.msg_per_s));
    ImGui::TableSetColumnIndex(4);
    ImGui::Text("%lld", static_cast<long long>(stats.delta_cur));
    ImGui::TableSetColumnIndex(5);
    ImGui::Text("%lld", static_cast<long long>(stats.delta_min));
    ImGui::TableSetColumnIndex(6);
    ImGui::Text("%lld", static_cast<long long>(stats.delta_max));
    ImGui::TableSetColumnIndex(7);
    ImGui::Text("%lld", static_cast<long long>(stats.delta_avg));
    ImGui::TableSetColumnIndex(8);
    ImGui::Text("%lld", static_cast<long long>(stats.jitter));
    ImGui::TableSetColumnIndex(9);
    draw_overwrite_payload(row, now_ns);
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
}

void draw_overwrite(UiState& state, CanView& view) {
    draw_overwrite_controls(state, view);
    const std::vector<const OverwriteRow*> visible = collect_visible_overwrite_rows(state, view);
    const std::uint64_t now_ns = monotonic_ns();
    ImGuiTableFlags flags =
        table_flags(view, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable);
    if (!ImGui::BeginTable("overwrite", 10, flags)) {
        return;
    }
    const std::span<const float> widths = take_table_layout(view, TableMode::Overwrite);
    setup_overwrite_columns(widths);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (const OverwriteRow* entry : visible) {
        draw_overwrite_row(state, view, *entry, visible, now_ns);
    }
    capture_table_widths(view, TableMode::Overwrite);
    ImGui::EndTable();
}

} // namespace nexigen::canview
