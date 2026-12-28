// Тесты nexigen::phm — observability helpers (change platform-daemon-observability,
// spec phm/manifest, phm/identity).
//
// Covers PhmManifest telemetry spool fields (defaults, round-trip, diagnostics,
// validation, hostile JSON), the SecurityEvent schema descriptor/event code and
// the FaultStorage open-failure accessors.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <format>
#include <string>
#include <chrono>
#include <thread>
#include <type_traits>
#include <cstdlib>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/phm/fault_storage.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/phm/phm_manifest.hpp>
#include <nexigen/phm/supervised_entity.hpp>
#include <nexigen/phm/security_event.hpp>
#include <nexigen/phm/security_event.hpp>

#include "../../tools/detail/daemon_placement.hpp"

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace phm = nexigen::phm;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void test_manifest_spool_fields() {
    phm::PhmManifest defaults;
    NX_CHECK(defaults.telemetry_spool_path.empty());
    NX_CHECK(defaults.telemetry_spool_max_bytes == 16777216ULL);

    phm::PhmManifest manifest;
    manifest.telemetry_spool_path = "/tmp/phmd-telemetry-spool";
    manifest.telemetry_spool_max_bytes = 4096U;
    nlohmann::json encoded;
    to_json(encoded, manifest);
    NX_CHECK(encoded["telemetry_spool_path"] == "/tmp/phmd-telemetry-spool");
    NX_CHECK(encoded["telemetry_spool_max_bytes"] == 4096U);

    phm::PhmManifest restored;
    from_json(encoded, restored);
    NX_CHECK(restored.telemetry_spool_path == manifest.telemetry_spool_path);
    NX_CHECK(restored.telemetry_spool_max_bytes == manifest.telemetry_spool_max_bytes);
    NX_CHECK(restored.to_string().find("/tmp/phmd-telemetry-spool") != std::string::npos);
    NX_CHECK(restored.to_string().find("4096") != std::string::npos);
    NX_CHECK(std::format("{}", restored) == restored.to_string());

    std::string message;
    NX_CHECK(phm::validate_phm_manifest(restored, message).has_value());
    phm::PhmManifest zero_budget;
    zero_budget.telemetry_spool_max_bytes = 0U;
    NX_CHECK(!phm::validate_phm_manifest(zero_budget, message).has_value());
    NX_CHECK(message.find("telemetry_spool_max_bytes") != std::string::npos);
    phm::PhmManifest negative_budget;
    from_json(nlohmann::json{{"telemetry_spool_max_bytes", -5}}, negative_budget);
    NX_CHECK(!phm::validate_phm_manifest(negative_budget, message).has_value());

    phm::PhmManifest hostile = manifest;
    from_json(nlohmann::json{{"telemetry_spool_path", 42}, {"telemetry_spool_max_bytes", "huge"}},
              hostile);
    NX_CHECK(hostile.telemetry_spool_path == manifest.telemetry_spool_path);
    NX_CHECK(hostile.telemetry_spool_max_bytes == manifest.telemetry_spool_max_bytes);
    from_json(nlohmann::json::array(), hostile);
    NX_CHECK(hostile.telemetry_spool_path == manifest.telemetry_spool_path);
}

void test_manifest_placement_fields() {
    // @scenario phm/manifest#Defaults apply when omitted
    phm::PhmManifest defaults{};
    NX_CHECK(defaults.main_thread.name() == "phm-monitor");
    NX_CHECK(defaults.main_thread.policy() == nexigen::runtime::SchedulingPolicy::FIFO);
    NX_CHECK(defaults.main_thread.priority() == 80);
    NX_CHECK(defaults.main_thread.apply_mode() == nexigen::runtime::ThreadApplyMode::BestEffort);
    NX_CHECK(!defaults.lock_memory);

    // @scenario phm/manifest#Main-thread and lock fields round-trip and render
    phm::PhmManifest manifest = defaults;
    nexigen::runtime::CpuSet cpus{};
    NX_CHECK(cpus.add(64).has_value());
    NX_CHECK(cpus.add(70).has_value());
    manifest.main_thread.set_cpus(cpus);
    NX_CHECK(manifest.main_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 90)
                 .has_value());
    manifest.main_thread.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    manifest.lock_memory = true;
    nlohmann::json encoded;
    phm::to_json(encoded, manifest);
    phm::PhmManifest decoded{};
    phm::from_json(encoded, decoded);
    NX_CHECK(decoded.main_thread == manifest.main_thread);
    NX_CHECK(decoded.lock_memory == manifest.lock_memory);
    NX_CHECK(decoded.main_thread.cpus().contains(64U));
    NX_CHECK(decoded.main_thread.cpus().contains(70U));
    const std::string text = manifest.to_string();
    NX_CHECK(text.find("main_thread") != std::string::npos);
    NX_CHECK(text.find("lock_memory") != std::string::npos);
    NX_CHECK(std::format("{}", manifest) == text);

    // @scenario phm/manifest#Hostile manifest JSON is ignored
    phm::PhmManifest hostile = decoded;
    phm::from_json(nlohmann::json{{"main_thread", 5},
                                  {"bg_thread", nlohmann::json{{"cpus", "bad"}}},
                                  {"fault_storage_thread", nlohmann::json{{"policy", "fifo"}}},
                                  {"lock_memory", "yes"}},
                   hostile);
    NX_CHECK(hostile.main_thread == decoded.main_thread);
    NX_CHECK(hostile.bg_thread == decoded.bg_thread);
    NX_CHECK(hostile.fault_storage_thread == decoded.fault_storage_thread);
    NX_CHECK(hostile.lock_memory == decoded.lock_memory);

    std::string error;
    for (const unsigned width : {1U, 2U, 3U}) {
        phm::PhmManifest invalid = defaults;
        auto invalid_mode = std::bit_cast<nexigen::runtime::ThreadApplyMode>(
            static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99));
        if (width == 1U) {
            invalid.main_thread.set_apply_mode(invalid_mode);
        } else if (width == 2U) {
            invalid.bg_thread.set_apply_mode(invalid_mode);
        } else {
            invalid.fault_storage_thread.set_apply_mode(invalid_mode);
        }
        NX_CHECK(!phm::validate_phm_manifest(invalid, error).has_value());
        NX_CHECK(error.find("thread spec") != std::string::npos);
    }
}

