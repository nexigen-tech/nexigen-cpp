/// @file canview_session.cpp
/// @brief Private canview UI session seam: import queue/apply/index/banner and
///        export header/decode/enrichment/finish/pump/selection helpers.
#include "canview_ui_state.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/chrono/time_base_clock.hpp>

#include "record_meta.hpp"
#include "session_export.hpp"
#include "session_import.hpp"
#include "session_replay.hpp"

namespace nexigen::canview {

void merge_import_channels(UiState& state, const ImportResult& imported) {
    for (const auto& imported_channel : imported.header.channels) {
        const auto existing = std::find_if(
            state.channels.begin(), state.channels.end(), [&](const CanViewChannel& channel) {
                return channel.channel_id == imported_channel.channel_id;
            });
        if (existing == state.channels.end()) {
            state.channels.push_back(imported_channel);
            continue;
        }
        if (existing->name.empty()) {
            existing->name = imported_channel.name;
        }
        if (existing->nominal_bitrate == 0U) {
            existing->nominal_bitrate = imported_channel.nominal_bitrate;
        }
        if (existing->data_bitrate == 0U) {
            existing->data_bitrate = imported_channel.data_bitrate;
        }
        existing->fd = existing->fd || imported_channel.fd;
    }
}

void observe_time(UiState& state) {
    for (std::uint64_t seq = state.ring->head(); seq < state.ring->tail(); ++seq) {
        if (const auto record = state.ring->find(seq); record.has_value()) {
            state.time.observe(*record);
        }
    }
    check_shared_timebase(state);
}

bool reject_import(UiState& state, const ImportResult& imported) {
    if (imported.unsupported_format) {
        state.import_banner = "CSV is not a session format";
        state.import_banner_warning = true;
        return true;
    }
    if (imported.malformed > 0U && imported.records.empty()) {
        state.import_banner = "cannot open session";
        state.import_banner_warning = true;
        return true;
    }
    return false;
}

void build_offline_index(UiState& state, const ImportResult& imported) {
    std::uint64_t record_seq = 0U;
    for (std::size_t index = 0; index < imported.records.size(); ++index) {
        const auto type = imported.records[index].type;
        if (type == CanViewRecordType::Frame || type == CanViewRecordType::Gap) {
            state.offline_index[record_seq++] = index;
        }
    }
}

void set_import_banner(UiState& state, const ImportResult& imported) {
    if (imported.cancelled) {
        state.import_banner =
            "import cancelled; " + std::to_string(imported.records.size()) + " records kept";
    } else {
        state.import_banner = imported.mixed_boot
                                  ? "warning: mixed boot sessions; deltas are not comparable"
                                  : "session imported";
    }
    state.import_banner_warning = imported.cancelled || imported.mixed_boot;
}

void apply_import(UiState& state, ImportResult imported) {
    if (reject_import(state, imported)) {
        return;
    }
    merge_import_channels(state, imported);
    state.show_configure = state.channels.empty();
    state.offline_index.clear();
    static_cast<void>(replay_into_ring(imported, *state.ring));
    observe_time(state);
    build_offline_index(state, imported);
    set_import_banner(state, imported);
    state.import_result = std::move(imported);
    state.offline = std::make_unique<OfflineCanopen>();
    state.offline->build(*state.import_result, state.eds_library.get());
    for (const auto& warning : state.offline->warnings()) {
        state.import_banner = warning;
        state.import_banner_warning = true;
    }
    rebuild_overwrite(state);
    state.model->rebuild_all();
}

void start_import(UiState& state) {
    if (state.import_running) {
        return;
    }
    state.import_cancel.store(false, std::memory_order_relaxed);
    state.import_running = true;
    state.import_banner.clear();
    const std::string path = state.import_path;
    auto* cancelled = &state.import_cancel;
    state.import_future = std::async(std::launch::async, [path, cancelled]() {
        return SessionImporter::load(path, SessionImporter::default_max_line,
                                     SessionImporter::default_max_records, cancelled);
    });
}

void pump_import(UiState& state) {
    if (!state.import_running || !state.import_future.valid()) {
        return;
    }
    if (state.import_future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        return;
    }
    auto imported = state.import_future.get();
    state.import_running = false;
    apply_import(state, std::move(imported));
}

std::uint64_t system_time_ns() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::system_clock::now().time_since_epoch())
                                          .count());
}

