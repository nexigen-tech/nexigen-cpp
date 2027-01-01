// nexigen::export — MCAP, Perfetto and elementary formats.
#include "export_internal.hpp"

#if defined(NEXIGEN_HAS_MCAP)
#include "mcap_output.hpp"
#endif

namespace nexigen::exportc {

#if defined(NEXIGEN_HAS_MCAP)
struct McapContext {
    nexigen::exportc::McapOutput* output{nullptr};
    std::uint16_t channel_id{0};
    bool opaque{false};
    std::int64_t utc_offset_ns{0};
    bool has_utc{false};
    bool failed{false};
};

[[nodiscard]] std::uint64_t mcap_time(const McapContext& state, std::uint64_t mono_ns) noexcept {
    if (!state.has_utc) {
        return mono_ns;
    }
    if (state.utc_offset_ns >= 0) {
        return mono_ns + static_cast<std::uint64_t>(state.utc_offset_ns);
    }
    const auto magnitude = static_cast<std::uint64_t>(-state.utc_offset_ns);
    return mono_ns > magnitude ? mono_ns - magnitude : 0U;
}

bool mcap_visitor(void* context, const RecordHeader& header, std::span<const std::byte> payload,
                  std::uint64_t offset) {
    auto& state = *static_cast<McapContext*>(context);
    const std::uint64_t time = mcap_time(state, header.commit_mono_ns);
    const auto sequence = static_cast<std::uint32_t>(header.sequence);
    if (state.opaque) {
        if (!state.output->write_bytes(state.channel_id, sequence, time, time, payload)) {
            state.failed = true;
            return false;
        }
        return true;
    }
    const auto line = make_line(header, payload, offset);
    const std::string text = line.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (!state.output->write(state.channel_id, sequence, time, time, text)) {
        state.failed = true;
        return false;
    }
    return true;
}

struct TimeSyncState {
    bool found{false};
    std::int64_t offset_ns{0};
};

bool time_sync_visitor(void* context, const RecordHeader& header,
                       std::span<const std::byte> payload, std::uint64_t /*offset*/) {
    if (header.type != static_cast<std::uint16_t>(RecordType::TimeSync) ||
        payload.size() != sizeof(nexigen::recorder::TimeSyncPayload)) {
        return true;
    }
    auto& state = *static_cast<TimeSyncState*>(context);
    nexigen::recorder::TimeSyncPayload sync{};
    std::memcpy(&sync, payload.data(), sizeof(sync));
    state.offset_ns = sync.utc_offset_ns;
    state.found = true;
    return true;
}

[[nodiscard]] TimeSyncState read_time_sync(const SessionReader& reader) {
    TimeSyncState state{};
    static_cast<void>(reader.for_each(0, false, 0, 0, false, time_sync_visitor, &state));
    return state;
}
#endif

struct PerfettoContext {
    std::vector<nlohmann::json>* events{nullptr};
    bool failed{false};
};

bool perfetto_visitor(void* context, const RecordHeader& header, std::span<const std::byte> payload,
                      std::uint64_t /*offset*/) {
    if (header.type == static_cast<std::uint16_t>(RecordType::GapMarker)) {
        if (payload.size() != sizeof(nexigen::recorder::GapMarkerPayload)) {
            return true;
        }
        nexigen::recorder::GapMarkerPayload gap{};
        std::memcpy(&gap, payload.data(), sizeof(gap));
        auto& state = *static_cast<PerfettoContext*>(context);
        nlohmann::json event{};
        event["ph"] = "i";
        event["name"] = "gap";
        event["ts"] = header.commit_mono_ns / 1000U;
        event["pid"] = header.publisher_id;
        event["tid"] = 0;
        event["args"] = {{"first_lost_sequence", gap.first_lost_sequence},
                         {"lost_count", gap.lost_count},
                         {"reason", gap.reason}};
        state.events->push_back(std::move(event));
        return true;
    }
    if (header.type != static_cast<std::uint16_t>(RecordType::SpanFrame) ||
        payload.size() != sizeof(nexigen::tracing::SpanFrame)) {
        return true;
    }
    auto& state = *static_cast<PerfettoContext*>(context);
    nexigen::tracing::SpanFrame frame{};
    std::memcpy(&frame, payload.data(), sizeof(frame));
    const std::uint64_t duration =
        frame.end_ns > frame.start_ns ? frame.end_ns - frame.start_ns : 0;
    nlohmann::json event{};
    event["ph"] = "X";
    event["name"] = std::string(frame.name);
    event["ts"] = frame.start_ns / 1000U;
    event["dur"] = duration / 1000U;
    event["pid"] = frame.pid;
    event["tid"] = frame.thread_id;
    state.events->push_back(std::move(event));
    return true;
}

int run_perfetto(const SessionReader& reader, const Options& options,
                 const std::vector<const DatasetInfo*>& datasets) {
    std::vector<nlohmann::json> events;
    PerfettoContext context{&events, false};
    for (const DatasetInfo* dataset : datasets) {
        const auto status =
            visit_dataset(reader, options, dataset->channel_id, perfetto_visitor, &context);
        if (!status.has_value()) {
            return 1;
        }
    }
    nlohmann::json document{};
    document["traceEvents"] = events;
    document["displayTimeUnit"] = "ns";
    if (options.output.empty()) {
        std::fprintf(stderr, "nexigen-export: perfetto output requires --output\n");
        return 2;
    }
    std::ofstream file(options.output, std::ios::trunc);
    if (!file) {
        std::fprintf(stderr, "nexigen-export: cannot open output: %s\n", options.output.c_str());
        return 1;
    }
    file << document.dump(2) << '\n';
    return 0;
}

struct VideoContext {
    const SessionReader* reader{nullptr};
    std::ostream* stream{nullptr};
    std::ostream* sidecar{nullptr};
    bool failed{false};
};

bool video_visitor(void* context, const RecordHeader& header, std::span<const std::byte> payload,
                   std::uint64_t /*offset*/) {
    if (header.type != static_cast<std::uint16_t>(RecordType::VideoFrameRef)) {
        return true;
    }
    auto& state = *static_cast<VideoContext*>(context);
    VideoFrameRef reference{};
    if (!decode_video_frame_ref(payload, reference)) {
        return true;
    }
    const auto bytes = state.reader->read_video(reference);
    if (!bytes.has_value()) {
        state.failed = true;
        return false;
    }
    state.stream->write(reinterpret_cast<const char*>(bytes->data()),
                        static_cast<std::streamsize>(bytes->size()));
    if (!*state.stream) {
        state.failed = true;
        return false;
    }
    nlohmann::json line{};
    line["stream_name"] = reference.stream_name_view();
    line["offset"] = reference.vid_offset;
    line["size"] = reference.vid_size;
    line["capture_mono_ns"] = reference.capture_mono_ns;
    line["source_sequence"] = reference.source_sequence;
    line["config_epoch"] = reference.config_epoch;
    line["codec"] = reference.codec;
    line["bitstream"] = reference.bitstream;
    (*state.sidecar) << line.dump() << '\n';
    if (!*state.sidecar) {
        state.failed = true;
        return false;
    }
    return true;
}

#if defined(NEXIGEN_HAS_MCAP)
int export_mcap_dataset(const SessionReader& reader, const Options& options,
                        const DatasetInfo& dataset, const TimeSyncState& sync,
                        nexigen::exportc::McapOutput& mcap) {
    const auto* schema = find_schema(reader, dataset.schema_id);
    const bool opaque = dataset.kind == nexigen::recorder::DatasetKind::Opaque;
    std::string schema_data{};
    if (schema != nullptr) {
        schema_data.assign(reinterpret_cast<const char*>(schema->data.data()), schema->data.size());
    }
    const std::string schema_name =
        dataset.schema_name.empty() ? std::string("nexigen.export.Record") : dataset.schema_name;
    const std::string schema_encoding =
        opaque ? dataset.schema_encoding : std::string("jsonschema");
    const std::string message_encoding = opaque ? dataset.message_encoding : std::string("json");
    const auto channel =
        mcap.add_channel(dataset.name, schema_name, schema_encoding, schema_data, message_encoding);
    if (!channel.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot add MCAP channel %u\n", dataset.channel_id);
        return 1;
    }
    McapContext context{};
    context.output = &mcap;
    context.channel_id = *channel;
    context.opaque = opaque;
    context.has_utc = sync.found;
    context.utc_offset_ns = sync.offset_ns;
    const auto status = visit_dataset(reader, options, dataset.channel_id, mcap_visitor, &context);
    if (!status.has_value() || context.failed) {
        std::fprintf(stderr, "nexigen-export: MCAP export failed for channel %u\n",
                     dataset.channel_id);
        return 1;
    }
    return 0;
}

int export_mcap(const SessionReader& reader, const Options& options,
                const std::vector<const DatasetInfo*>& datasets) {
    if (options.output.empty()) {
        std::fprintf(stderr, "nexigen-export: MCAP output requires --output\n");
        return 1;
    }
    auto mcap = nexigen::exportc::McapOutput::create(options.output);
    if (!mcap.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot create MCAP output\n");
        return 1;
    }
    const TimeSyncState sync = read_time_sync(reader);
    for (const DatasetInfo* dataset : datasets) {
        if (dataset == nullptr) {
            continue;
        }
        const int status = export_mcap_dataset(reader, options, *dataset, sync, *mcap);
        if (status != 0) {
            return status;
        }
    }
    if (!mcap->close()) {
        std::fprintf(stderr, "nexigen-export: MCAP close failed\n");
        return 1;
    }
    const auto verified = nexigen::exportc::McapOutput::verify(options.output);
    if (!verified.has_value() || *verified == 0U) {
        std::fprintf(stderr, "nexigen-export: MCAP verification failed\n");
        return 1;
    }
    return 0;
}
#endif

int validate_elementary_request(const std::vector<const DatasetInfo*>& datasets,
                                const Options& options, const DatasetInfo*& selected) {
    if (datasets.size() != 1U) {
        std::fprintf(stderr,
                     "nexigen-export: elementary output requires exactly one video dataset\n");
        return 2;
    }
    const DatasetInfo& dataset = *datasets.front();
    if (dataset.kind != nexigen::recorder::DatasetKind::Video) {
        std::fprintf(stderr, "nexigen-export: elementary output requires a video dataset\n");
        return 1;
    }
    if (dataset.codec == nexigen::recorder::VideoCodec::Unknown ||
        dataset.bitstream == nexigen::recorder::BitstreamFormat::Unknown) {
        std::fprintf(stderr,
                     "nexigen-export: video dataset %u (%s) is missing codec configuration\n",
                     dataset.channel_id, dataset.name.c_str());
        return 1;
    }
    const bool needs_extradata = (dataset.codec == nexigen::recorder::VideoCodec::H264 ||
                                  dataset.codec == nexigen::recorder::VideoCodec::H265) &&
                                 dataset.bitstream != nexigen::recorder::BitstreamFormat::AnnexB;
    if (needs_extradata && dataset.extradata_size == 0U) {
        std::fprintf(stderr, "nexigen-export: video dataset %u (%s) is missing codec extradata\n",
                     dataset.channel_id, dataset.name.c_str());
        return 1;
    }
    if (options.output.empty()) {
        std::fprintf(stderr, "nexigen-export: elementary output requires --output\n");
        return 2;
    }
    selected = &dataset;
    return 0;
}

int export_elementary(const SessionReader& reader, const Options& options,
                      const std::vector<const DatasetInfo*>& datasets) {
    const DatasetInfo* selected = nullptr;
    const int validated = validate_elementary_request(datasets, options, selected);
    if (validated != 0) {
        return validated;
    }
    const DatasetInfo& dataset = *selected;
    std::ofstream stream(options.output, std::ios::binary | std::ios::trunc);
    std::ofstream sidecar(options.output + ".timestamps.jsonl");
    if (!stream || !sidecar) {
        std::fprintf(stderr, "nexigen-export: cannot open video output\n");
        return 1;
    }
    VideoContext context{&reader, &stream, &sidecar, false};
    const auto status = visit_dataset(reader, options, dataset.channel_id, video_visitor, &context);
    if (!status.has_value()) {
        std::fprintf(stderr, "nexigen-export: video extraction failed: %s\n",
                     std::string(nexigen::core::to_string(status.error())).c_str());
        return 1;
    }
    if (context.failed) {
        std::fprintf(stderr, "nexigen-export: video extraction failed\n");
        return 1;
    }
    return 0;
}

} // namespace nexigen::exportc