void test_resolved_background_fallback() {
    const char* saved = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous = saved != nullptr ? saved : std::string{};
    const bool had_env = saved != nullptr;
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[5]", 1);
    phm::PhmManifest manifest{};
    NX_CHECK(manifest.bg_thread.set_name("phm-bg-only").has_value());
    nexigen::runtime::CpuSet main_cpus{};
    NX_CHECK(main_cpus.add(1).has_value());
    manifest.main_thread.set_cpus(main_cpus);
    nexigen::runtime::CpuSet resolved{};
    bool invalid = false;
    const nexigen::runtime::ThreadSpec resolved_bg =
        nexigen::tools::daemon_placement::resolve_background_spec(
            manifest.bg_thread, manifest.main_thread, resolved, invalid);
    NX_CHECK(!invalid);
    NX_CHECK(resolved.contains(5U));
    NX_CHECK(resolved_bg.cpus().contains(5U));
    const nexigen::runtime::ThreadSpec effective =
        nexigen::runtime::effective_thread_spec(manifest.fault_storage_thread, resolved_bg);
    NX_CHECK(effective.cpus().contains(5U));
    nexigen::runtime::CpuSet storage_cpus{};
    NX_CHECK(storage_cpus.add(6).has_value());
    manifest.fault_storage_thread.set_cpus(storage_cpus);
    // @scenario phm/manifest#Storage spec overrides the background fallback
    const nexigen::runtime::ThreadSpec overridden =
        nexigen::runtime::effective_thread_spec(manifest.fault_storage_thread, resolved_bg);
    NX_CHECK(overridden.cpus().contains(6U));
    NX_CHECK(!overridden.cpus().contains(5U));
    if (had_env) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }
}