CanViewSessionHeader make_export_header(UiState& state) {
    CanViewSessionHeader header{};
    header.created_ns = static_cast<std::int64_t>(system_time_ns());
    header.boot_token = state.boot_token;
    header.timebase = nexigen::chrono::TimeBaseClock::attached() ? "timebase" : "none";
    header.channels = state.channels;
    header.frame_count = 0U;
    header.gap_count = 0U;
    for (const std::uint64_t seq : state.export_seqs) {
        const auto record = state.source->find(seq);
        if (record.has_value()) {
            if (record->is_frame()) {
                ++header.frame_count;
            } else {
                ++header.gap_count;
            }
        }
    }
    if (state.registry != nullptr) {
        for (std::uint16_t slot = 0; slot < CanOpenRegistry::capacity; ++slot) {
            const NodeBinding* binding = state.registry->at(slot);
            if (binding == nullptr) {
                continue;
            }
            SessionEdsBinding eds{};
            eds.channel_id = binding->channel_id;
            eds.node_id = binding->node_id;
            eds.alias = binding->alias;
            eds.path = binding->eds_path;
            eds.hash = binding->eds_hash;
            eds.colour = binding->colour;
            header.eds.push_back(std::move(eds));
        }
    }
    return header;
}

std::optional<CoDecoded> export_decoded(UiState& state, const CanRecordView& record) {
    if (state.offline != nullptr && state.import_result.has_value()) {
        if (const auto it = state.offline_index.find(record.seq);
            it != state.offline_index.end() && it->second < state.import_result->records.size()) {
            const auto offline = state.offline->decode(state.import_result->records[it->second]);
            if (offline.source != OfflineDecodeSource::None) {
                return offline.decoded;
            }
        }
    }
    if (state.export_decoder != nullptr && record.message != nullptr) {
        return state.export_decoder->decode(*record.message, record.co_map_epoch, monotonic_ns());
    }
    return std::nullopt;
}

void enrich_export_time(UiState& state, const CanRecordView& record, SessionFrameRecord& frame) {
    const auto utc = TimePresenter::utc_ns(record, state.time);
    if (utc.has_value()) {
        frame.utc_est_ns = *utc;
        if (const auto anchor = TimePresenter::anchor(record, state.time); anchor.has_value()) {
            frame.utc_source = core::enum_name(
                static_cast<nexigen::wire::can::CanTimestampSource>(anchor->source));
        }
    }
    if (record.message == nullptr) {
        return;
    }
    const std::uint64_t hardware = record.message->hardware_timestamp_ns;
    if (state.export_has_previous && (state.time.assume_shared_timebase ||
                                      frame.message.channel_id == state.export_previous_channel)) {
        frame.delta_ns = static_cast<std::int64_t>(hardware) -
                         static_cast<std::int64_t>(state.export_previous_hw);
    }
    state.export_previous_hw = hardware;
    state.export_previous_channel = record.message->channel_id;
    state.export_has_previous = true;
}

void enrich_export_frame(UiState& state, const CanRecordView& record, SessionFrameRecord& frame) {
    if (frame.co_decoded.empty()) {
        const auto decoded = export_decoded(state, record);
        if (decoded.has_value() && decoded->status != CoDecodeStatus::Invalid &&
            decoded->status != CoDecodeStatus::Unavailable) {
            frame.co_decoded = co_inspector_text(*decoded);
        }
    }
    enrich_export_time(state, record, frame);
}

void finish_export(UiState& state) {
    const auto progress = state.export_writer->progress();
    if (progress.enqueued > progress.written + progress.skipped) {
        return;
    }
    state.export_writer->finish();
    state.export_writer.reset();
    state.export_decoder.reset();
    state.export_router = nullptr;
    state.export_registry.reset();
    state.status = "export complete";
}

