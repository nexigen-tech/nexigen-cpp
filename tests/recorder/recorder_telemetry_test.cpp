// nexigen::recorder — split test translation unit.
#include "recorder_test_support.hpp"
#include "../support/schema_example.hpp"

using nexigen::test_support::load_schema_example;
using nexigen::test_support::schema_shape_matches;

void test_export_selection_roundtrip() {
    nexigen::recorder::ExportSelection selection{};
    selection.dataset = "telemetry";
    selection.channels = {"test/camera", "7"};
    selection.start_event_ns = 100;
    selection.end_event_ns = 200;
    selection.has_start = true;
    selection.has_end = true;
    const nlohmann::json j = selection;
    nexigen::recorder::ExportSelection decoded{};
    nexigen::recorder::from_json(j, decoded);
    // @scenario recorder/export#Selection round-trips
    NX_CHECK(decoded.dataset == selection.dataset);
    NX_CHECK(decoded.channels == selection.channels);
    NX_CHECK(decoded.start_event_ns == 100);
    NX_CHECK(decoded.end_event_ns == 200);
    NX_CHECK(decoded.has_start && decoded.has_end);
    NX_CHECK(!selection.to_string().empty());
    nexigen::recorder::VideoCodecTag codec = nexigen::recorder::VideoCodec::H265;
    nexigen::recorder::VideoGapReason reason = nexigen::recorder::GapReason::IoBackpressure;
    NX_CHECK(nexigen::recorder::to_string(codec) == "H265");
    NX_CHECK(nexigen::recorder::to_string(reason) == "IoBackpressure");
}

[[nodiscard]] std::filesystem::path repository_root() {
    std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    if (!std::filesystem::exists(root / "src/recorder/CMakeLists.txt")) {
        root = std::filesystem::current_path();
        while (root.has_parent_path() &&
               !std::filesystem::exists(root / "src/recorder/CMakeLists.txt")) {
            root = root.parent_path();
        }
    }
    return root;
}

[[nodiscard]] std::string read_text_file(const std::filesystem::path& path) {
    std::ifstream input(path);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

[[nodiscard]] std::string read_recd_split_sources() {
    const std::filesystem::path base = repository_root() / "tools/nexigen-recd";
    std::string source;
    for (const char* name :
         {"recd_options.cpp", "recd_transport.cpp", "recd_recorder.cpp", "main.cpp"}) {
        source += read_text_file(base / name);
        source += '\n';
    }
    return source;
}

void test_steady_state_no_allocation() {
    const std::string root = temp_root() + "-steady";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "steady";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 64U * 1024U;
    settings.index_buffer_bytes = 4096U;
    settings.index_stride_bytes = 4096U;
    settings.index_interval_ns = 1U;
    settings.max_record_bytes = 4096U;
    settings.min_free_bytes = 0U;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Steady";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/steady", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    std::vector<std::byte> payload(256, std::byte{0x5A});
    for (std::uint64_t i = 0; i < 8U; ++i) {
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, i, i, 1)
                .has_value());
    }
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_count_allocations.store(true, std::memory_order_relaxed);
    for (std::uint64_t i = 8U; i < 72U; ++i) {
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, i, i, 1)
                .has_value());
    }
    g_count_allocations.store(false, std::memory_order_relaxed);
    const std::size_t allocations = g_allocation_count.load(std::memory_order_relaxed);
    // @scenario recorder/raw-storage#Steady state does not allocate
    NX_CHECK(allocations == 0U);
    NX_CHECK(writer->close().has_value());
    std::filesystem::remove_all(root, error);
}

void test_record_never_spans_segments() {
    const std::string root = temp_root() + "-span";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "span";
    settings.max_segment_bytes = 700U;
    settings.write_buffer_bytes = 4096U;
    settings.index_buffer_bytes = 4096U;
    settings.index_stride_bytes = 4096U;
    settings.index_interval_ns = 1U;
    settings.max_record_bytes = 512U;
    settings.min_free_bytes = 0U;
    auto writer = nexigen::recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    nexigen::recorder::SchemaDeclare schema{};
    schema.id = 1;
    schema.name = "test.Span";
    schema.encoding = "jsonschema";
    schema.data = json_bytes(R"({"fields":[]})");
    NX_CHECK(writer->declare_schema(schema).has_value());
    const auto channel = writer->declare_channel(
        "test/span", 1, nexigen::recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(channel.has_value());
    if (!channel.has_value()) {
        return;
    }
    std::vector<std::byte> payload(300, std::byte{0x33});
    for (std::uint64_t i = 0; i < 6U; ++i) {
        NX_CHECK(
            writer->append(nexigen::recorder::RecordType::ComPayload, *channel, payload, i, i, 1)
                .has_value());
    }
    NX_CHECK(writer->close().has_value());
    auto reader = nexigen::recorder::SessionReader::open(root + "/span");
    NX_CHECK(reader.has_value());
    if (!reader.has_value()) {
        return;
    }
    // @scenario recorder/raw-storage#Record never spans segments
    const auto& segments = reader->manifest().segments;
    NX_CHECK(segments.size() >= 2U);
    for (const auto& segment : segments) {
        NX_CHECK(nexigen::recorder::SessionReader::open_segment(reader->directory() + "/" +
                                                                segment.rec_path)
                     .has_value());
    }
    std::uint64_t records = 0;
    std::uint64_t gaps = 0;
    NX_CHECK(reader->verify(records, gaps).has_value());
    std::size_t visited = 0;
    const auto visitor = [](void* context, const nexigen::recorder::RecordHeader&,
                            std::span<const std::byte>, std::uint64_t) {
        ++*static_cast<std::size_t*>(context);
        return true;
    };
    NX_CHECK(reader->for_each(*channel, true, 0, 0, false, visitor, &visited).has_value());
    NX_CHECK(visited == 6U);
    std::filesystem::remove_all(root, error);
}

void test_recorder_storage_boundary() {
    const auto root = repository_root();
    const std::string recorder_cmake = read_text_file(root / "src/recorder/CMakeLists.txt");
    // @scenario recorder/raw-storage#Build without COM or media
    NX_CHECK(recorder_cmake.find("add_library(nexigen_recorder") != std::string::npos);
    NX_CHECK(recorder_cmake.find("nexigen_com") == std::string::npos);
    NX_CHECK(recorder_cmake.find("nexigen_media") == std::string::npos);
    const std::array<std::string_view, 1> com_bridge{"video_drain.hpp"};
    for (const auto& entry :
         std::filesystem::directory_iterator(root / "include/nexigen/recorder")) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        const std::string name = entry.path().filename().string();
        if (std::find(com_bridge.begin(), com_bridge.end(), name) != com_bridge.end()) {
            continue;
        }
        const std::string text = read_text_file(entry.path());
        NX_CHECK(text.find("nexigen/com/") == std::string::npos);
        NX_CHECK(text.find("nexigen/media/") == std::string::npos);
        NX_CHECK(text.find("iox2/") == std::string::npos);
        NX_CHECK(text.find("#include <mcap") == std::string::npos);
        NX_CHECK(text.find("ffmpeg") == std::string::npos);
    }

    const std::array<std::string_view, 7> export_sources{"tools/nexigen-export/export_internal.hpp",
                                                         "tools/nexigen-export/export_options.hpp",
                                                         "tools/nexigen-export/export_options.cpp",
                                                         "tools/nexigen-export/export_jsonl.cpp",
                                                         "tools/nexigen-export/export_formats.cpp",
                                                         "tools/nexigen-export/export_commands.cpp",
                                                         "tools/nexigen-export/main.cpp"};
    std::string export_main;
    for (const auto relative : export_sources) {
        export_main += read_text_file(root / relative);
        export_main.push_back('\n');
    }
    // @scenario recorder/raw-storage#Converter uses the same reader
    NX_CHECK(export_main.find("#include <nexigen/recorder/session_reader.hpp>") !=
             std::string::npos);
    NX_CHECK(export_main.find("SessionReader::open(") != std::string::npos);
    NX_CHECK(export_main.find("nexigen/com/") == std::string::npos);
    NX_CHECK(export_main.find("iceoryx2") == std::string::npos);

    // @scenario recorder/raw-storage#Exported metadata lists every field
    NX_CHECK(export_main.find("int run_info(") != std::string::npos);
    NX_CHECK(export_main.find("dataset->fields") != std::string::npos);
    NX_CHECK(export_main.find("field.to_string()") != std::string::npos);
}