void test_security_event_schema() {
    const com::SchemaDescriptor descriptor = phm::security_event_schema();
    NX_CHECK(descriptor.name_view() == "nexigen.phm.SecurityEvent");
    NX_CHECK(descriptor.encoding_view() == "nexigen.pod.v1");
    NX_CHECK(phm::security_event_code == 0x50484D01U);
    NX_CHECK(descriptor.data_size > 0U);
    NX_CHECK(descriptor.data_crc32c == core::integrity::crc32c(descriptor.bytes()));

    const std::string schema_text(reinterpret_cast<const char*>(descriptor.data.data()),
                                  descriptor.data_size);
    const auto schema_json = nlohmann::json::parse(schema_text);
    NX_CHECK(schema_json.is_object());
    NX_CHECK(schema_json["fields"].is_array());
    NX_CHECK(schema_json["fields"].size() == 4U);
    struct ExpectedField {
        const char* name;
        const char* type;
        std::uint32_t offset;
        std::uint32_t element_size;
        std::uint32_t count;
    };
    const std::array<ExpectedField, 4> expected{{
        {"kind", "u8", static_cast<std::uint32_t>(offsetof(phm::SecurityEvent, kind)),
         static_cast<std::uint32_t>(sizeof(phm::SecurityEvent::kind)), 1U},
        {"process", "char[32]", static_cast<std::uint32_t>(offsetof(phm::SecurityEvent, process)),
         static_cast<std::uint32_t>(sizeof(phm::SecurityEvent::process[0])),
         static_cast<std::uint32_t>(sizeof(phm::SecurityEvent::process))},
        {"pid", "u32", static_cast<std::uint32_t>(offsetof(phm::SecurityEvent, pid)),
         static_cast<std::uint32_t>(sizeof(phm::SecurityEvent::pid)), 1U},
        {"uid", "u32", static_cast<std::uint32_t>(offsetof(phm::SecurityEvent, uid)),
         static_cast<std::uint32_t>(sizeof(phm::SecurityEvent::uid)), 1U},
    }};
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto& field = schema_json["fields"][i];
        NX_CHECK(field["name"] == expected[i].name);
        NX_CHECK(field["type"] == expected[i].type);
        NX_CHECK(field["offset"] == expected[i].offset);
        NX_CHECK(field["element_size"] == expected[i].element_size);
        NX_CHECK(field["count"] == expected[i].count);
        NX_CHECK(field["stride"] == expected[i].element_size);
    }
    const std::string descriptor_text = descriptor.to_string();
    NX_CHECK(descriptor_text.find("nexigen.phm.SecurityEvent") != std::string::npos);
    NX_CHECK(descriptor_text.find("nexigen.pod.v1") != std::string::npos);
    NX_CHECK(com::to_string(descriptor) == descriptor_text);
    NX_CHECK(std::format("{}", descriptor) == descriptor_text);
    nlohmann::json descriptor_json;
    com::to_json(descriptor_json, descriptor);
    NX_CHECK(descriptor_json["name"] == "nexigen.phm.SecurityEvent");
    NX_CHECK(descriptor_json["encoding"] == "nexigen.pod.v1");
    NX_CHECK(descriptor_json["data_crc32c"] == descriptor.data_crc32c);
    static_assert(com::concepts::EventPayload<phm::SecurityEvent>);
    static_assert(core::concepts::Message<phm::SecurityEvent>);
    static_assert(std::is_trivially_copyable_v<phm::SecurityEvent>);
}

void test_fault_storage_open_failure() {
    const std::string path = "/tmp/opencode/nexigen_phm_missing_dir_" +
                             std::to_string(static_cast<unsigned long>(::getpid())) + "/faults.log";
    phm::FaultStorage storage(path);
    NX_CHECK(storage.open_failed());
    phm::FaultRecord record{};
    record.kind = phm::FaultKind::AliveFailure;
    storage.record(record);
    for (int i = 0; i < 200 && storage.write_failures() == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(storage.write_failures() >= 1U);

    phm::FaultStorage full("/dev/full");
    NX_CHECK(!full.open_failed());
    full.record(record);
    for (int i = 0; i < 200 && full.write_failures() == 0U; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(full.write_failures() >= 1U);
}

void test_phm_manifest_suite_scope() {
    phm::PhmManifest manifest{};
    phm::SupervisedProcess process{};
    process.name = "camera";
    process.service_name = "Nexigen/run-42/PHM/camera";
    process.checkpoints = {1};
    manifest.processes.push_back(process);
    std::string error;
    // @scenario phm/manifest#Lifecycle channel needs no new field
    NX_CHECK(phm::validate_phm_manifest(manifest, error).has_value());
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-42", 1) == 0);
    NX_CHECK(phm::validate_phm_manifest(manifest, error).has_value());
    for (const char* rejected : {"Nexigen/PHM/camera", "Nexigen/run-7/PHM/camera"}) {
        auto invalid = manifest;
        invalid.processes[0].service_name = rejected;
        // @scenario phm/manifest#Out-of-scope checkpoint service is rejected
        const auto status = phm::validate_phm_manifest(invalid, error);
        NX_CHECK(!status.has_value() && status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "", 1) == 0);
    NX_CHECK(!phm::validate_phm_manifest(manifest, error).has_value());
    ::unsetenv("NEXIGEN_RUN_ID");
    // @scenario phm/manifest#Standalone explicit checkpoint service remains allowed
    auto standalone = manifest;
    standalone.processes[0].service_name = "Nexigen/PHM/camera";
    NX_CHECK(phm::validate_phm_manifest(standalone, error).has_value());
}

void test_supervised_entity_suite_group_state() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string run_id = "phmobs-" + std::to_string(static_cast<long long>(::getpid()));
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", run_id.c_str(), 1) == 0);
    const auto status_name = com::ServiceName::create(("Nexigen/" + run_id + "/SM/Status").c_str());
    const auto checkpoint_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/PHM/camera").c_str());
    const auto health_name =
        com::ServiceName::create(("Nexigen/" + run_id + "/PHM/camera/health").c_str());
    NX_CHECK(status_name.has_value() && checkpoint_name.has_value() && health_name.has_value());
    if (status_name.has_value() && checkpoint_name.has_value() && health_name.has_value()) {
        nexigen::contracts::SmStatusSnapshot initial{};
        initial.version = nexigen::contracts::kSmStatusVersion;
        initial.group_count = 1U;
        initial.groups[0].set_name("Simulation");
        initial.groups[0].set_state("Run");
        ::timespec ts{};
        if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
            initial.mono_ns = static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                              static_cast<std::uint64_t>(ts.tv_nsec);
        }
        auto field =
            com::Field<nexigen::contracts::SmStatusSnapshot>::create(*node, *status_name, initial);
        NX_CHECK(field.has_value());
        auto entity =
            phm::SupervisedEntity::create(*node, "camera", *checkpoint_name, *health_name);
        NX_CHECK(entity.has_value());
        if (entity.has_value()) {
            const auto state = entity->current_group_state("Simulation");
            NX_CHECK(state.has_value() && state->has_value());
            if (state.has_value() && state->has_value()) {
                // @scenario app/supervision#Group state is read without blocking
                NX_CHECK(std::string((*state)->state) == "Run");
            }
        }
    }
    ::unsetenv("NEXIGEN_RUN_ID");
}

