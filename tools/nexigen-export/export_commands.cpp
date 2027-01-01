// nexigen::export — dataset lookup, commands and CLI dispatch.
#include "export_internal.hpp"

namespace nexigen::exportc {

[[nodiscard]] const DatasetInfo* find_dataset(const std::vector<DatasetInfo>& datasets,
                                              std::string_view selection) {
    if (selection.empty()) {
        return nullptr;
    }
    for (const auto& dataset : datasets) {
        if (std::to_string(dataset.channel_id) == selection || dataset.name == selection ||
            (!dataset.stream_name.empty() && dataset.stream_name == selection)) {
            return &dataset;
        }
    }
    return nullptr;
}

[[nodiscard]] const nexigen::recorder::SchemaDeclare* find_schema(const SessionReader& reader,
                                                                  std::uint32_t schema_id) {
    for (const auto& schema : reader.manifest().schemas) {
        if (schema.id == schema_id) {
            return &schema;
        }
    }
    return nullptr;
}

/// @brief Print the available dataset ids/names for a failed selection.
void print_available(const std::vector<DatasetInfo>& datasets) {
    std::fprintf(stderr, "nexigen-export: available datasets:");
    for (const auto& dataset : datasets) {
        if (dataset.stream_name.empty()) {
            std::fprintf(stderr, " %u(%s)", dataset.channel_id, dataset.name.c_str());
        } else {
            std::fprintf(stderr, " %u(%s/%s)", dataset.channel_id, dataset.name.c_str(),
                         dataset.stream_name.c_str());
        }
    }
    std::fprintf(stderr, "\n");
}
int run_inspect(const SessionReader& reader, const Options& options) {
    const auto& manifest = reader.manifest();
    if (options.json) {
        const nlohmann::json document = manifest;
        std::cout << document.dump(2) << '\n';
        return 0;
    }
    std::printf("format=%s version=%u session=%s domain=%s clean=%s segments=%zu schemas=%zu "
                "channels=%zu\n",
                std::string(nexigen::recorder::to_string(manifest.format)).c_str(),
                manifest.version, manifest.session_id.c_str(),
                std::string(nexigen::recorder::to_string(manifest.time_domain)).c_str(),
                manifest.clean_close ? "true" : "false", manifest.segments.size(),
                manifest.schemas.size(), manifest.channels.size());
    for (const auto& segment : manifest.segments) {
        std::printf("  segment seq=%u rec=%s idx=%s vid=%s closed=%s records=%llu gaps=%llu "
                    "rec_bytes=%llu vid_bytes=%llu\n",
                    segment.seq, segment.rec_path.c_str(), segment.idx_path.c_str(),
                    segment.vid_path.c_str(), segment.closed ? "true" : "false",
                    static_cast<unsigned long long>(segment.records),
                    static_cast<unsigned long long>(segment.gaps),
                    static_cast<unsigned long long>(segment.rec_bytes),
                    static_cast<unsigned long long>(segment.vid_bytes));
    }
    for (const auto& schema : manifest.schemas) {
        std::printf("  schema id=%u name=%s encoding=%s bytes=%zu\n", schema.id,
                    schema.name.c_str(), schema.encoding.c_str(), schema.data.size());
    }
    for (const auto& channel : manifest.channels) {
        std::printf("  channel id=%u topic=%s kind=%s schema=%u message_encoding=%s\n", channel.id,
                    channel.topic.c_str(),
                    std::string(nexigen::recorder::to_string(channel.kind)).c_str(),
                    channel.schema_id, channel.message_encoding.c_str());
    }
    const auto datasets = reader.datasets();
    if (datasets.has_value()) {
        for (const auto& dataset : *datasets) {
            std::printf(
                "  dataset id=%u kind=%s codec=%s bitstream=%s records=%llu gaps=%llu "
                "closed=%s\n",
                dataset.channel_id, std::string(nexigen::recorder::to_string(dataset.kind)).c_str(),
                std::string(nexigen::recorder::to_string(dataset.codec)).c_str(),
                std::string(nexigen::recorder::to_string(dataset.bitstream)).c_str(),
                static_cast<unsigned long long>(dataset.records),
                static_cast<unsigned long long>(dataset.gaps), dataset.closed ? "true" : "false");
        }
    }
    return 0;
}

int run_list(const SessionReader& reader, const Options& options) {
    const auto datasets = reader.datasets();
    if (!datasets.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot build dataset inventory\n");
        return 1;
    }
    if (options.json) {
        nlohmann::json array = nlohmann::json::array();
        for (const auto& dataset : *datasets) {
            array.push_back(dataset);
        }
        std::cout << array.dump(2) << '\n';
        return 0;
    }
    for (const auto& dataset : *datasets) {
        std::printf("id=%u kind=%s name=%s stream=%s schema=%s codec=%s records=%llu gaps=%llu "
                    "bytes=%llu event=[%llu, %llu] segments=%zu closed=%s\n",
                    dataset.channel_id,
                    std::string(nexigen::recorder::to_string(dataset.kind)).c_str(),
                    dataset.name.c_str(), dataset.stream_name.c_str(), dataset.schema_name.c_str(),
                    std::string(nexigen::recorder::to_string(dataset.codec)).c_str(),
                    static_cast<unsigned long long>(dataset.records),
                    static_cast<unsigned long long>(dataset.gaps),
                    static_cast<unsigned long long>(dataset.payload_bytes),
                    static_cast<unsigned long long>(dataset.first_event_ns),
                    static_cast<unsigned long long>(dataset.last_event_ns), dataset.segments.size(),
                    dataset.closed ? "true" : "false");
    }
    return 0;
}

int run_info(const SessionReader& reader, const Options& options) {
    const auto datasets = reader.datasets();
    if (!datasets.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot build dataset inventory\n");
        return 1;
    }
    const DatasetInfo* dataset = find_dataset(*datasets, options.selection.dataset);
    if (dataset == nullptr) {
        std::fprintf(stderr, "nexigen-export: dataset not found: %s\n",
                     options.selection.dataset.c_str());
        print_available(*datasets);
        return 1;
    }
    if (options.json) {
        const nlohmann::json j = *dataset;
        std::cout << j.dump(2) << '\n';
        return 0;
    }
    std::printf("%s\n", dataset->to_string().c_str());
    for (const auto& field : dataset->fields) {
        std::printf("  field %s\n", field.to_string().c_str());
    }
    for (const auto& segment : dataset->segments) {
        std::printf("  %s\n", segment.to_string().c_str());
    }
    return 0;
}

/// @brief Resolve the requested datasets; returns the process exit code on failure.
[[nodiscard]] int resolve_datasets(const std::vector<DatasetInfo>& datasets, const Options& options,
                                   std::vector<const DatasetInfo*>& out) {
    std::vector<std::string> requested;
    if (!options.selection.dataset.empty()) {
        requested.push_back(options.selection.dataset);
    }
    for (const auto& channel : options.selection.channels) {
        requested.push_back(channel);
    }
    if (requested.empty()) {
        std::fprintf(stderr, "nexigen-export: no dataset selected; use --dataset or --channels\n");
        print_available(datasets);
        return 2;
    }
    for (const auto& selection : requested) {
        const DatasetInfo* dataset = find_dataset(datasets, selection);
        if (dataset == nullptr) {
            std::fprintf(stderr, "nexigen-export: dataset not found: %s\n", selection.c_str());
            print_available(datasets);
            return 1;
        }
        if (std::find(out.begin(), out.end(), dataset) == out.end()) {
            out.push_back(dataset);
        }
    }
    return 0;
}

[[nodiscard]] nexigen::core::Status visit_dataset(const SessionReader& reader,
                                                  const Options& options, std::uint32_t channel_id,
                                                  nexigen::recorder::RecordVisitor visitor,
                                                  void* context) {
    const auto& selection = options.selection;
    const std::uint64_t start = selection.has_start ? selection.start_event_ns : 0U;
    const std::uint64_t end =
        selection.has_end ? selection.end_event_ns : std::numeric_limits<std::uint64_t>::max();
    return reader.for_each(channel_id, true, start, end, selection.has_start || selection.has_end,
                           visitor, context);
}

int run_extract(const SessionReader& reader, const Options& options) {
    const auto inventory = reader.datasets();
    if (!inventory.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot build dataset inventory\n");
        return 1;
    }
    std::vector<const DatasetInfo*> datasets;
    const int resolved = resolve_datasets(*inventory, options, datasets);
    if (resolved != 0) {
        return resolved;
    }

    if (options.format == "mp4" || options.format == "mkv") {
        std::fprintf(stderr,
                     "nexigen-export: UnsupportedFormat: %s remux requires the nexigen_media "
                     "follow-up; use --format elementary\n",
                     options.format.c_str());
        return 3;
    }
    if (options.format == "mcap") {
#if defined(NEXIGEN_HAS_MCAP)
        return export_mcap(reader, options, datasets);
#else
        std::fprintf(stderr, "nexigen-export: MCAP output is not enabled in this build "
                             "(NEXIGEN_ENABLE_MCAP=OFF)\n");
        return 1;
#endif
    }
    if (options.format == "perfetto") {
        return run_perfetto(reader, options, datasets);
    }
    if (options.format == "elementary") {
        return export_elementary(reader, options, datasets);
    }
    if (options.format != "jsonl") {
        std::fprintf(stderr, "nexigen-export: UnsupportedFormat: %s\n", options.format.c_str());
        return 3;
    }
    return export_jsonl(reader, options, datasets);
}

int run_verify(const SessionReader& reader) {
    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    nexigen::recorder::VerifyFailure failure{};
    const auto status = reader.verify(records, gaps, &failure);
    if (!status.has_value()) {
        std::fprintf(
            stderr, "nexigen-export: verification failed: %s segment=%u offset=%llu channel=%u\n",
            std::string(nexigen::core::to_string(status.error())).c_str(), failure.segment_seq,
            static_cast<unsigned long long>(failure.offset), failure.channel_id);
        return 1;
    }
    std::printf("records=%llu gaps=%llu clean=%s\n", static_cast<unsigned long long>(records),
                static_cast<unsigned long long>(gaps),
                reader.manifest().clean_close ? "true" : "false");
    return 0;
}

namespace {

int export_cli_impl(int argc, char** argv) {
    Options options{};
    std::string parse_error{};
    if (!parse_options(argc, argv, options, parse_error)) {
        std::fprintf(stderr, "nexigen-export: %s\n", parse_error.c_str());
        print_usage(stderr);
        return 2;
    }
    if (options.help) {
        print_usage(stdout);
        return 0;
    }
    if (options.command == "jsonl") {
        options.command = "extract";
        options.format = "jsonl";
    } else if (options.command == "perfetto") {
        options.command = "extract";
        options.format = "perfetto";
    } else if (options.command == "video") {
        options.command = "extract";
        options.format = "elementary";
    }
    const auto reader = SessionReader::open(options.session);
    if (!reader.has_value()) {
        std::fprintf(stderr, "nexigen-export: cannot open session: %s (%s)\n",
                     options.session.c_str(),
                     std::string(nexigen::core::to_string(reader.error())).c_str());
        return 1;
    }
    if (options.command == "inspect") {
        return run_inspect(*reader, options);
    }
    if (options.command == "list") {
        return run_list(*reader, options);
    }
    if (options.command == "info") {
        return run_info(*reader, options);
    }
    if (options.command == "verify") {
        return run_verify(*reader);
    }
    if (options.command == "extract") {
        return run_extract(*reader, options);
    }
    print_usage(stderr);
    return 2;
}

} // namespace

int run_export_cli(int argc, char** argv) {
    return export_cli_impl(argc, argv);
}

} // namespace nexigen::exportc