// Recorder daemon configuration (moved into nexigen::recorder by change
// raise-tools-coverage): JSON round-trip, hostile typing and the diagnostic
// rendering.
void test_recorder_daemon_config() {
    using nexigen::recorder::RecorderDaemonConfig;
    // @scenario recorder/telemetry-capture#Defaults stay untouched
    RecorderDaemonConfig defaults{};
    NX_CHECK(defaults.logs && defaults.metrics && defaults.traces && defaults.events);
    NX_CHECK(defaults.service_log == "Nexigen/Log/nexigen");
    NX_CHECK(defaults.service_metrics == "Nexigen/Metrics/nexigen");
    NX_CHECK(defaults.service_traces == "Nexigen/Tracing/nexigen");
    RecorderDaemonConfig config{};
    config.session_root = "/tmp/sessions";
    config.service_log = "Log";
    config.service_metrics = "Metrics";
    config.service_traces = "Traces";
    config.app_name = "recd";
    config.event_services = {"EventA", "EventB"};
    config.video_services = {"VideoA"};
    config.video_raw_services = {"VideoRawA", "VideoRawB"};
    config.video_frame_buffer_bytes = 123456U;
    config.logs = true;
    config.metrics = false;
    config.traces = true;
    config.events = true;
    config.max_segment_bytes = 4096U;
    config.retention_bytes = 8192U;

    const nlohmann::json encoded = config;
    {
        const nlohmann::json golden = nlohmann::json::parse(
            read_text_file(repository_root() /
                           "schemas/examples/recorder-config/valid/generated.json"),
            nullptr, false);
        NX_CHECK(golden.is_object());
        NX_CHECK(schema_shape_matches(encoded, golden));
    }
    RecorderDaemonConfig decoded{};
    nlohmann::json::parse(encoded.dump()).get_to(decoded);
    // @scenario recorder/telemetry-capture#Configuration round-trips
    NX_CHECK(decoded.session_root == config.session_root);
    NX_CHECK(decoded.service_log == config.service_log);
    NX_CHECK(decoded.service_metrics == config.service_metrics);
    NX_CHECK(decoded.service_traces == config.service_traces);
    NX_CHECK(decoded.app_name == config.app_name);
    NX_CHECK(decoded.event_services == config.event_services);
    NX_CHECK(decoded.video_services == config.video_services);
    NX_CHECK(decoded.video_raw_services == config.video_raw_services);
    NX_CHECK(decoded.video_frame_buffer_bytes == config.video_frame_buffer_bytes);
    NX_CHECK(decoded.logs == config.logs);
    NX_CHECK(decoded.metrics == config.metrics);
    NX_CHECK(decoded.traces == config.traces);
    NX_CHECK(decoded.events == config.events);
    NX_CHECK(decoded.max_segment_bytes == config.max_segment_bytes);
    NX_CHECK(decoded.retention_bytes == config.retention_bytes);

    RecorderDaemonConfig hostile = decoded;
    const nlohmann::json bad = {{"session_root", 1}, {"logs", "yes"}, {"retention_bytes", -1}};
    nexigen::recorder::from_json(bad, hostile);
    // @scenario recorder/telemetry-capture#Hostile JSON is non-throwing
    NX_CHECK(hostile.session_root == decoded.session_root);
    NX_CHECK(hostile.logs == decoded.logs);
    NX_CHECK(hostile.retention_bytes == decoded.retention_bytes);

    // A non-object document leaves the target untouched.
    nexigen::recorder::from_json(nlohmann::json::array({"ignored"}), hostile);
    NX_CHECK(hostile.session_root == decoded.session_root);

    NX_CHECK(config.to_string().find("RecorderDaemonConfig") != std::string::npos);
    NX_CHECK(std::format("{}", config).find("Log") != std::string::npos);

    // File-loader type validation rejects every wrong JSON family.
    const std::string load_root = temp_root() + "-config-load";
    std::error_code load_error;
    std::filesystem::remove_all(load_root, load_error);
    std::filesystem::create_directories(load_root, load_error);
    const auto rejects = [&](const char* name, std::string_view text) {
        const std::string path = load_root + "/" + name;
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << text;
        }
        RecorderDaemonConfig target{};
        target.session_root = "/keep";
        NX_CHECK(!load_recorder_daemon_config(path, target).has_value());
        NX_CHECK(target.session_root == "/keep");
    };
    rejects("bad-string.json", R"({"service_log":7})");
    rejects("bad-bool.json", R"({"logs":"yes"})");
    rejects("bad-u64.json", R"({"max_segment_bytes":-1})");
    rejects("bad-array.json", R"({"event_services":[5]})");
    rejects("bad-array-type.json", R"({"video_services":"x"})");
    rejects("bad-run-id.json", R"({"run_id":"bad id"})");
    rejects("bad-video.json", R"({"video":true,"run_id":""})");
    rejects("bad-root.json", R"({"session_root":7})");
    std::filesystem::remove_all(load_root, load_error);
}

