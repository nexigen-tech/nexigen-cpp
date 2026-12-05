// nexigen storage-format benchmark — shared run scaffolding.
//
// Benchmark-only helpers used by the three writer paths in main.cpp. Keeping
// the invariant result header, the measurement bracket and the throughput/CPU/
// RSS finalisation here is what lets each run_* stay within the CCN budget:
// the scaffolding is written once instead of three times.
//
// This header is internal to the opt-in benchmark tree (never installed).
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <malloc.h>

#include "bench_types.hpp"
#include "metrics.hpp"
#include "sink.hpp"

namespace nexigen::bench::detail {

/// @brief Wall-clock nanoseconds from the monotonic steady clock.
[[nodiscard]] inline std::uint64_t steady_ns() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

/// @brief Heap bytes currently in use by the process (glibc `mallinfo2`).
[[nodiscard]] inline std::size_t heap_in_use() noexcept {
    return static_cast<std::size_t>(mallinfo2().uordblks);
}

/// @brief Fill the result columns that do not depend on the writer.
inline void init_result(RunResult& result, const Options& options, const WorkloadSpec& spec,
                        std::uint32_t iteration, std::string_view crc_mode) {
    result.iteration = iteration;
    result.workload = std::string(spec.name);
    result.mode = std::string(mode_spec(options.mode).name);
    result.sink = options.sink == SinkKind::File ? "file" : "counting";
    result.crc_mode = std::string(crc_mode);
}

/// @brief CPU/heap/wall counters sampled around the timed loop.
struct Measurement {
    std::uint64_t cpu_thread_ns{0};
    std::uint64_t cpu_process_ns{0};
    std::size_t heap_bytes{0};
    std::uint64_t wall_ns{0};
};

/// @brief Sample the counters at one point in time.
[[nodiscard]] inline Measurement measure() noexcept {
    return {thread_cpu_ns(), process_cpu_ns(), heap_in_use(), steady_ns()};
}

/// @brief MB/s from a byte count and an elapsed wall duration.
[[nodiscard]] inline double throughput_mb_s(std::uint64_t bytes,
                                            std::uint64_t elapsed_ns) noexcept {
    return elapsed_ns == 0
               ? 0.0
               : (static_cast<double>(bytes) * 1e9 / static_cast<double>(elapsed_ns)) / 1'000'000.0;
}

/// @brief Fill the timing/CPU/RSS/allocation columns after the writer stopped.
///
/// @param allocation_note_if_allocating Human note used only when the run did
///        allocate (the note stays "none" for an allocation-free run).
inline void finalize_result(RunResult& result, const Measurement& begin, const Measurement& end,
                            std::vector<std::uint64_t>& ticks, const TscClock& clock,
                            double overhead_ns, std::uint64_t file_size, std::uint64_t index_size,
                            std::string_view allocation_note_if_allocating) {
    result.elapsed_ns = end.wall_ns > begin.wall_ns ? end.wall_ns - begin.wall_ns : 0;
    result.throughput_mb_s = throughput_mb_s(result.bytes, result.elapsed_ns);
    result.cpu_thread_ms =
        static_cast<double>(end.cpu_thread_ns - begin.cpu_thread_ns) / 1'000'000.0;
    result.cpu_process_ms =
        static_cast<double>(end.cpu_process_ns - begin.cpu_process_ns) / 1'000'000.0;
    result.latency = compute_stats(ticks, clock, overhead_ns);
    result.peak_rss_kb = peak_rss_kb();
    result.file_size = file_size;
    result.index_size = index_size;
    result.allocation_free = end.heap_bytes == begin.heap_bytes;
    result.allocation_note =
        result.allocation_free ? "none" : std::string(allocation_note_if_allocating);
}

/// @brief Route a run to a file sink when requested, otherwise to the counting sink.
///
/// @param sink Receives `&counting` or `&file`; set even when opening fails.
/// @return False when a requested file could not be opened.
[[nodiscard]] inline bool open_sink(const Options& options, const std::string& path, FileSink& file,
                                    CountingSink& counting, Sink*& sink) {
    sink = &counting;
    if (options.sink != SinkKind::File) {
        return true;
    }
    if (!file.open(path)) {
        return false;
    }
    sink = &file;
    return true;
}

/// @brief Remove a run artefact unless the operator asked to keep files.
inline void remove_artifact(const Options& options, const std::string& path) {
    if (options.sink != SinkKind::File || options.keep_files || path.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::remove(path, error);
}

} // namespace nexigen::bench::detail