void pump_export(UiState& state) {
    if (state.export_writer == nullptr) {
        return;
    }
    while (state.export_cursor < state.export_seqs.size()) {
        const std::uint64_t seq = state.export_seqs[state.export_cursor];
        const auto record = state.source->find(seq);
        if (!record.has_value() || record->message == nullptr) {
            ++state.export_skipped;
            ++state.export_cursor;
            continue;
        }
        const std::string_view name = channel_name(state.channels, record->message->channel_id);
        if (record->is_frame()) {
            SessionFrameRecord frame =
                session_frame_from_view(*record, name, state.export_local_seq + 1U);
            enrich_export_frame(state, *record, frame);
            if (!state.export_writer->enqueue(frame)) {
                return;
            }
        } else {
            SessionGapRecord gap =
                session_gap_from_view(*record, name, state.export_local_seq + 1U);
            if (!state.export_writer->enqueue(gap)) {
                return;
            }
        }
        ++state.export_local_seq;
        ++state.export_cursor;
    }
    finish_export(state);
}

void begin_export(UiState& state, std::vector<std::uint64_t> seqs, std::string_view label) {
    if (state.export_writer != nullptr) {
        state.status = "export already active";
        return;
    }
    if (seqs.empty()) {
        state.status = "nothing selected to export";
        return;
    }
    state.export_seqs = std::move(seqs);
    state.export_cursor = 0U;
    state.export_skipped = 0U;
    state.export_local_seq = 0U;
    state.export_has_previous = false;
    state.export_previous_hw = 0U;
    state.export_previous_channel = 0U;
    state.export_total = state.export_seqs.size();
    state.export_writer = std::make_unique<AsyncExportWriter>();
    const auto format = static_cast<SessionFormat>(std::clamp(state.export_format, 0, 2));
    CanViewSessionHeader header = make_export_header(state);
    if (!state.export_writer->start(state.export_path, format, std::move(header)).has_value()) {
        state.export_writer.reset();
        state.status = "export could not start";
        return;
    }
    if (state.registry != nullptr) {
        state.export_registry = std::make_unique<CanOpenRegistry>(*state.registry);
        state.export_decoder = std::make_unique<CanOpenDecoder>(*state.export_registry);
        state.export_router = &state.export_decoder->router();
    }
    state.status = std::string(label) + " exporting";
    pump_export(state);
}

void export_selected_keys(UiState& state, bool all_frames) {
    std::vector<std::uint64_t> seqs;
    if (all_frames) {
        for (std::uint64_t seq = state.source->head(); seq < state.source->tail(); ++seq) {
            const auto record = state.source->find(seq);
            if (!record.has_value() || record->message == nullptr || !record->is_frame()) {
                continue;
            }
            OverwriteKey key{};
            key.channel_id = record->message->channel_id;
            key.can_id = record->message->can_id;
            key.extended = record->message->extended;
            key.kind = record->message->kind;
            if (state.overwrite.is_key_selected(key)) {
                seqs.push_back(seq);
            }
        }
    } else {
        for (const auto& key : state.overwrite.selected_keys()) {
            if (const OverwriteRow* row = state.overwrite.find(key); row != nullptr) {
                seqs.push_back(row->last_seq);
            }
        }
    }
    begin_export(state, std::move(seqs),
                 all_frames ? "all frames for selected keys" : "selected keys");
}

void export_trace_selection(UiState& state, const CanView& view) {
    std::vector<std::uint64_t> seqs;
    for (std::uint64_t seq = state.source->head(); seq < state.source->tail(); ++seq) {
        if (!view.is_selected(seq)) {
            continue;
        }
        const auto record = state.source->find(seq);
        if (!record.has_value()) {
            continue;
        }
        if (!record->is_frame() && record->kind() == CanRecordKind::BusIdleHeartbeat) {
            continue;
        }
        seqs.push_back(seq);
    }
    begin_export(state, std::move(seqs), "selected records");
}

} // namespace nexigen::canview