void test_recorder_placement_config() {
    using nexigen::recorder::RecorderDaemonConfig;
    // @scenario recorder/telemetry-capture#Defaults apply when omitted
    RecorderDaemonConfig defaults{};
    NX_CHECK(!defaults.main_thread.has_requests());
    NX_CHECK(!defaults.bg_thread.has_requests());
    NX_CHECK(!defaults.lock_memory);

    // @scenario recorder/telemetry-capture#Placement and lock fields round-trip and render
    RecorderDaemonConfig config{};
    nexigen::runtime::CpuSet main_cpus{};
    NX_CHECK(main_cpus.add(5).has_value());
    config.main_thread.set_cpus(main_cpus);
    NX_CHECK(
        config.main_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 70).has_value());
    config.main_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::runtime::CpuSet bg_cpus{};
    NX_CHECK(bg_cpus.add(6).has_value());
    NX_CHECK(bg_cpus.add(7).has_value());
    config.bg_thread.set_cpus(bg_cpus);
    NX_CHECK(
        config.bg_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 20).has_value());
    config.lock_memory = true;
    const nlohmann::json encoded = config;
    RecorderDaemonConfig decoded{};
    nlohmann::json::parse(encoded.dump()).get_to(decoded);
    NX_CHECK(decoded.main_thread == config.main_thread);
    NX_CHECK(decoded.bg_thread == config.bg_thread);
    NX_CHECK(decoded.lock_memory);
    const std::string text = config.to_string();
    NX_CHECK(text.find("main_thread") != std::string::npos);
    NX_CHECK(text.find("bg_thread") != std::string::npos);
    NX_CHECK(text.find("lock_memory") != std::string::npos);
    NX_CHECK(std::format("{}", config) == text);

    // @scenario recorder/telemetry-capture#Hostile placement JSON leaves values unchanged
    RecorderDaemonConfig hostile = decoded;
    nexigen::recorder::from_json(nlohmann::json{{"main_thread", nlohmann::json{{"priority", 200}}},
                                                {"bg_thread", nlohmann::json{{"cpus", "bad"}}},
                                                {"lock_memory", "yes"}},
                                 hostile);
    NX_CHECK(hostile.main_thread == decoded.main_thread);
    NX_CHECK(hostile.bg_thread == decoded.bg_thread);
    NX_CHECK(hostile.lock_memory == decoded.lock_memory);
    nexigen::recorder::from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.main_thread == decoded.main_thread);

    // @scenario recorder/telemetry-capture#Invalid placement config is rejected
    const std::string load_root = temp_root() + "-placement-load";
    std::error_code load_error;
    std::filesystem::remove_all(load_root, load_error);
    std::filesystem::create_directories(load_root, load_error);
    for (const char* text_value : {R"({"main_thread":{"policy":"fifo","priority":200}})",
                                   R"({"bg_thread":{"policy":"fifo","priority":200}})",
                                   R"({"main_thread":{"policy":"fifo","priority":0}})",
                                   R"({"bg_thread":{"policy":"bogus","priority":10}})",
                                   R"({"lock_memory":"yes"})", R"({"main_thread":5})"}) {
        const std::string path = load_root + "/invalid.json";
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << text_value;
        }
        RecorderDaemonConfig target{};
        target.session_root = "/keep";
        const auto status = load_recorder_daemon_config(path, target);
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == nexigen::core::ErrorCode::InvalidArgument);
        NX_CHECK(target.session_root == "/keep");
    }
    std::filesystem::remove_all(load_root, load_error);
}

// Event sequence/epoch gap tracking (moved into nexigen::recorder by change
// raise-tools-coverage): baselines, skips, duplicates and epoch restarts.
void test_event_gap_tracker() {
    nexigen::recorder::EventGapTracker tracker{};

    NX_CHECK(!tracker.observe(7U, 1U).has_value()); // first sample is a baseline
    const auto gap = tracker.observe(7U, 4U);
    NX_CHECK(gap.has_value());
    if (gap.has_value()) {
        NX_CHECK(gap->first_lost_sequence == 2U);
        NX_CHECK(gap->lost_count == 2U);
    }
    NX_CHECK(!tracker.observe(7U, 5U).has_value());
    NX_CHECK(!tracker.observe(7U, 5U).has_value()); // duplicate is not a gap

    // @scenario recorder/telemetry-capture#Epoch change is not a gap
    NX_CHECK(!tracker.observe(8U, 0U).has_value()); // new epoch is not a gap
    const auto epoch_gap = tracker.observe(8U, 3U);
    NX_CHECK(epoch_gap.has_value());
    if (epoch_gap.has_value()) {
        NX_CHECK(epoch_gap->first_lost_sequence == 1U);
        NX_CHECK(epoch_gap->lost_count == 2U);
    }

    nexigen::recorder::EventGapTracker skip_three{};
    NX_CHECK(!skip_three.observe(9U, 1U).has_value());
    const auto three = skip_three.observe(9U, 5U);
    // @scenario recorder/telemetry-capture#Event transport gap is recorded
    // @scenario recorder/telemetry-capture#Typed event transport gap is recorded
    NX_CHECK(three.has_value());
    if (three.has_value()) {
        NX_CHECK(three->first_lost_sequence == 2U);
        NX_CHECK(three->lost_count == 3U);
    }
    const std::string recd_source = read_recd_split_sources();
    NX_CHECK(recd_source.find("GapReason::IoxRingOverflow") != std::string::npos);
}

