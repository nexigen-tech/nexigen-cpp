// Shared harness and helpers for the split nexigen::sm test translation units.
#pragma once

// Сборка только при NEXIGEN_ENABLE_COM=ON.
//
// Наборы: vocabulary (enum'ы), state_machine (граф/арбитраж/sequencing),
// ipc (Field-публикация + prepare), recovery_handler (PHM fault → SafeState),
// telemetry (audit + метрики), manifest (round-trip).
#include <type_traits>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <thread>
#include <mutex>
#include <variant>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/serialization_mandate.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/sm/lightweight_state_machine.hpp>
#include <nexigen/sm/lsm_runtime.hpp>
#include <nexigen/sm/root_lifecycle.hpp>
#include <nexigen/sm/root_state.hpp>
#include <nexigen/sm/ucm.hpp>
#include <nexigen/sm/update_coordinator.hpp>
#include <nexigen/sm/recovery_handler.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/sm/sm_metrics.hpp>
#include <nexigen/sm/state_manager.hpp>
#include <nexigen/sm/state_publication.hpp>
#include <nexigen/sm/transition_audit.hpp>
#include <nexigen/sm/transition_preparation.hpp>
#include <nexigen/sm/transition_record.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace com = nexigen::com;
namespace sm = nexigen::sm;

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

inline void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

inline sm::SmManifest make_manifest() {
    sm::SmManifest manifest;
    sm::FunctionGroup motion;
    motion.name = "motion_control";
    motion.states = {"Active", "Parking", "Off", "SafeState"};
    motion.allowed_transitions = {
        {"Active", "Parking"}, {"Parking", "Active"},   {"Parking", "Off"},
        {"Off", "Parking"},    {"Active", "SafeState"}, {"Parking", "SafeState"},
    };
    motion.transition_max_time_ms = 500;
    motion.preparation_timeout_ms = 100;
    motion.application_group = false;
    manifest.function_groups.push_back(motion);

    // An application group gated on RootFG::Run (spec scenario
    // "Application groups wait for RootFG Run").
    sm::FunctionGroup adas;
    adas.name = "adas";
    adas.states = {"Off", "Active", "SafeState"};
    adas.allowed_transitions = {
        {"Off", "Active"},
        {"Active", "Off"},
        {"Active", "SafeState"},
    };
    adas.application_group = true;
    manifest.function_groups.push_back(adas);

    manifest.requester_priorities = {{"phm", 90}, {"diagnostics", 50}, {"app", 10}};
    manifest.metrics_flush_interval_ms = 100;
    manifest.startup_timeout_ms = 5000;
    return manifest;
}

[[nodiscard]] inline sm::StateManager make_manager() {
    auto result = sm::StateManager::create(make_manifest());
    NX_CHECK(result.has_value());
    if (!result) {
        std::fprintf(stderr, "invalid test manifest\n");
        std::exit(1);
    }
    return std::move(*result);
}

inline sm::LightweightStateMachineConfig make_lsm_config() {
    sm::LightweightStateMachineConfig config;
    config.name = "lsm";
    config.function_group = "lsm_group";
    config.states = {"Off", "Active", "Fallback"};
    config.initial_state = "Off";
    config.actions = {
        {sm::LsmActionType::PublishState, "lsm_group", "Off"},
        {sm::LsmActionType::PublishState, "lsm_group", "Fallback"},
        {sm::LsmActionType::RequestFunctionGroupState, "lsm_group", "Active"},
        {sm::LsmActionType::RequestFunctionGroupState, "lsm_group", "Fallback"},
    };
    config.transitions = {
        {"Off", "Active", {0, 2}},
        {"Active", "Fallback", {3}},
    };
    config.error_recovery = {
        {"Active", "Fallback", {1}},
    };
    return config;
}

inline sm::SmManifest make_lsm_manifest() {
    sm::SmManifest manifest = make_manifest();
    sm::FunctionGroup group;
    group.name = "lsm_group";
    group.states = {"Off", "Active", "Fallback"};
    group.allowed_transitions = {{"Off", "Active"}, {"Active", "Fallback"}};
    group.application_group = false;
    manifest.function_groups.push_back(std::move(group));
    manifest.state_machines.push_back(make_lsm_config());
    return manifest;
}

void test_vocabulary();
void test_state_machine();
void test_startup_gates();
void test_ipc();
void test_recovery_handler();
void test_telemetry();
void test_manifest();
void test_thread_spec();
void test_root_lifecycle_client();
void test_root_lifecycle_requester_names();
void test_root_lifecycle_timeouts();
void test_ucm_vocabulary();
void test_ucm_coordination();
void test_lightweight_state_machine();
void test_lsm_sink_failures();
void test_lsm_multi_binding();
void test_lsm_runtime_start_guard();
void test_start_requires_and_on_state();
void test_lsm_confirmation_ordering();
void test_lsm_runtime();
void test_json_validation_wave4();
void test_recovery_handler_publication();
void test_recovery_handler_answers();
void test_lsm_application_gate();
void test_state_machine_lifecycle_wiring();
void test_trigger_requester_reaches_em();
