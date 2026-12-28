// Shared harness and fixtures for the split nexigen::chrono test suite.
//
// The original 2.8k-line suite was split into timestamp/format/domain/sinks,
// provider/settings/time-sync, and wave1 regression translation units.
#pragma once

#include "../support/config_constructors.hpp"

#include <array>
#include <bit>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__x86_64__)
#include <x86intrin.h>
#endif

#include "../support/test_temp.hpp"

#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/chrono/provider.hpp>
#include <nexigen/chrono/provider_config.hpp>
#include <nexigen/chrono/provider_kind.hpp>
#include <nexigen/chrono/time_sync_monitor.hpp>
#include <nexigen/chrono/time_sync_sample.hpp>
#include <nexigen/chrono/time_sync_status.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_snapshot.hpp>
#include <nexigen/chrono/time_base_history_entry.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain_class.hpp>
#include <nexigen/chrono/worker.hpp>
#include <nexigen/chrono/settings.hpp>
#include <nexigen/chrono/snapshot.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/domain_map.hpp>
#include <nexigen/core/int128.hpp>
#include <nexigen/chrono/composite_sink.hpp>
#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/concepts/provider_concept.hpp>
#include <nexigen/chrono/console_sink.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/chrono/json_file_sink.hpp>
#include <nexigen/chrono/null_sink.hpp>
#include <nexigen/chrono/service_flags.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/stamp_source.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/timestamp.hpp>

using namespace nexigen::core;   // test TU: exercise the error model unqualified
using namespace nexigen::chrono; // test TU: exercise the API unqualified
namespace core = nexigen::core;  // also allow explicit core:: qualification in fixtures

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
inline bool g_clock_fault = false;
inline bool chrono_fault_hook(core::fault_injection::FaultPoint point) noexcept {
    return g_clock_fault && point == core::fault_injection::FaultPoint::Chrono_clock_gettime;
}
#endif

// Loader-produced Settings have no from_json; pin that contract.
template <class T, class = void> struct has_from_json : std::false_type {};
template <class T>
struct has_from_json<
    T, std::void_t<decltype(from_json(std::declval<const nlohmann::json&>(), std::declval<T&>()))>>
    : std::true_type {};

inline int g_checks = 0;
inline int g_failures = 0;
extern std::size_t g_alloc_used;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

inline void run_suite(const char* suite_name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;

    body();

    const int suite_checks = g_checks - checks_before;
    const int suite_failures = g_failures - failures_before;
    std::printf("[%-24s] %s (%d checks, %d failed)\n", suite_name,
                suite_failures == 0 ? "OK" : "FAILED", suite_checks, suite_failures);
}

// --- shared sink/logger fixtures and file helpers ---
// --- clock service suites: Snapshot, sinks, Provider, ChronoWorker, Settings.

[[nodiscard]] inline bool write_file(const char* path, std::string_view content) {
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }
    const ssize_t written = ::write(fd, content.data(), content.size());
    ::close(fd);
    return written == static_cast<ssize_t>(content.size());
}

[[nodiscard]] inline std::string read_all(const char* path) {
    std::string out;
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return out;
    }
    char buf[256];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof(buf))) > 0) {
        out.append(buf, static_cast<std::size_t>(n));
    }
    ::close(fd);
    return out;
}

/// Records every snapshot and the worker's observed affinity at delivery.
struct RecordingSink {
    std::vector<Snapshot> snapshots{};
    int expected_cpu{-1};
    std::vector<bool> affinity_ok{};
    Status snapshot_status{};
    Status flush_status{};
    int flushes{0};

    Status on_event(const Snapshot& snapshot) noexcept {
        snapshots.push_back(snapshot);
        cpu_set_t set;
        CPU_ZERO(&set);
        affinity_ok.push_back(
            ::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) == 0 &&
            (expected_cpu < 0 ||
             (CPU_COUNT(&set) == 1 && CPU_ISSET(static_cast<std::size_t>(expected_cpu), &set))));
        return snapshot_status;
    }
    Status flush() noexcept {
        ++flushes;
        return flush_status;
    }
};

struct CountSink {
    int count{0};
    Status on_event(const Snapshot&) noexcept {
        ++count;
        return {};
    }
    Status flush() noexcept { return {}; }
    std::string to_string() const { return "CountSink(count=" + std::to_string(count) + ")"; }
};

struct FailSink {
    Status on_event(const Snapshot&) noexcept { return std::unexpected(ErrorCode::SystemError); }
    Status flush() noexcept { return std::unexpected(ErrorCode::SystemError); }
    std::string to_string() const { return "FailSink()"; }
};

/// Records the core::LogLevel diagnostics a worker emits through a logger.
struct RecordingClockLogger {
    std::vector<std::pair<core::LogLevel, std::string>> messages{};
    void log(core::LogLevel level, std::string_view message) noexcept {
        messages.push_back({level, std::string(message)});
    }
};

// Suite wrappers defined by the split translation units.
void suite_timestamp();
void suite_stamp();
void suite_stamp_source_reanchor();
void suite_utc_offset();
void suite_time_format();
void suite_diag_strings();
void suite_enum_contracts();
void suite_json_vocabulary_wave1();
void suite_time_domain();
void suite_int128_and_maps();
void suite_snapshot();
void suite_snapshot_edges();
void suite_sinks();
void suite_sink_edges();
void suite_provider();
void suite_provider_config_edges();
void suite_affinity_edges();
void suite_chrono_required_thread_failure();
void suite_settings();
void suite_chrono_worker_thread_settings();
void suite_settings_sink();
void suite_settings_edges();
void suite_time_sync();
void suite_time_sync_monitor_classification();
void suite_wave1_domain_coefficient_json();
void suite_wave1_timebase_serialization();
void suite_wave1_time_sync_monitor();
void suite_wave1_provider();
void suite_wave1_sinks_and_writer();
void suite_wave1_flags_civil_and_config();
void suite_wave1_stamp_source();
void suite_wave1_provider_authority_and_config();
void suite_wave1_worker_lifecycle_edges();