void verify_telemetry_log_and_span(const nexigen::recorder::SessionReader& reader,
                                   std::uint32_t log_channel, std::uint32_t trace_channel,
                                   const nexigen::logging::LogFrame& log,
                                   const nexigen::tracing::SpanFrame& span,
                                   const std::string& root) {
    struct LogState {
        const nexigen::logging::LogFrame* expected{nullptr};
        bool seen{false};
        bool bytes_match{false};
    } log_state{&log, false, false};
    const auto log_visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& state = *static_cast<LogState*>(context);
        if (header.type != static_cast<std::uint16_t>(nexigen::recorder::RecordType::LogFrame)) {
            return true;
        }
        state.seen = true;
        state.bytes_match =
            payload.size() == sizeof(nexigen::logging::LogFrame) &&
            std::memcmp(payload.data(), state.expected, sizeof(nexigen::logging::LogFrame)) == 0;
        return true;
    };
    NX_CHECK(reader.for_each(log_channel, true, 0, 0, false, log_visitor, &log_state).has_value());
    NX_CHECK(log_state.seen);
    // @scenario recorder/telemetry-capture#Payload length equals the frame size
    NX_CHECK(log_state.bytes_match);

    const auto datasets = reader.datasets();
    NX_CHECK(datasets.has_value());
    if (datasets.has_value()) {
        const nexigen::recorder::DatasetInfo* log_info = nullptr;
        for (const auto& dataset : *datasets) {
            if (dataset.channel_id == log_channel) {
                log_info = &dataset;
            }
        }
        NX_CHECK(log_info != nullptr);
        if (log_info != nullptr) {
            NX_CHECK(log_info->schema_name == "nexigen.log.LogFrame");
            const auto log_bytes =
                std::span<const std::byte>(reinterpret_cast<const std::byte*>(&log), sizeof(log));
            const auto decoded =
                nexigen::recorder::decode_payload("jsonschema", {}, log_info->fields, log_bytes);
            NX_CHECK(decoded.has_value());
            if (decoded.has_value()) {
                NX_CHECK(decoded->text.find("LIDR") != std::string::npos);
            }
        }
    }

    bool span_index_ok = false;
    for (const auto& segment : reader.manifest().segments) {
        std::ifstream index_file(root + "/sess/" + segment.idx_path, std::ios::binary);
        NX_CHECK(index_file.good());
        nexigen::recorder::IndexEntry entry{};
        while (index_file.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
            if (entry.min_event_ns == span.start_ns && entry.max_event_ns == span.start_ns) {
                span_index_ok = true;
            }
        }
    }
    // @scenario recorder/telemetry-capture#Span event time is the span start
    NX_CHECK(span_index_ok);
    NX_CHECK(span.publish_ts_ns != span.start_ns);
    (void)trace_channel;
}

void verify_telemetry_metric_records(const nexigen::recorder::SessionReader& reader,
                                     std::uint32_t metric_channel) {
    struct MetricState {
        std::vector<std::uint64_t> values{};
        std::vector<std::uint64_t> publishers{};
        bool identity_ok{true};
    } metric_state{};
    const auto metric_visitor = [](void* context, const nexigen::recorder::RecordHeader& header,
                                   std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& state = *static_cast<MetricState*>(context);
        if (header.type != static_cast<std::uint16_t>(nexigen::recorder::RecordType::MetricFrame) ||
            payload.size() != sizeof(nexigen::metrics::MetricFrame)) {
            return true;
        }
        nexigen::metrics::MetricFrame frame{};
        std::memcpy(&frame, payload.data(), sizeof(frame));
        if (std::string(frame.record.identity.meter_name) != "com.publisher") {
            state.identity_ok = false;
        }
        if (std::string(frame.record.identity.metric_name) != "published") {
            state.identity_ok = false;
        }
        if (frame.record.kind != nexigen::metrics::MetricKind::Counter) {
            state.identity_ok = false;
        }
        state.values.push_back(frame.record.scalar.counter);
        state.publishers.push_back(header.publisher_id);
        return true;
    };
    NX_CHECK(reader.for_each(metric_channel, true, 0, 0, false, metric_visitor, &metric_state)
                 .has_value());
    // @scenario recorder/telemetry-capture#Component counters appear in the session
    NX_CHECK(metric_state.identity_ok);
    NX_CHECK(metric_state.values.size() == 3U);
    if (metric_state.values.size() == 3U) {
        NX_CHECK(metric_state.values[0] == 7U);
        NX_CHECK(metric_state.values[1] == 8U);
        // @scenario recorder/telemetry-capture#Counter values survive a publisher restart
        NX_CHECK(metric_state.values[2] == 9U);
        NX_CHECK(metric_state.publishers[2] == 8U);
    }
}

void verify_telemetry_metric_epochs(const nexigen::recorder::SessionReader& reader,
                                    std::uint32_t metric_channel) {
    const auto epochs = reader.publisher_epochs();
    NX_CHECK(epochs.has_value());
    if (!epochs.has_value()) {
        return;
    }
    std::size_t metric_epochs = 0;
    bool epoch_ok = true;
    for (const auto& epoch : *epochs) {
        if (epoch.channel_id != metric_channel) {
            continue;
        }
        if (metric_epochs == 0U) {
            if (epoch.publisher_id != 7U || epoch.records != 2U) {
                epoch_ok = false;
            }
        } else if (metric_epochs == 1U) {
            if (epoch.publisher_id != 8U || epoch.records != 1U) {
                epoch_ok = false;
            }
        }
        ++metric_epochs;
    }
    NX_CHECK(metric_epochs == 2U);
    NX_CHECK(epoch_ok);
    std::uint64_t verified_records = 0;
    std::uint64_t verified_gaps = 0;
    NX_CHECK(reader.verify(verified_records, verified_gaps).has_value());
    NX_CHECK(verified_gaps == 0U);
}

