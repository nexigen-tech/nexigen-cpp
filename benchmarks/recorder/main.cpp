// nexigen storage-format benchmark — CLI runner.
#include "bench_types.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "custom_writer.hpp"
#include "mcap_adapter.hpp"
#include "metrics.hpp"
#include "payload_blob.hpp"
#include "run_common.hpp"
#include "sink.hpp"
#include "video_writer.hpp"

#if defined(NEXIGEN_BENCH_HAS_COM)
#include "publish_bench.hpp"
#endif

namespace nexigen::bench {

namespace {

constexpr std::uint64_t kVideoFrameBytes = 128U * 1024U;

[[nodiscard]] std::string path_join(const std::string& directory, const std::string& name) {
    if (!directory.empty() && directory.back() == '/') {
        return directory + name;
    }
    return directory + "/" + name;
}

[[nodiscard]] std::string workload_tag(const WorkloadSpec& spec) {
    return std::string(spec.name);
}

[[nodiscard]] std::uint64_t message_count(const WorkloadSpec& spec, double seconds) noexcept {
    if (spec.video) {
        return 0;
    }
    return static_cast<std::uint64_t>(static_cast<double>(spec.rate_hz) * seconds);
}

[[nodiscard]] std::uint64_t video_rate_mb(Workload workload) noexcept {
    switch (workload) {
        case Workload::Video50:  return 50;
        case Workload::Video100: return 100;
        case Workload::Video200: return 200;
        default:                 return 0;
    }
}

[[nodiscard]] std::uint64_t video_frames(const WorkloadSpec& spec, double seconds) noexcept {
    if (spec.id == Workload::VideoFullHd16) {
        const std::uint64_t frames =
            static_cast<std::uint64_t>(static_cast<double>(spec.rate_hz) * seconds);
        return frames == 0 ? 1 : frames;
    }
    const std::uint64_t mb_per_second = video_rate_mb(spec.id);
    const std::uint64_t target_bytes =
        static_cast<std::uint64_t>(static_cast<double>(mb_per_second) * 1'000'000.0 * seconds);
    const std::uint64_t frames = target_bytes / kVideoFrameBytes;
    return frames == 0 ? 1 : frames;
}

[[nodiscard]] std::uint64_t video_timestamp(std::uint64_t frame,
                                            const WorkloadSpec& spec) noexcept {
    if (spec.rate_hz > 0) {
        return static_cast<std::uint64_t>(static_cast<double>(frame) * 1e9 /
                                          static_cast<double>(spec.rate_hz));
    }
    return frame * 1'000'000ULL;
}

[[nodiscard]] std::uint32_t low32(std::uint64_t value) noexcept {
    return static_cast<std::uint32_t>(value & 0xFFFFFFFFULL);
}

struct RunOutput {
    RunResult result{};
    bool write_failed{false};
};

[[nodiscard]] McapConfig mcap_config_for(const Options& options, std::string& crc_mode) {
    McapConfig config{};
    switch (options.mode) {
        case Mode::McapChunked256k:
            config = {.chunked = true,
                      .chunk_size = 256U * 1024U,
                      .no_message_index = false,
                      .no_summary = false,
                      .chunk_crc = true,
                      .data_crc = false};
            break;
        case Mode::McapChunked1m:
            config = {.chunked = true,
                      .chunk_size = 1024U * 1024U,
                      .no_message_index = false,
                      .no_summary = false,
                      .chunk_crc = true,
                      .data_crc = false};
            break;
        case Mode::McapUnchunked:
            config = {.chunked = false,
                      .chunk_size = 0,
                      .no_message_index = true,
                      .no_summary = false,
                      .chunk_crc = false,
                      .data_crc = false};
            break;
        case Mode::McapNoMessageIndex:
            config = {.chunked = true,
                      .chunk_size = 256U * 1024U,
                      .no_message_index = true,
                      .no_summary = false,
                      .chunk_crc = true,
                      .data_crc = false};
            break;
        case Mode::McapVideo:
            config = {.chunked = true,
                      .chunk_size = 1024U * 1024U,
                      .no_message_index = false,
                      .no_summary = false,
                      .chunk_crc = true,
                      .data_crc = false};
            break;
        default: config = {}; break;
    }
    if (config.chunked) {
        config.chunk_crc = !options.no_chunk_crc;
        crc_mode = config.chunk_crc ? "chunk-crc32" : "none";
    } else {
        crc_mode = "none";
    }
    return config;
}

[[nodiscard]] bool write_mcap_messages(McapBenchWriter& writer, const PayloadBlob& blob,
                                       const WorkloadSpec& spec, const TscClock& clock, bool video,
                                       std::uint64_t count, std::vector<std::uint64_t>& ticks) {
    for (std::uint64_t i = 0; i < count; ++i) {
        const std::size_t size = static_cast<std::size_t>(spec.payload_bytes);
        const auto payload = blob.window(i, size);
        const std::uint64_t event_ns =
            video ? video_timestamp(i, spec)
                  : static_cast<std::uint64_t>(static_cast<double>(i) * 1e9 /
                                               static_cast<double>(spec.rate_hz));
        const std::uint64_t start = clock.now();
        const bool ok = writer.write(payload.data(), payload.size(), low32(i), event_ns, event_ns);
        const std::uint64_t end = clock.now();
        ticks[i] = end - start;
        if (!ok) {
            return false;
        }
    }
    return true;
}

RunOutput run_mcap(const Options& options, const WorkloadSpec& spec, std::uint32_t iteration,
                   const PayloadBlob& blob, const TscClock& clock, double overhead_ns) {
    RunOutput output{};
    std::string crc_mode;
    const McapConfig config = mcap_config_for(options, crc_mode);
    detail::init_result(output.result, options, spec, iteration, crc_mode);

    CountingSink counting{};
    FileSink file{};
    Sink* sink = &counting;
    std::string path;
    if (options.sink == SinkKind::File) {
        path = path_join(options.out_directory, "mcap-" + workload_tag(spec) + "-" +
                                                    std::string(mode_spec(options.mode).name) +
                                                    "-" + std::to_string(iteration) + ".mcap");
    }
    if (!detail::open_sink(options, path, file, counting, sink)) {
        output.write_failed = true;
        return output;
    }

    auto writer = McapBenchWriter::create(*sink, config);
    if (!writer.has_value()) {
        output.write_failed = true;
        return output;
    }

    const bool video = spec.video;
    const std::uint64_t count =
        video ? video_frames(spec, options.seconds) : message_count(spec, options.seconds);
    std::vector<std::uint64_t> ticks(count);
    const detail::Measurement begin = detail::measure();

    if (!write_mcap_messages(**writer, blob, spec, clock, video, count, ticks)) {
        output.write_failed = true;
    }

    if (!(*writer)->close()) {
        output.write_failed = true;
    }
    const detail::Measurement end = detail::measure();

    output.result.messages = (*writer)->stats().messages;
    output.result.bytes = (*writer)->stats().bytes;
    detail::finalize_result(output.result, begin, end, ticks, clock, overhead_ns,
                            sink->bytes_written(), 0,
                            "mcap writer (schema/channel/message-index/statistics)");

    if (options.verify && !path.empty()) {
        const auto verify = verify_mcap(path);
        if (verify.has_value()) {
            output.result.verified =
                verify->messages == output.result.messages && verify->channels >= 1;
        }
    } else {
        output.result.verified = true;
    }

    detail::remove_artifact(options, path);
    return output;
}

struct CustomSinks {
    CountingSink counting_rec{};
    CountingSink counting_idx{};
    FileSink file_rec{};
    FileSink file_idx{};
    Sink* rec{&counting_rec};
    Sink* idx{&counting_idx};
    std::string rec_path{};
    std::string idx_path{};
};

[[nodiscard]] bool open_custom_sinks(const Options& options, const WorkloadSpec& spec,
                                     std::uint32_t iteration, CustomSinks& sinks) {
    if (options.sink != SinkKind::File) {
        return true;
    }
    const std::string base = "nxrec-" + workload_tag(spec) + "-" +
                             std::string(mode_spec(options.mode).name) + "-" +
                             std::to_string(iteration);
    sinks.rec_path = path_join(options.out_directory, base + ".nxrec");
    sinks.idx_path = path_join(options.out_directory, base + ".nxidx");
    if (!sinks.file_rec.open(sinks.rec_path) || !sinks.file_idx.open(sinks.idx_path)) {
        return false;
    }
    sinks.rec = &sinks.file_rec;
    sinks.idx = &sinks.file_idx;
    return true;
}

RunOutput run_custom(const Options& options, const WorkloadSpec& spec, std::uint32_t iteration,
                     const PayloadBlob& blob, const TscClock& clock, double overhead_ns) {
    RunOutput output{};
    detail::init_result(output.result, options, spec, iteration, "crc32c-per-record");

    CustomSinks sinks{};
    if (!open_custom_sinks(options, spec, iteration, sinks)) {
        output.write_failed = true;
        return output;
    }

    const std::size_t buffer_size =
        options.mode == Mode::NxrecBatched1m ? 1024U * 1024U : 64U * 1024U;
    CustomRecWriter writer(*sinks.rec, *sinks.idx, buffer_size, kIndexStride, kIndexIntervalNs);
    const std::uint64_t count = message_count(spec, options.seconds);
    std::vector<std::uint64_t> ticks(count);
    const detail::Measurement begin = detail::measure();

    for (std::uint64_t i = 0; i < count; ++i) {
        const auto payload = blob.window(i, static_cast<std::size_t>(spec.payload_bytes));
        const std::uint64_t event_ns = static_cast<std::uint64_t>(
            static_cast<double>(i) * 1e9 / static_cast<double>(spec.rate_hz));
        const std::uint64_t start = clock.now();
        writer.write(payload.data(), payload.size(), i, event_ns, event_ns);
        const std::uint64_t end = clock.now();
        ticks[i] = end - start;
    }
    writer.finish();
    const detail::Measurement end = detail::measure();

    output.write_failed = writer.failed();
    output.result.messages = writer.record_count();
    output.result.bytes = sinks.rec->bytes_written();
    detail::finalize_result(output.result, begin, end, ticks, clock, overhead_ns,
                            sinks.rec->bytes_written(), sinks.idx->bytes_written(),
                            "custom writer buffer/index");

    if (options.verify && options.sink == SinkKind::File) {
        const auto verify = verify_custom_rec(sinks.rec_path, sinks.idx_path);
        if (verify.has_value()) {
            output.result.verified = verify->messages == output.result.messages &&
                                     verify->header_crc_ok && verify->payload_crc_ok &&
                                     verify->index_ok;
        }
    } else {
        output.result.verified = true;
    }

    if (options.sink == SinkKind::File && !options.keep_files) {
        std::error_code error;
        std::filesystem::remove(sinks.rec_path, error);
        std::filesystem::remove(sinks.idx_path, error);
    }
    return output;
}

[[nodiscard]] bool all_aligned(const std::vector<std::uint64_t>& offsets) noexcept {
    for (const std::uint64_t offset : offsets) {
        if (offset % VideoWriter::kAlignment != 0U) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool nxvid_verified(const Options& options, const VideoWriter& writer,
                                  std::uint64_t count) {
    if (!options.verify) {
        return true;
    }
    if (!all_aligned(writer.offsets())) {
        return false;
    }
    if (writer.frame_count() != count) {
        return false;
    }
    return !options.video_crc || writer.crcs().size() == count;
}

RunOutput run_nxvid(const Options& options, const WorkloadSpec& spec, std::uint32_t iteration,
                    const PayloadBlob& blob, const TscClock& clock, double overhead_ns) {
    RunOutput output{};
    detail::init_result(output.result, options, spec, iteration,
                        options.video_crc ? "crc32c-per-frame" : "none");

    CountingSink counting{};
    FileSink file{};
    Sink* sink = &counting;
    std::string path;
    if (options.sink == SinkKind::File) {
        path = path_join(options.out_directory, "nxvid-" + workload_tag(spec) + "-" +
                                                    std::to_string(iteration) + ".nxvid");
    }
    if (!detail::open_sink(options, path, file, counting, sink)) {
        output.write_failed = true;
        return output;
    }

    VideoWriter writer(*sink);
    const std::uint64_t count = video_frames(spec, options.seconds);
    writer.reserve(static_cast<std::size_t>(count));
    std::vector<std::uint64_t> ticks(count);
    const detail::Measurement begin = detail::measure();

    for (std::uint64_t i = 0; i < count; ++i) {
        const auto payload = blob.window(i, static_cast<std::size_t>(spec.payload_bytes));
        const std::uint64_t start = clock.now();
        writer.write_frame(payload.data(), payload.size(), options.video_crc);
        const std::uint64_t end = clock.now();
        ticks[i] = end - start;
    }
    writer.finish();
    const detail::Measurement end = detail::measure();

    output.write_failed = writer.failed();
    output.result.messages = writer.frame_count();
    output.result.bytes = sink->bytes_written();
    detail::finalize_result(output.result, begin, end, ticks, clock, overhead_ns,
                            sink->bytes_written(), 0, "video frame bookkeeping");
    output.result.verified = nxvid_verified(options, writer, count);

    detail::remove_artifact(options, path);
    return output;
}

RunOutput run_one(const Options& options, const WorkloadSpec& spec, std::uint32_t iteration,
                  const PayloadBlob& blob, const TscClock& clock, double overhead_ns) {
    if (options.mode == Mode::NxvidVideo) {
        return run_nxvid(options, spec, iteration, blob, clock, overhead_ns);
    }
    if (options.mode == Mode::McapVideo) {
        return run_mcap(options, spec, iteration, blob, clock, overhead_ns);
    }
    if (options.mode == Mode::NxrecBatched64k || options.mode == Mode::NxrecBatched1m) {
        return run_custom(options, spec, iteration, blob, clock, overhead_ns);
    }
    return run_mcap(options, spec, iteration, blob, clock, overhead_ns);
}

int run_publish(const Options& options) {
    static_cast<void>(options);
#if defined(NEXIGEN_BENCH_HAS_COM)
    const auto result = run_publish_bench();
    if (!result.has_value()) {
        std::fprintf(stderr, "publish benchmark failed\n");
        return 1;
    }
    std::printf("publish copy:    p50 %.1f ns p99 %.1f ns p99.9 %.1f ns max %.1f ns\n",
                result->send_copy.p50_ns, result->send_copy.p99_ns, result->send_copy.p999_ns,
                result->send_copy.max_ns);
    std::printf("publish header:  p50 %.1f ns p99 %.1f ns p99.9 %.1f ns max %.1f ns\n",
                result->loan_with_header.p50_ns, result->loan_with_header.p99_ns,
                result->loan_with_header.p999_ns, result->loan_with_header.max_ns);
    std::printf("producer push:   p50 %.1f ns p99 %.1f ns p99.9 %.1f ns max %.1f ns\n",
                result->producer_try_push.p50_ns, result->producer_try_push.p99_ns,
                result->producer_try_push.p999_ns, result->producer_try_push.max_ns);
    std::printf("heap delta: %lld B  failures: %s\n",
                static_cast<long long>(result->heap_delta_bytes), result->ok ? "none" : "present");
    return result->ok ? 0 : 1;
#else
    static_cast<void>(options);
    std::fprintf(stderr, "publish benchmark unavailable: NEXIGEN_ENABLE_COM is OFF\n");
    return 2;
#endif
}

void print_median(const std::vector<RunResult>& results) {
    if (results.empty()) {
        return;
    }
    std::vector<double> throughput;
    std::vector<double> p99;
    throughput.reserve(results.size());
    p99.reserve(results.size());
    for (const auto& result : results) {
        throughput.push_back(result.throughput_mb_s);
        p99.push_back(result.latency.p99_ns);
    }
    std::sort(throughput.begin(), throughput.end());
    std::sort(p99.begin(), p99.end());
    const std::size_t middle = throughput.size() / 2;
    std::printf("median: %.1f MB/s, p99 %.1f ns over %zu iterations\n", throughput[middle],
                p99[middle], results.size());
}

[[nodiscard]] int run_iterations(const Options& options, const WorkloadSpec& spec,
                                 const PayloadBlob& blob, const TscClock& clock, double overhead_ns,
                                 std::ofstream& tsv) {
    std::vector<RunResult> results;
    bool failed = false;
    for (std::uint32_t iteration = 1; iteration <= options.iterations; ++iteration) {
        RunOutput output = run_one(options, spec, iteration, blob, clock, overhead_ns);
        const RunResult& result = output.result;
        std::printf("%s\n", summary_line(result).c_str());
        tsv << tsv_row(result) << '\n';
        tsv.flush();
        results.push_back(result);
        if (output.write_failed) {
            std::fprintf(stderr, "write failed in iteration %u\n", iteration);
            failed = true;
        }
        if (!result.verified) {
            std::fprintf(stderr, "verification failed in iteration %u\n", iteration);
            failed = true;
        }
    }
    print_median(results);
    return failed ? 1 : 0;
}

} // namespace
} // namespace nexigen::bench

int main(int argc, char** argv) {
    using namespace nexigen::bench;
    const auto parsed = parse_options(argc, argv);
    if (!parsed.has_value()) {
        std::fprintf(stderr, "nexigen_storage_bench: invalid arguments\n\n%s",
                     usage_text().c_str());
        return 2;
    }
    const Options& options = *parsed;
    if (options.help) {
        std::printf("%s", usage_text().c_str());
        return 0;
    }
    if (options.mode == Mode::PublishCopy || options.mode == Mode::PublishHeader) {
        return run_publish(options);
    }

    std::error_code error;
    std::filesystem::create_directories(options.out_directory, error);
    if (error) {
        std::fprintf(stderr, "nexigen_storage_bench: cannot create %s\n",
                     options.out_directory.c_str());
        return 1;
    }

    const WorkloadSpec spec = workload_spec(options.workload);
    const PayloadBlob blob = PayloadBlob::create();
    const TscClock clock = TscClock::calibrate();
    const double overhead_ns = measure_tick_overhead(clock);
    const RunMetadata metadata = collect_metadata(options.out_directory);

    std::string command;
    for (int i = 0; i < argc; ++i) {
        if (i != 0) {
            command += ' ';
        }
        command += argv[i];
    }

    const std::string tsv_path = path_join(options.out_directory, "results.tsv");
    std::ofstream tsv(tsv_path, std::ios::app);
    if (!tsv) {
        std::fprintf(stderr, "nexigen_storage_bench: cannot open %s\n", tsv_path.c_str());
        return 1;
    }
    tsv << metadata_block(metadata, command);
    tsv << tsv_header() << '\n';

    return run_iterations(options, spec, blob, clock, overhead_ns, tsv);
}
