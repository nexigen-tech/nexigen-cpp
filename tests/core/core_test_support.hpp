// Shared harness and helpers for the split nexigen::core test suite.
//
// The original 3.5k-line suite was split into core/serialization, runtime/
// sink, and contract/threading translation units.
#pragma once

#include <algorithm>
#include <bit>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <limits>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/core/integrity/crc64.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/integrity/sha256.hpp>
#include <nexigen/core/integrity/verified_file.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/core/settings_paths.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/runtime/shard_pool.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/sink_io.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/sink_pack.hpp>
#include <nexigen/runtime/spsc_ring_buffer.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/fault_injection.hpp>

// Build wiring proof (task 1.1): every consumer TU must see JSON_NOEXCEPTION=1
// before <nlohmann/json.hpp> (it is already included above via the nexigen::core
// INTERFACE definitions) — otherwise the headers would generate try/catch paths
// that cannot exist under the project-wide -fno-exceptions.
#ifndef JSON_NOEXCEPTION
#error "JSON_NOEXCEPTION=1 must propagate to every nexigen consumer TU"
#endif

using namespace nexigen::core;    // test TU: exercise the API unqualified
using namespace nexigen::runtime; // runtime primitives moved out of core (ADR 0026)

inline int g_checks = 0;
inline int g_failures = 0;
extern std::size_t g_alloc_used;

#define NX_CHECK(condition)                                                                        \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);              \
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

// --- shared affinity helper (used by affinity_core and thread suites) ---
[[nodiscard]] inline std::uint64_t first_core_of(std::uint64_t mask) noexcept {
    for (std::uint64_t bit = 0; bit < 64ULL; ++bit) {
        if ((mask & (1ULL << bit)) != 0ULL) {
            return bit;
        }
    }
    return 64ULL; // empty-mask sentinel (should not happen per query contract)
}

// Suite wrappers defined by the split translation units.
void suite_app_id();
void suite_result();
void suite_json_smoke();
void suite_json_field_scalars();
void suite_json_field_structures();
void suite_integrity();
void suite_error_code_vocabulary();
void suite_settings_vocabulary();
void suite_enum_traits();
void suite_settings_fields();
void suite_ring_to_string();
void suite_ring_positions();
void suite_spsc_single_threaded();
void suite_spsc_stress();
void suite_spsc_visibility();
void suite_spsc_telemetry_and_hot_path();
void suite_shard_pool_tls_cache();
void suite_shard_pool_lifecycle();
void suite_shard_pool_registry_unbounded();
void suite_shard_pool_flush_targets();
void suite_shard_pool_drain_fairness();
void suite_shard_pool_empty_sweep();
void suite_sink_pack();
void suite_sink_io();
void suite_affinity_core();
void suite_affinity_legacy_shims();
void suite_cpu_set();
void suite_thread_spec();
void suite_thread_serialization();
void suite_thread_boundaries();
void suite_thread_apply();
void suite_thread_apply_failure_modes();
void suite_thread_report_and_publication();
void suite_rt_integration_opt_in();
void suite_null_meter();
void suite_core_concepts();
void suite_integrity_wave1();
void suite_settings_vocabulary_wave1();
void suite_settings_io_wave4_edges();
void suite_sink_io_wave1();
void suite_loader_single_implementation();
void suite_thread_placement_edges();
void suite_worker_tuning();
void suite_settings_loader_diagnostics();
void suite_worker_thread_loop_path_no_alloc();