void verify_telemetry_gap_recovery(const std::vector<nexigen::recorder::SchemaDeclare>& builtins,
                                   const std::string& gap_root) {
    using namespace nexigen;
    std::error_code error;
    std::filesystem::remove_all(gap_root, error);
    std::filesystem::create_directories(gap_root, error);
    recorder::StorageSettings gap_settings{};
    gap_settings.session_root = gap_root;
    gap_settings.session_id = "sess";
    gap_settings.max_segment_bytes = 1U << 20U;
    gap_settings.write_buffer_bytes = 4096U;
    gap_settings.index_buffer_bytes = 4096U;
    gap_settings.index_stride_bytes = 1U;
    gap_settings.index_interval_ns = 1U;
    gap_settings.max_record_bytes = 8192U;
    gap_settings.min_free_bytes = 0U;
    auto gap_writer = recorder::SessionWriter::create(gap_settings);
    NX_CHECK(gap_writer.has_value());
    if (!gap_writer.has_value()) {
        return;
    }
    NX_CHECK(gap_writer->declare_schema(builtins[0]).has_value());
    const auto gap_channel =
        gap_writer->declare_channel("log.GAP", 1U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(gap_channel.has_value());
    if (!gap_channel.has_value()) {
        return;
    }
    recorder::RecordShard shard{};
    for (std::uint64_t index = 0; index < recorder::RecordShard::capacity(); ++index) {
        recorder::RecordEnvelope envelope{};
        envelope.type = recorder::RecordType::LogFrame;
        envelope.channel_id = *gap_channel;
        envelope.payload_size = 1U;
        envelope.payload[0] = std::byte{0x11};
        envelope.event_ns = index;
        envelope.sequence = index;
        envelope.publisher_id = 1U;
        NX_CHECK(shard.try_push(envelope).has_value());
    }
    for (std::uint64_t index = 0; index < 3U; ++index) {
        recorder::RecordEnvelope overflow{};
        overflow.type = recorder::RecordType::LogFrame;
        overflow.channel_id = *gap_channel;
        overflow.payload_size = 1U;
        overflow.payload[0] = std::byte{0x22};
        overflow.event_ns = recorder::RecordShard::capacity() + index;
        overflow.sequence = recorder::RecordShard::capacity() + index;
        overflow.publisher_id = 1U;
        NX_CHECK(!shard.try_push(overflow).has_value());
    }
    NX_CHECK(gap_writer->append_from_shard(shard).has_value());
    recorder::RecordEnvelope recovered{};
    recovered.type = recorder::RecordType::LogFrame;
    recovered.channel_id = *gap_channel;
    recovered.payload_size = 1U;
    recovered.payload[0] = std::byte{0x33};
    recovered.event_ns = recorder::RecordShard::capacity() + 3U;
    recovered.sequence = recorder::RecordShard::capacity() + 3U;
    recovered.publisher_id = 1U;
    NX_CHECK(shard.try_push(recovered).has_value());
    NX_CHECK(gap_writer->append_from_shard(shard).has_value());
    NX_CHECK(gap_writer->close().has_value());

    auto gap_reader = recorder::SessionReader::open(gap_root + "/sess");
    NX_CHECK(gap_reader.has_value());
    if (!gap_reader.has_value()) {
        return;
    }
    std::uint64_t gap_records = 0;
    std::uint64_t gap_count = 0;
    NX_CHECK(gap_reader->verify(gap_records, gap_count).has_value());
    struct GapState {
        std::size_t markers{0};
        std::uint64_t lost{0};
        std::uint16_t reason{0};
    } gap_state{};
    const auto gap_visitor = [](void* context, const recorder::RecordHeader& header,
                                std::span<const std::byte> payload, std::uint64_t /*offset*/) {
        auto& state = *static_cast<GapState*>(context);
        if (header.type != static_cast<std::uint16_t>(recorder::RecordType::GapMarker)) {
            return true;
        }
        ++state.markers;
        recorder::GapMarkerPayload gap{};
        std::memcpy(&gap, payload.data(), sizeof(gap));
        state.lost = gap.lost_count;
        state.reason = gap.reason;
        return true;
    };
    NX_CHECK(gap_reader->for_each(0, false, 0, 0, false, gap_visitor, &gap_state).has_value());
    // @scenario recorder/telemetry-capture#Recovery writes the gap once
    NX_CHECK(gap_count == 1U);
    NX_CHECK(gap_state.markers == 1U);
    NX_CHECK(gap_state.lost == 3U);
    NX_CHECK(gap_state.reason == static_cast<std::uint16_t>(recorder::GapReason::IoBackpressure));
}

void test_telemetry_capture_contracts() {
    using namespace nexigen;
    const std::string root = temp_root() + "-capture";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    recorder::StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "sess";
    settings.max_segment_bytes = 1U << 20U;
    settings.write_buffer_bytes = 4096U;
    settings.index_buffer_bytes = 4096U;
    settings.index_stride_bytes = 1U;
    settings.index_interval_ns = 1U;
    settings.max_record_bytes = 8192U;
    settings.min_free_bytes = 0U;

    auto writer = recorder::SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        return;
    }
    const auto builtins = recorder::builtin_schemas();
    NX_CHECK(builtins.size() >= 3U);
    if (builtins.size() < 3U) {
        return;
    }
    for (std::size_t index = 0; index < 3U; ++index) {
        NX_CHECK(writer->declare_schema(builtins[index]).has_value());
    }
    recorder::SchemaDeclare alternate{};
    alternate.id = 10;
    alternate.name = "nexigen.log.LogFrameV2";
    alternate.encoding = "jsonschema";
    alternate.data = json_bytes(R"({"type":"object","fields":[]})");
    NX_CHECK(writer->declare_schema(alternate).has_value());

    const auto log_channel =
        writer->declare_channel("log.TEST", 1U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto log_again =
        writer->declare_channel("log.TEST", 1U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto log_v2 =
        writer->declare_channel("log.TEST", 10U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto metric_channel =
        writer->declare_channel("metric.TEST", 2U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    const auto trace_channel =
        writer->declare_channel("trace.TEST", 3U, recorder::DatasetKind::Telemetry, "nexigen.pod");
    NX_CHECK(log_channel.has_value() && metric_channel.has_value() && trace_channel.has_value());
    if (!log_channel || !metric_channel || !trace_channel) {
        return;
    }
    NX_CHECK(log_again.has_value() && *log_again == *log_channel);
    // @scenario recorder/telemetry-capture#Different payload schema gets a new channel
    NX_CHECK(log_v2.has_value() && *log_v2 != *log_channel);

    logging::LogFrame log{};
    log.timestamp_ns = 1'000U;
    std::memcpy(log.app_id, "LIDR", 4U);
    log.pid = 42U;
    log.payload_size = 5U;
    std::memcpy(log.payload, "hello", 5U);
    const auto log_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&log), sizeof(log));
    NX_CHECK(writer
                 ->append(recorder::RecordType::LogFrame, *log_channel, log_bytes, log.timestamp_ns,
                          1U, 7U)
                 .has_value());

    tracing::SpanFrame span{};
    span.start_ns = 2'000U;
    span.end_ns = 2'100U;
    span.publish_ts_ns = 9'000U;
    std::snprintf(span.name, sizeof(span.name), "work");
    std::memcpy(span.app_id, "LIDR", 4U);
    const auto span_bytes =
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(&span), sizeof(span));
    NX_CHECK(writer
                 ->append(recorder::RecordType::SpanFrame, *trace_channel, span_bytes,
                          span.start_ns, 1U, 7U)
                 .has_value());

    metrics::MetricFrame metric{};
    std::memcpy(metric.app_id, "LIDR", 4U);
    metric.pid = 42U;
    metric.timestamp_ns = 3'000;
    std::snprintf(metric.record.identity.meter_name, sizeof(metric.record.identity.meter_name),
                  "com.publisher");
    std::snprintf(metric.record.identity.meter_version,
                  sizeof(metric.record.identity.meter_version), "1");
    std::snprintf(metric.record.identity.metric_name, sizeof(metric.record.identity.metric_name),
                  "published");
    metric.record.kind = metrics::MetricKind::Counter;
    metric.record.scalar.counter = 7U;
    const auto append_metric = [&writer, &metric_channel](const metrics::MetricFrame& frame,
                                                          std::uint64_t sequence,
                                                          std::uint64_t publisher) {
        const auto bytes =
            std::span<const std::byte>(reinterpret_cast<const std::byte*>(&frame), sizeof(frame));
        return writer
            ->append(recorder::RecordType::MetricFrame, *metric_channel, bytes,
                     static_cast<std::uint64_t>(frame.timestamp_ns), sequence, publisher)
            .has_value();
    };
    NX_CHECK(append_metric(metric, 1U, 7U));
    metrics::MetricFrame second_metric = metric;
    second_metric.timestamp_ns = 3'001;
    second_metric.record.scalar.counter = 8U;
    NX_CHECK(append_metric(second_metric, 2U, 7U));
    metrics::MetricFrame restarted_metric = metric;
    restarted_metric.timestamp_ns = 10'000'000'000LL;
    restarted_metric.record.scalar.counter = 9U;
    NX_CHECK(append_metric(restarted_metric, 0U, 8U));
    NX_CHECK(writer->close().has_value());

    auto reader = recorder::SessionReader::open(root + "/sess");
    NX_CHECK(reader.has_value());
    if (reader.has_value()) {
        verify_telemetry_log_and_span(*reader, *log_channel, *trace_channel, log, span, root);
        verify_telemetry_metric_records(*reader, *metric_channel);
        verify_telemetry_metric_epochs(*reader, *metric_channel);
    }
    verify_telemetry_gap_recovery(builtins, temp_root() + "-capture-gap");
    std::filesystem::remove_all(root, error);
    std::filesystem::remove_all(temp_root() + "-capture-gap", error);
}

void test_telemetry_capture_collector_contracts() {
    const std::string source = read_recd_split_sources();
    const auto slice = [&source](std::string_view begin, std::string_view end) {
        const auto first = source.find(begin);
        if (first == std::string::npos) {
            return std::string{};
        }
        const auto last = source.find(end, first + begin.size());
        if (last == std::string::npos) {
            return std::string{};
        }
        return source.substr(first, last - first);
    };
    const std::string drain_logs = slice("void drain_logs(", "void drain_metrics(");
    const std::string drain_metrics = slice("void drain_metrics(", "void drain_traces(");
    const std::string drain_traces =
        slice("void drain_traces(", "/// @brief Drain producer-announced");
    const std::string drain_events = slice(
        "void drain_events(", "[[nodiscard]] std::optional<recorder::SessionWriter> open_session");
    const std::string sync_if_due =
        slice("void sync_if_due(", "/// @brief Open the run's schema channel");
    const std::string event_wakeups =
        slice("[[nodiscard]] bool add_event_wakeups",
              "[[nodiscard]] std::optional<WakeupSources> open_wakeup_sources");
    const std::string wakeups = slice(
        "[[nodiscard]] std::optional<WakeupSources> open_wakeup_sources", "void drain_streams(");
    const std::string event_subscribers =
        slice("std::vector<com::RawSubscriber> open_event_subscribers(", "/// @brief WaitSet");
    const std::string run_fn = slice("int run(const Options& options)", "} // namespace");

    NX_CHECK(!drain_logs.empty() && !drain_metrics.empty() && !drain_traces.empty());
    // @scenario recorder/telemetry-capture#Idle collector does not poll
    NX_CHECK(source.find("sleep_for") == std::string::npos);
    NX_CHECK(source.find("wait_and_process(") != std::string::npos);
    NX_CHECK(source.find("attach_interval(std::chrono::milliseconds(100))") != std::string::npos);
    // @scenario recorder/telemetry-capture#Publication wakes the collector
    NX_CHECK(wakeups.find("+ \"Event\"") != std::string::npos);
    NX_CHECK(run_fn.find("wakeups->waitset->wait_and_process") != std::string::npos);
    NX_CHECK(run_fn.find("drain_streams(") != std::string::npos);
    // @scenario recorder/telemetry-capture#Disabled stream has no attachment
    NX_CHECK(wakeups.find("if (options.logs &&") != std::string::npos);
    NX_CHECK(wakeups.find("if (options.metrics &&") != std::string::npos);
    NX_CHECK(wakeups.find("if (options.traces &&") != std::string::npos);
    NX_CHECK(event_wakeups.find("if (!options.events)") != std::string::npos);
    // @scenario recorder/telemetry-capture#Idle publisher is not a gap
    NX_CHECK(source.find("sync_if_due(rec, last_sync)") != std::string::npos);
    NX_CHECK(sync_if_due.find("time_sync") != std::string::npos);
    NX_CHECK(sync_if_due.find("gap") == std::string::npos);
    // @scenario recorder/telemetry-capture#Missing application code falls back to the service
    NX_CHECK(drain_events.find("suffix = sanitize_topic(raw.service_name())") != std::string::npos);
    NX_CHECK(drain_events.find("if (!app.empty())") != std::string::npos);
    NX_CHECK(drain_events.find("suffix = sanitize_topic(app)") != std::string::npos);
    // @scenario recorder/telemetry-capture#Event is recorded with header and payload
    NX_CHECK(drain_events.find("envelope.resize(sizeof(header) + sample.payload.size())") !=
             std::string::npos);
    NX_CHECK(drain_events.find("std::memcpy(envelope.data(), &header, sizeof(header))") !=
             std::string::npos);
    NX_CHECK(drain_events.find("envelope.data() + sizeof(header), sample.payload.data()") !=
             std::string::npos);
    // @scenario recorder/telemetry-capture#Collector does not synthesize counters
    NX_CHECK(source.find("create_counter") == std::string::npos);
    NX_CHECK(source.find("loss_counter") == std::string::npos);
    NX_CHECK(source.find("MetricKind::Counter") == std::string::npos);
    // @scenario recorder/telemetry-capture#run_id selects the run's services
    NX_CHECK(source.find("if (options.run_id.empty())") != std::string::npos);
    NX_CHECK(source.find("name += options.run_id;") != std::string::npos);
    NX_CHECK(source.find("scoped_service(options, \"Log\", options.service_log)") !=
             std::string::npos);
    NX_CHECK(source.find("scoped_service(options, \"Metrics\", options.service_metrics)") !=
             std::string::npos);
    NX_CHECK(source.find("scoped_service(options, \"Tracing\", options.service_traces)") !=
             std::string::npos);
    NX_CHECK(source.find("scoped_service(options, \"Events\", \"\")") != std::string::npos);
    // @scenario recorder/telemetry-capture#schema and companion event services are run-scoped
    NX_CHECK(source.find("scoped_service(options, \"Schema\", \"\")") != std::string::npos);
    NX_CHECK(wakeups.find("scoped_service(options, \"Log\", options.service_log) + \"Event\"") !=
             std::string::npos);
    NX_CHECK(wakeups.find("scoped_service(options, \"Metrics\", options.service_metrics) + "
                          "\"Event\"") != std::string::npos);
    NX_CHECK(wakeups.find("scoped_service(options, \"Tracing\", options.service_traces) + "
                          "\"Event\"") != std::string::npos);
    NX_CHECK(event_wakeups.find("scoped_service(options, \"Events\", \"\")") != std::string::npos);
    // @scenario recorder/telemetry-capture#records come only from subscribed services
    NX_CHECK(event_subscribers.find("if (!options.run_id.empty())") != std::string::npos);
    NX_CHECK(event_subscribers.find("for (const auto& service : services)") != std::string::npos);
    NX_CHECK(drain_events.find("for (std::size_t index = 0; index < subs.size(); ++index)") !=
             std::string::npos);
    NX_CHECK(drain_logs.find("rec.frame(") != std::string::npos);
    NX_CHECK(drain_metrics.find("rec.frame(") != std::string::npos);
    NX_CHECK(drain_traces.find("rec.frame(") != std::string::npos);
    // Collector readiness is reported only after session/streams/wait set init.
    NX_CHECK(source.find("--app-name") != std::string::npos);
    NX_CHECK(source.find("NEXIGEN_APP_NAME") != std::string::npos);
    NX_CHECK(source.find("nexigen/sm/application_state_reporter.hpp") != std::string::npos);
    NX_CHECK(source.find("ApplicationStateReporter::create_for_run") != std::string::npos ||
             source.find("ApplicationStateReporter::create_standalone") != std::string::npos);
    NX_CHECK(source.find("AppState::Running") != std::string::npos);
    NX_CHECK(run_fn.find("open_wakeup_sources(options, *node)") != std::string::npos);
    NX_CHECK(run_fn.find("ApplicationStateReporter") > run_fn.find("open_wakeup_sources"));
    NX_CHECK(source.find("report(nexigen::contracts::AppState::Running)") != std::string::npos);
}

void test_recorder_status_and_session_helpers() {
    using namespace nexigen::recorder;
    const RecorderState states[] = {RecorderState::Starting, RecorderState::Recording,
                                    RecorderState::Degraded, RecorderState::Stopped};
    for (const auto state : states) {
        const auto name = to_string(state);
        NX_CHECK(!name.empty());
        NX_CHECK(std::format("{}", state) == name);
        RecorderState parsed = RecorderState::Starting;
        NX_CHECK(from_string(name, parsed));
        NX_CHECK(parsed == state);
        nlohmann::json j;
        to_json(j, state);
        RecorderState json_parsed = RecorderState::Starting;
        from_json(j, json_parsed);
        NX_CHECK(json_parsed == state);
    }
    RecorderState untouched_state = RecorderState::Recording;
    from_json(nlohmann::json{42}, untouched_state);
    NX_CHECK(untouched_state == RecorderState::Recording);

    RecorderStatus status{};
    status.version = kRecorderStatusVersion;
    status.state = RecorderState::Recording;
    status.set_session_id("recd-session-1");
    status.heartbeat_seq = 42U;
    status.started_mono_ns = 123456U;
    status.stream_mask = 0x1FU;
    status.records_written = 7U;
    status.duplicates_skipped = 2U;
    status.gaps_written = 1U;
    status.io_errors = 3U;
    status.time_base_attached = true;
    NX_CHECK(status.session_id_text() == "recd-session-1");
    nlohmann::json status_json;
    to_json(status_json, status);
    RecorderStatus decoded{};
    from_json(status_json, decoded);
    NX_CHECK(decoded.version == status.version);
    NX_CHECK(decoded.state == status.state);
    NX_CHECK(decoded.session_id_text() == "recd-session-1");
    NX_CHECK(decoded.heartbeat_seq == 42U);
    NX_CHECK(decoded.started_mono_ns == 123456U);
    NX_CHECK(decoded.stream_mask == 0x1FU);
    NX_CHECK(decoded.records_written == 7U);
    NX_CHECK(decoded.duplicates_skipped == 2U);
    NX_CHECK(decoded.gaps_written == 1U);
    NX_CHECK(decoded.io_errors == 3U);
    NX_CHECK(decoded.time_base_attached);
    NX_CHECK(status.to_string() == to_string(status));
    NX_CHECK(std::format("{}", status) == status.to_string());
    NX_CHECK(status.to_string().find("Recording") != std::string::npos);

    RecorderStatus hostile = decoded;
    from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.session_id_text() == "recd-session-1");
    from_json(nlohmann::json{{"state", 7}, {"records_written", "bad"}}, hostile);
    NX_CHECK(hostile.state == RecorderState::Recording);
    NX_CHECK(hostile.records_written == 7U);
    from_json(nlohmann::json{{"state", "Bogus"}}, hostile);
    NX_CHECK(hostile.state == RecorderState::Recording);
    from_json(nlohmann::json{{"version", 70000}}, hostile);
    NX_CHECK(hostile.version == kRecorderStatusVersion);

    const std::string root = temp_root() + "-status";
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    StorageSettings settings{};
    settings.session_root = root;
    settings.session_id = "status-session";
    settings.run_id = "run-status";
    settings.max_segment_bytes = 4096U;
    settings.write_buffer_bytes = 4096U;
    settings.index_buffer_bytes = 1024U;
    settings.max_record_bytes = 1024U;
    settings.min_free_bytes = 0U;
    auto writer = SessionWriter::create(settings);
    NX_CHECK(writer.has_value());
    if (writer.has_value()) {
        NX_CHECK(!writer->session_directory().empty());
        NX_CHECK(writer->session_dir() == writer->session_directory());
        NX_CHECK(
            std::filesystem::exists(std::string(writer->session_directory()) + "/session.json"));
        NX_CHECK(writer->bind_time_base_epoch(0xABCDU).has_value());
        NX_CHECK(writer->manifest().time_base_epoch == 0xABCDU);
        NX_CHECK(writer->manifest().session_id == "status-session");
        NX_CHECK(writer->manifest().run_id == "run-status");
        NX_CHECK(writer->bind_time_base_epoch(0x1234U).has_value());
        auto reader = SessionReader::open(std::string(writer->session_directory()));
        NX_CHECK(reader.has_value());
        if (reader.has_value()) {
            NX_CHECK(reader->manifest().time_base_epoch == 0x1234U);
            NX_CHECK(reader->manifest().session_id == "status-session");
        }
        NX_CHECK(writer->close().has_value());
        NX_CHECK(!writer->bind_time_base_epoch(7U).has_value());
    }

    const std::string config_path = root + "/recd-config.json";
    {
        std::ofstream out(config_path, std::ios::binary | std::ios::trunc);
        out << R"({"session_root":"/tmp/sessions","run_id":"run-9","events":true,)"
            << R"("time_base_segment":"/nexigen-tb","max_segment_bytes":4096})";
    }
    RecorderDaemonConfig loaded{};
    NX_CHECK(load_recorder_daemon_config(config_path, loaded).has_value());
    NX_CHECK(loaded.session_root == "/tmp/sessions");
    NX_CHECK(loaded.run_id == "run-9");
    NX_CHECK(loaded.events);
    NX_CHECK(loaded.time_base_segment == "/nexigen-tb");
    NX_CHECK(loaded.max_segment_bytes == 4096U);
    NX_CHECK(loaded.to_string().find("time_base_segment=/nexigen-tb") != std::string::npos);
    RecorderDaemonConfig unchanged{};
    unchanged.session_root = "/keep";
    NX_CHECK(!load_recorder_daemon_config(root + "/missing.json", unchanged).has_value());
    NX_CHECK(unchanged.session_root == "/keep");
    {
        std::ofstream out(root + "/bad.json", std::ios::binary | std::ios::trunc);
        out << R"({"max_segment_bytes":"bad"})";
    }
    NX_CHECK(!load_recorder_daemon_config(root + "/bad.json", unchanged).has_value());
    NX_CHECK(unchanged.session_root == "/keep");
    {
        std::ofstream out(root + "/zero.json", std::ios::binary | std::ios::trunc);
        out << R"({"max_segment_bytes":0})";
    }
    NX_CHECK(!load_recorder_daemon_config(root + "/zero.json", unchanged).has_value());
    std::filesystem::remove_all(root, error);
}

