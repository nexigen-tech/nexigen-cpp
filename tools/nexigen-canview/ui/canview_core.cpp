/// @file canview_core.cpp
/// @brief Private canview UI core: clock/signal helpers, ingest/mock, state
///        initialization, offline/capture startup and scripted model runners.
#include "canview_ui_state.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nexigen/chrono/time_base_clock.hpp>

#include "record_meta.hpp"
#include "session_import.hpp"
#include "session_replay.hpp"
#include "validate_for_view.hpp"

namespace nexigen::canview {

std::atomic<bool> g_stop{false};

void on_signal(int) {
    g_stop.store(true, std::memory_order_relaxed);
}

std::uint64_t process_cpu_ns() {
    timespec value{};
    if (::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &value) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(value.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(value.tv_nsec);
}

std::uint64_t monotonic_ns() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

const char* channel_name(const std::vector<CanViewChannel>& channels, std::uint16_t channel_id) {
    for (const auto& channel : channels) {
        if (channel.channel_id == channel_id) {
            return channel.name.c_str();
        }
    }
    return "?";
}

void check_shared_timebase(UiState& state);

void push_marker(UiState& state, const CanIngressRecord& ingress) {
    const std::uint8_t meta =
        pack_gap_meta(ingress.kind, ingress.gap_reason(), ingress.gap_count_exact());
    const std::uint64_t seq =
        state.ring->push(ingress.msg, static_cast<std::int64_t>(ingress.lost_before),
                         CanRecordView::no_node, meta, ingress.time_epoch, ingress.co_map_epoch);
    state.model->ingest(seq);
}

void push_overflow(UiState& state, std::uint64_t count) {
    if (count == 0U) {
        return;
    }
    CanIngressRecord marker{};
    marker.kind = CanRecordKind::IngressOverflow;
    marker.lost_before = count;
    marker.flags = CanIngressRecord::pack_gap_flags(GapReason::IngressOverflow, false);
    marker.msg.hardware_timestamp_ns = monotonic_ns();
    push_marker(state, marker);
}

std::string flags_text(std::uint8_t meta) {
    std::string out;
    if (has_flag(meta, RecordFlags::InvalidStruct)) {
        out += "invalid ";
    }
    if (has_flag(meta, RecordFlags::TimestampInvalid)) {
        out += "no-ts ";
    }
    if (has_flag(meta, RecordFlags::DuplicateReorder)) {
        out += "dup ";
    }
    if (has_flag(meta, RecordFlags::SequenceReset)) {
        out += "reset ";
    }
    return out.empty() ? "-" : out;
}

struct CanopenIngest {
    canopen::MonitorFrameResult result{};
    std::uint16_t node_index{CanRecordView::no_node};
};

CanopenIngest ingest_canopen(UiState& state, const nexigen::wire::can::CanMessage& message,
                             std::uint64_t now_ns) {
    CanopenIngest out{};
    if (state.decoder != nullptr) {
        out.result = state.decoder->feed_frame(message, now_ns);
    }
    if (out.result.routed) {
        out.node_index = out.result.slot;
        state.canopen_stats.record_frame();
        if (out.result.config_changed) {
            state.canopen_stats.record_config_change();
        }
        if (out.result.completed_write.has_value()) {
            state.canopen_stats.record_completed_write();
        }
        return out;
    }
    if (state.router != nullptr && !message.extended) {
        if (const auto route = state.router->lookup(message.channel_id, message.can_id, false);
            route.has_value()) {
            out.node_index = route->slot;
        }
    }
    return out;
}

void append_canopen_summary(UiState& state, std::uint64_t seq,
                            const canopen::MonitorFrameResult& result) {
    if (!result.completed_write.has_value() || state.summary == nullptr) {
        return;
    }
    CoSummaryEntry entry{};
    entry.index = result.completed_write->index;
    entry.subindex = result.completed_write->subindex;
    entry.kind = CoSummaryEntry::completed_write;
    entry.size = result.completed_write->size;
    state.summary->append(seq, entry);
}

void ingest_frame(UiState& state, const CanIngressRecord& record, std::uint64_t now_ns) {
    const ViewValidation validation = validate_for_view(record.msg);
    auto flags = static_cast<RecordFlags>(record.flags);
    if (!validation.valid) {
        flags = flags | RecordFlags::InvalidStruct;
        ++state.rejected;
    }
    if (!validation.timestamp_usable) {
        flags = flags | RecordFlags::TimestampInvalid;
    }
    const std::uint8_t meta = record.kind == CanRecordKind::BusIdleHeartbeat
                                  ? pack_frame_meta(CanRecordKind::BusIdleHeartbeat, flags)
                                  : pack_frame_meta(CanRecordKind::Frame, flags);
    const CanopenIngest canopen_ingest = ingest_canopen(state, record.msg, now_ns);
    const std::uint8_t map_epoch =
        canopen_ingest.result.routed ? canopen_ingest.result.epoch : record.co_map_epoch;
    const std::uint64_t seq = state.ring->push(record.msg, 0, canopen_ingest.node_index, meta,
                                               record.time_epoch, map_epoch);
    append_canopen_summary(state, seq, canopen_ingest.result);
    if (const auto view = state.ring->find(seq); view.has_value()) {
        state.time.observe(*view);
        state.model->ingest(seq);
        if (view->is_frame()) {
            static_cast<void>(state.overwrite.update(*view, now_ns));
        }
        check_shared_timebase(state);
    }
}

void ingest_ingress(UiState& state, std::uint64_t now_ns) {
    if (state.capture == nullptr) {
        return;
    }
    AnchorEvent anchor{};
    while (state.capture->anchors().try_pop(anchor)) {
        state.time.anchors.upsert(anchor);
    }
    StatusEvent status{};
    while (state.capture->statuses().try_pop(status)) {
        state.live_status[status.channel_id % state.live_status.size()] =
            UiState::LiveStatus{true, status.status};
    }
    CanIngressRecord record{};
    while (state.capture->ingress().try_pop(record)) {
        if (record.kind == CanRecordKind::TransportGap ||
            record.kind == CanRecordKind::IngressOverflow ||
            record.kind == CanRecordKind::DriverDrop) {
            push_marker(state, record);
            continue;
        }
        if (record.lost_before > 0U) {
            CanIngressRecord gap = record;
            gap.kind = CanRecordKind::TransportGap;
            gap.flags = CanIngressRecord::pack_gap_flags(GapReason::HardwareSequence, true);
            gap.lost_before = record.lost_before;
            push_marker(state, gap);
        }
        ingest_frame(state, record, now_ns);
    }
    push_overflow(state, state.capture->take_pending_overflow());
    if (state.decoder != nullptr) {
        state.decoder->expire(now_ns);
    }
}

void generate_mock(UiState& state, const CanViewConfig& /*config*/, std::uint64_t count) {
    for (std::uint64_t index = 0U; index < count; ++index) {
        nexigen::wire::can::CanMessage message{};
        message.channel_id = state.channels.empty()
                                 ? static_cast<std::uint16_t>(1U + index % 2U)
                                 : state.channels[index % state.channels.size()].channel_id;
        message.can_id = static_cast<std::uint32_t>(0x100U + index % 8U);
        message.dlc = 8U;
        message.hardware_timestamp_ns = 1'000'000'000ULL + index * 1'000'000ULL;
        message.hardware_sequence = index;
        message.frame_flags.bits = nexigen::wire::can::CanFrameFlags::has_hardware_timestamp |
                                   nexigen::wire::can::CanFrameFlags::has_hardware_sequence;
        for (std::size_t byte = 0U; byte < message.data.size(); ++byte) {
            message.data[byte] = static_cast<std::uint8_t>((index + byte) & 0xFFU);
        }
        const std::uint8_t meta = pack_frame_meta(CanRecordKind::Frame);
        const std::uint64_t seq = state.ring->push(message, static_cast<std::int64_t>(index),
                                                   CanRecordView::no_node, meta, 0U, 0U);
        if (const auto view = state.ring->find(seq); view.has_value()) {
            state.time.observe(*view);
            state.model->ingest(seq);
            static_cast<void>(state.overwrite.update(*view, monotonic_ns()));
            check_shared_timebase(state);
        }
    }
}

void initialize_views(UiState& state, const CanViewConfig& config) {
    const std::uint32_t count = config.view_count == 0U ? 1U : config.view_count;
    for (std::uint32_t index = 0U; index < count; ++index) {
        const auto id = state.model->create_view(
            ViewKind::All, 0U, 0U, index == 0U ? "All channels" : "All " + std::to_string(index),
            config.defaults);
        if (id.has_value()) {
            if (CanView* view = state.model->view(*id); view != nullptr) {
                view->filter() = config.filter;
                view->begin_rebuild();
            }
        }
    }
    if (const auto& views = state.model->views(); !views.empty()) {
        state.model->focus(views.front()->id());
    }
    state.model->rebuild_all();
}

std::optional<std::uint16_t> resolve_binding(std::uint16_t channel_id, std::uint8_t node_id,
                                             void* context) {
    auto* registry = static_cast<CanOpenRegistry*>(context);
    if (registry == nullptr) {
        return std::nullopt;
    }
    const NodeBinding* binding = registry->find(channel_id, node_id);
    return binding != nullptr ? std::optional<std::uint16_t>(binding->registry_slot) : std::nullopt;
}

void refresh_registry_views(UiState& state) {
    if (state.model == nullptr || state.registry == nullptr) {
        return;
    }
    state.model->set_node_resolver(&resolve_binding, state.registry.get());
    state.model->refresh_node_views();
}

void initialize_canopen(UiState& state, const CanViewConfig& config) {
    state.registry = std::make_unique<CanOpenRegistry>();
    state.eds_library = std::make_unique<EdsLibrary>();
    if (state.plan.eds_enabled) {
        for (const SessionEdsBinding& binding_source : config.eds) {
            auto loaded = state.eds_library->load(binding_source.path);
            const auto bound = state.registry->bind(
                binding_source.channel_id, binding_source.node_id, binding_source.alias,
                binding_source.colour, loaded.dictionary, binding_source.path, true);
            if (!bound.has_value() && state.status == "ready") {
                state.status = "EDS binding rejected";
            }
        }
    }
    state.decoder = std::make_unique<CanOpenDecoder>(*state.registry);
    state.router = &state.decoder->router();
    state.summary = std::make_unique<CoSummaryRing>();
    state.reindexer = std::make_unique<CanOpenReindexer>();
    refresh_registry_views(state);
}

void merge_import_channels(UiState& state, const ImportResult& imported);
void observe_time(UiState& state);

bool load_offline(UiState& state, const std::string& path) {
    auto imported = SessionImporter::load(path);
    if (imported.unsupported_format) {
        state.status = "CSV is not a session format";
        return false;
    }
    if (imported.malformed > 0U && imported.records.empty()) {
        state.status = "cannot open offline session";
        return false;
    }
    if (imported.mixed_boot) {
        state.status = "warning: mixed boot sessions; deltas are not comparable";
    }
    merge_import_channels(state, imported);
    static_cast<void>(replay_into_ring(imported, *state.ring));
    observe_time(state);
    std::uint64_t record_seq = 0U;
    for (std::size_t index = 0; index < imported.records.size(); ++index) {
        const auto type = imported.records[index].type;
        if (type == CanViewRecordType::Frame || type == CanViewRecordType::Gap) {
            state.offline_index[record_seq++] = index;
        }
    }
    state.import_result = std::move(imported);
    return true;
}

void start_capture(UiState& state, const CanViewConfig& /*config*/) {
    std::vector<CanViewChannel> enabled;
    for (const auto& channel : state.channels) {
        if (channel.enabled) {
            enabled.push_back(channel);
        }
    }
    if (enabled.empty()) {
        return;
    }
    state.capture = std::make_unique<CaptureThread>(enabled);
    if (!state.capture->start()) {
        state.status = "capture unavailable: " + state.capture->last_failure();
    }
}

void restore_views(UiState& state, const CanViewConfig& config) {
    if (config.views.is_object() && config.views.contains("views") &&
        config.views["views"].is_array() && !config.views["views"].empty()) {
        static_cast<void>(state.model->load_json(config.views, config.defaults));
        state.model->rebuild_all();
        static_cast<void>(state.model->ensure_focused());
    } else {
        initialize_views(state, config);
    }
}

void rebuild_overwrite(UiState& state) {
    const std::uint64_t now = monotonic_ns();
    for (std::uint64_t seq = state.ring->head(); seq < state.ring->tail(); ++seq) {
        if (const auto record = state.ring->find(seq); record.has_value() && record->is_frame()) {
            static_cast<void>(state.overwrite.update(*record, now));
        }
    }
}

bool initialize(UiState& state, const CliOptions& options, const CanViewConfig& config) {
    state.plan = plan_for_budget(config.memory_mb);
    state.channels = config.channels;
    state.time.assume_shared_timebase = config.shared_timebase;
    state.boot_token = static_cast<std::uint64_t>(std::time(nullptr));
    state.show_configure =
        std::none_of(state.channels.begin(), state.channels.end(),
                     [](const CanViewChannel& channel) { return channel.enabled; });
    auto ring = CanRecordRing::create(state.plan.ring_capacity);
    if (!ring) {
        state.status = "history allocation failed";
        return false;
    }
    state.ring = std::make_unique<CanRecordRing>(std::move(*ring));
    state.source = std::make_unique<RingRecordSource>(*state.ring);
    state.model = std::make_unique<CanViewModel>(*state.ring);
    state.overwrite.init(state.plan.overwrite_rows);
    state.heatmap.init(state.plan.heatmap_columns);
    state.model->set_paused_limit(state.plan.paused_snapshots);

    if (options.offline) {
        if (!load_offline(state, options.offline_file)) {
            return false;
        }
    } else if (options.mock_records > 0U) {
        generate_mock(state, config, options.mock_records);
    } else if (!state.channels.empty()) {
        start_capture(state, config);
    }
    restore_views(state, config);
    initialize_canopen(state, config);
    if (state.import_result.has_value()) {
        state.offline = std::make_unique<OfflineCanopen>();
        state.offline->build(*state.import_result, state.eds_library.get());
        for (const auto& warning : state.offline->warnings()) {
            state.status = warning;
        }
    }
    rebuild_overwrite(state);
    if (state.import_result.has_value()) {
        state.show_configure = false;
    }
    return true;
}

int script_actions(UiState& state, CanView& view) {
    const std::uint64_t seq =
        view.index().visible_count() > 0U ? view.index().visible_seq_at(0U, view.source()) : 0U;
    if (view.display_count() > 0U) {
        view.select_only(seq);
        static_cast<void>(view.toggle_bookmark(seq));
    }
    view.set_table_mode(TableMode::Overwrite);
    if (!state.overwrite.rows().empty()) {
        state.overwrite.select_key(state.overwrite.rows().front().key);
    }
    std::printf("UI_ACTIONS selected=%d bookmarks=%llu records=%zu overwrite=%zu keys=%zu\n",
                view.last_selected().has_value() ? 1 : 0,
                static_cast<unsigned long long>(view.bookmarked_count()), view.display_count(),
                state.overwrite.rows().size(), state.overwrite.selected_keys().size());
    return view.last_selected().has_value() ? 0 : 1;
}

int script_views(UiState& state, CanView& view) {
    static_cast<void>(
        state.model->clone_view(view.id(), true, "Paused clone", CloneOptions{}, ViewDefaults{}));
    std::printf("UI_VIEWS live=%zu paused=%zu\n", state.model->live_count(),
                state.model->paused_count());
    return 0;
}

int script_focus(UiState& state, CanView& view) {
    const bool changed = state.model->set_focused_channel_visible(1U, false);
    std::printf("UI_FOCUS focused=%u changed=%d mask=0x%08x\n", view.id(), changed ? 1 : 0,
                view.filter().channel_mask);
    return changed ? 0 : 1;
}

int script_input(CanView& view) {
    view.set_paused(true);
    view.set_auto_scroll(false);
    const std::uint64_t seq =
        view.index().visible_count() > 0U ? view.index().visible_seq_at(0U, view.source()) : 0U;
    if (view.display_count() > 0U) {
        view.select_only(seq);
    }
    std::printf("UI_INPUT paused=%d autoscroll=%d selected=%d\n", view.paused() ? 1 : 0,
                view.auto_scroll() ? 1 : 0, view.last_selected().has_value() ? 1 : 0);
    return view.paused() && !view.auto_scroll() ? 0 : 1;
}

int run_model_script(const CliOptions& options, UiState& state) {
    if (state.model->views().empty()) {
        std::printf("UI_SCRIPT nodata=1\n");
        return 1;
    }
    CanView* view = state.model->ensure_focused();
    if (view == nullptr) {
        return 1;
    }
    if (options.ui_actions_test) {
        return script_actions(state, *view);
    }
    if (options.ui_view_test) {
        return script_views(state, *view);
    }
    if (options.ui_focus_test) {
        return script_focus(state, *view);
    }
    if (options.ui_input_test) {
        return script_input(*view);
    }
    return 0;
}

} // namespace nexigen::canview
