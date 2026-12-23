// Shared harness and fixtures for the split nexigen::chrono time-base test suite.
//
// The original 3.5k-line suite was split along its existing seams into three
// translation units; declarations/helpers used by more than one live here.
#pragma once

#include <bit>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

#include <fcntl.h>
#include <malloc.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/chrono/phc_cross_timestamp.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/chrono/time_base_segment.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/time_base_device.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>
#include <nexigen/chrono/adjtimex_status.hpp>
#include <nexigen/chrono/time_sync_monitor.hpp>
#include <nexigen/chrono/daemon_runtime.hpp>
#include <nexigen/chrono/detail/deadline.hpp>
#include <nexigen/chrono/domain_map.hpp>
#include <nexigen/chrono/detail/kalman2.hpp>
#include <nexigen/chrono/tai_deadline.hpp>
#include <nexigen/chrono/time_base_client.hpp>
#include <nexigen/chrono/time_base_host_domain.hpp>
#include <nexigen/chrono/time_base_estimator.hpp>
#include <nexigen/chrono/json_file_sink_config.hpp>
#include <nexigen/chrono/time_base_history_writer.hpp>
#include <nexigen/chrono/time_base_publisher.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/time_domain_class.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_base_history_entry.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/recorder/time_base_resolver.hpp>
#include <nexigen/recorder/wire_types.hpp>

using namespace nexigen::chrono;

inline int g_checks = 0;
inline int g_failures = 0;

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

template <class E> inline void check_enum_roundtrip(E value, std::string_view expected_name) {
    NX_CHECK(to_string(value) == expected_name);

    E parsed = value;
    NX_CHECK(from_string(expected_name, parsed));
    NX_CHECK(parsed == value);

    NX_CHECK(std::format("{}", value) == expected_name);

    nlohmann::json document;
    to_json(document, value);
    NX_CHECK(document.is_string());
    NX_CHECK(document.get<std::string>() == expected_name);

    E decoded{};
    from_json(document, decoded);
    NX_CHECK(decoded == value);
}

// --- Host clock fixtures ---

struct FakeHostState {
    std::uint64_t mono_ns{1'000'000};
    std::uint64_t ticks{3'000'000};
    bool is_tsc{true};
    bool synchronized{true};
    bool fail_clock{false};
};

inline std::uint64_t fake_mono(void* self) noexcept {
    const auto* const state = static_cast<const FakeHostState*>(self);
    return state->fail_clock ? 0U : state->mono_ns;
}

inline std::uint64_t fake_ticks(void* self) noexcept {
    const auto* const state = static_cast<const FakeHostState*>(self);
    return state->ticks;
}

inline bool fake_is_tsc(void* self) noexcept {
    return static_cast<const FakeHostState*>(self)->is_tsc;
}

inline bool fake_sync(void* self) noexcept {
    return static_cast<const FakeHostState*>(self)->synchronized;
}

inline std::uint64_t real_mono(void*) noexcept {
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}

inline std::uint64_t real_ticks_x3(void*) noexcept {
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() * 3U : 0U;
}

inline HostClockSource fake_source(FakeHostState& state) noexcept {
    return HostClockSource{&state,  &fake_mono, &fake_ticks,  nullptr,
                           nullptr, nullptr,    &fake_is_tsc, &fake_sync};
}

// --- Publishing fixtures ---

struct AdvancingFake {
    std::uint64_t offset_ns{0};
    bool is_tsc{true};
    bool synchronized{true};
    bool fail_clock{false};
};

inline std::uint64_t advancing_mono(void* self) noexcept {
    const auto* const state = static_cast<const AdvancingFake*>(self);
    const auto now = Timestamp::now();
    return (!now || state->fail_clock) ? 0U : now->nanoseconds() + state->offset_ns;
}

inline std::uint64_t advancing_ticks(void* self) noexcept {
    const auto* const state = static_cast<const AdvancingFake*>(self);
    const auto now = Timestamp::now();
    return now ? now->nanoseconds() * 3U + state->offset_ns * 3U : 0U;
}

inline bool advancing_is_tsc(void* self) noexcept {
    return static_cast<const AdvancingFake*>(self)->is_tsc;
}

inline bool advancing_sync(void* self) noexcept {
    return static_cast<const AdvancingFake*>(self)->synchronized;
}

inline HostClockSource advancing_source(AdvancingFake& state) noexcept {
    return HostClockSource{&state,  &advancing_mono, &advancing_ticks,  nullptr,
                           nullptr, nullptr,         &advancing_is_tsc, &advancing_sync};
}

struct RecordingHistory {
    std::vector<TimeBaseHistoryEntry> entries{};
};

inline bool record_history(void* self, const TimeBaseHistoryEntry& entry) noexcept {
    static_cast<RecordingHistory*>(self)->entries.push_back(entry);
    return true;
}

// --- System clock fixtures ---

struct SystemFake {
    std::uint64_t raw_ns{1'000'000'000ULL};
    std::int64_t realtime_offset_ns{0};
    bool fail_system{false};
};

inline std::uint64_t system_fake_mono(void* self) noexcept {
    return static_cast<SystemFake*>(self)->raw_ns;
}

inline std::uint64_t system_fake_ticks(void* self) noexcept {
    static_cast<void>(self);
    return 0U;
}

inline std::uint64_t system_fake_monotonic(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    return state->fail_system ? 0U : state->raw_ns;
}

inline std::uint64_t system_fake_tai(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    return state->fail_system ? 0U : state->raw_ns + 37'000'000'000ULL;
}

inline std::uint64_t system_fake_realtime(void* self) noexcept {
    const auto* const state = static_cast<SystemFake*>(self);
    if (state->fail_system) {
        return 0U;
    }
    return static_cast<std::uint64_t>(static_cast<std::int64_t>(state->raw_ns) +
                                      state->realtime_offset_ns);
}

inline HostClockSource system_fake_source(SystemFake& state) noexcept {
    return HostClockSource{&state,
                           &system_fake_mono,
                           &system_fake_ticks,
                           &system_fake_monotonic,
                           &system_fake_tai,
                           &system_fake_realtime,
                           nullptr,
                           nullptr};
}

// Suite wrappers defined by the split translation units.
void suite_time_base_status();
void suite_domain_kind();
void suite_lock_state();
void suite_time_base_layout();
void suite_time_base_serialization();
void suite_time_base_seqlock();
void suite_time_base_segment();
void suite_time_base_daemon_config();
void suite_host_domains();
void suite_host_domain_production();
void suite_tsc_probe_tolerates_jitter();
void suite_tsc_probe_rejects_skew();
void suite_time_base_client();
void suite_time_base_diagnostics();
void suite_time_base_estimator();
void suite_time_base_publisher();
void suite_time_base_history_writer();
void suite_time_base_history_restart();
void suite_boot_identity();
void suite_time_base_clock();
void suite_device_backend();
void suite_time_base_hardware();
void suite_time_base_step_detection();
void suite_sync_mode_transitions();
void suite_domain_map_saturation();
void suite_kalman2();
void suite_kalman2_overflow_safety();
void suite_kalman2_sigma();
void suite_adjtimex_status();
void suite_adjtimex_verdict();
void suite_time_sync_monitor_guards();
void suite_daemon_runtime();
void suite_time_base_contract_gaps();
void suite_tai_deadline();
void suite_deadline_arithmetic();
void suite_publisher_holdover_paths();
void suite_allocation_free_paths();
void suite_time_base_enum_roundtrip();
void suite_time_base_multiple_hardware_domains();
void suite_time_base_post_hoc_resolution();
void suite_daemon_required_failure();