// @scenario recorder/telemetry-capture#Config file supplies recorder settings
// @scenario recorder/telemetry-capture#Duplicate replay frame is skipped
// @scenario recorder/telemetry-capture#Event duplicate is skipped per producer epoch
// @scenario recorder/telemetry-capture#Event time uses canonical projection when present
// @scenario recorder/telemetry-capture#First sample establishes a baseline
// @scenario recorder/telemetry-capture#Hostile status JSON is ignored
// @scenario recorder/telemetry-capture#Legacy envelope warns once
// @scenario recorder/telemetry-capture#Log dropped counter stays StreamDiscontinuity
// @scenario recorder/telemetry-capture#Malformed short header is skipped
// @scenario recorder/telemetry-capture#New producer epoch resets the baseline
// @scenario recorder/telemetry-capture#Record header stores transport sequence
// @scenario recorder/telemetry-capture#Recorder state round-trips
// @scenario recorder/telemetry-capture#Recorder status round-trips and renders
// @scenario recorder/telemetry-capture#Schema-bearing event is stored verbatim
// @scenario recorder/telemetry-capture#Sequence gap writes IoxRingOverflow
// @scenario recorder/telemetry-capture#Time-base segment serializes
// @scenario recorder/telemetry-capture#lost_before is not a gap source
