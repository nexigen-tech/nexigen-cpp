// Shared harness, allocation/fault hooks and helpers for the split phm test TUs.
#pragma once

// Сборка только при NEXIGEN_ENABLE_COM=ON.
//
// Наборы: health_channel (каналы + чекпоинты), supervision (alive/logical/
// deadline/tolerance), recovery (RecoveryClient против mock-EM + fault
// storage), manifest (round-trip + hostile input).
#include <type_traits>
#include <bit>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/phm/checkpoint.hpp>
#include <nexigen/phm/checkpoint_claim.hpp>
#include <nexigen/phm/checkpoint_identity.hpp>
#include <nexigen/phm/claim_publisher.hpp>
#include <nexigen/phm/claim_registry.hpp>
#include <nexigen/phm/em_lifecycle.hpp>
#include <nexigen/phm/fault_kind.hpp>
#include <nexigen/phm/fault_log_verify.hpp>
#include <nexigen/phm/fault_storage.hpp>
#include <nexigen/phm/health_channel.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/phm/posix_watchdog_device.hpp>
#include <nexigen/phm/recovery.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/phm/recovery_ack_tracker.hpp>
#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/phm/security_event.hpp>
#include <nexigen/phm/security_event_kind.hpp>
#include <nexigen/phm/supervision_status.hpp>
#include <nexigen/phm/supervised_entity.hpp>
#include <nexigen/phm/supervisor.hpp>
#include <nexigen/phm/watchdog.hpp>
#include <nexigen/phm/watchdog_state.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/contracts/recovery_notification.hpp>

#include "fake_watchdog_device.hpp"

namespace com = nexigen::com;
namespace phm = nexigen::phm;

inline std::size_t g_alloc_used = 0;

inline int g_checks = 0;
inline int g_failures = 0;

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
inline nexigen::core::fault_injection::FaultPoint g_phm_fault_point =
    nexigen::core::fault_injection::FaultPoint::Phm_claim_send;
inline bool g_phm_fault_enabled = false;

inline bool phm_fault_hook(nexigen::core::fault_injection::FaultPoint point) noexcept {
    return g_phm_fault_enabled && point == g_phm_fault_point;
}
#endif

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

inline void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

template <class E> inline void check_enum_round_trip(std::initializer_list<E> values) {
    for (const E value : values) {
        const std::string_view name = to_string(value);
        NX_CHECK(!name.empty());
        E back{};
        NX_CHECK(from_string(name, back));
        NX_CHECK(back == value);
        nlohmann::json j;
        to_json(j, value);
        NX_CHECK(j == std::string(name));
        E parsed{};
        from_json(j, parsed);
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == std::string(name));
    }
}

inline phm::SupervisedProcess make_process(std::string name) {
    phm::SupervisedProcess process;
    process.name = std::move(name);
    process.service_name = "Nexigen/Test/" + process.name;
    process.alive_reference_cycle_ms = 100;
    process.alive_min_margin_ms = 1;
    process.alive_max_margin_ms = 50;
    process.failed_supervision_cycles_tolerance = 1;
    process.checkpoints = {1, 2};
    process.transitions = {{1, 2}};
    process.deadlines = {{1, 2, 10, 100}};
    return process;
}

inline std::string read_text_file(const std::string& path) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (file == nullptr) {
        return {};
    }
    std::string text;
    std::array<char, 4096> buffer{};
    for (;;) {
        const std::size_t count = std::fread(buffer.data(), 1, buffer.size(), file);
        text.append(buffer.data(), count);
        if (count < buffer.size()) {
            break;
        }
    }
    static_cast<void>(std::fclose(file));
    return text;
}

inline void write_text_file(const std::string& path, std::string_view text) {
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return;
    }
    static_cast<void>(std::fwrite(text.data(), 1, text.size(), file));
    static_cast<void>(std::fclose(file));
}

void test_vocabulary();
void test_health_channel();
void test_supervision();
void test_recovery_restart();
void test_recovery_watchdog();
void test_recovery_rejected();
void test_recovery_timeout();
void test_recovery_json_guards();
void test_recovery_ack_budget();
void test_recovery_storage();
void test_recovery();
void test_supervision_exhaustion();
void test_manifest();
void test_watchdog();
void test_fault_log();
void test_logical_fork_serialization();
void test_identity();
void test_supervised_entity();
void test_thread_spec();
void test_recovery_payloads();