void test_supervised_entity_group_state_edges() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const auto checkpoint_name =
        com::ServiceName::create(("Nexigen/Test/EdgeCheckpoint/" + suffix).c_str());
    const auto health_name =
        com::ServiceName::create(("Nexigen/Test/EdgeHealth/" + suffix).c_str());
    NX_CHECK(checkpoint_name.has_value() && health_name.has_value());
    if (!checkpoint_name.has_value() || !health_name.has_value()) {
        return;
    }

    // A present-but-invalid inherited run id rejects entity creation.
    ::setenv("NEXIGEN_RUN_ID", "bad/id", 1);
    const auto rejected =
        phm::SupervisedEntity::create(*node, "camera", *checkpoint_name, *health_name);
    NX_CHECK(!rejected.has_value());
    if (!rejected.has_value()) {
        NX_CHECK(rejected.error() == com::Error::InvalidArgument);
    }
    ::unsetenv("NEXIGEN_RUN_ID");

    auto entity = phm::SupervisedEntity::create(*node, "camera", *checkpoint_name, *health_name);
    NX_CHECK(entity.has_value());
    if (!entity.has_value()) {
        return;
    }
    // No published SM field yet: opening the cached listener reports no state.
    const auto absent = entity->current_group_state("Simulation");
    NX_CHECK(absent.has_value());
    if (absent.has_value()) {
        NX_CHECK(!absent->has_value());
    }

    const auto status_name = com::ServiceName::create("Nexigen/SM/Status");
    NX_CHECK(status_name.has_value());
    if (!status_name.has_value()) {
        return;
    }
    nexigen::contracts::SmStatusSnapshot stale{};
    stale.version = nexigen::contracts::kSmStatusVersion;
    stale.mono_ns = 1U;
    stale.group_count = 1U;
    stale.groups[0].set_name("Simulation");
    stale.groups[0].set_state("Run");
    auto field =
        com::Field<nexigen::contracts::SmStatusSnapshot>::create(*node, *status_name, stale);
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }
    const auto stale_state = entity->current_group_state("Simulation");
    NX_CHECK(stale_state.has_value());
    if (stale_state.has_value()) {
        NX_CHECK(!stale_state->has_value());
    }

    // Fresh snapshot with a 32-byte state name exercises truncation into the payload.
    nexigen::contracts::SmStatusSnapshot fresh = stale;
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) == 0) {
        fresh.mono_ns = static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
                        static_cast<std::uint64_t>(ts.tv_nsec);
    }
    const std::string long_state(32, 'S');
    fresh.groups[0].set_state(long_state);
    NX_CHECK(field->set(fresh).has_value());
    const auto truncated = entity->current_group_state("Simulation");
    NX_CHECK(truncated.has_value());
    if (truncated.has_value() && truncated->has_value()) {
        NX_CHECK(std::string_view((*truncated)->state) ==
                 std::string_view(long_state).substr(0U, 31U));
    }
}

} // namespace

int main() {
    test_manifest_spool_fields();
    test_manifest_placement_fields();
    test_resolved_background_fallback();
    test_security_event_schema();
    test_fault_storage_open_failure();
    test_phm_manifest_suite_scope();
    test_supervised_entity_suite_group_state();
    test_supervised_entity_group_state_edges();
    std::printf("phm observability: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario phm/identity#Descriptor matches payload layout
// @scenario phm/identity#Event payload remains trivially copyable
// @scenario phm/identity#Schema helper is conversion-compatible
// @scenario phm/manifest#Telemetry spool defaults apply when omitted
// @scenario phm/manifest#Hostile spool JSON is ignored
// @scenario phm/manifest#Invalid spool budget is rejected
// @scenario phm/manifest#Spool settings round-trip and render
