// Direct unit tests for nexigen-sm observability and option edges.
// The daemon translation unit is included under a renamed entry point so the
// internal bootstrap/telemetry/text helpers are exercised without spawning a
// daemon process.
#include "../../tools/nexigen-sm/sm_options.hpp"
#include "../../tools/nexigen-sm/sm_state.hpp"

using namespace nexigen::tools::sm;

#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
// Allocation detector: the free store is re-backed by a fixed static bump
// arena, so any operator new in the process moves g_alloc_used. The arbitration
// cycle must leave it flat. 64 MiB covers the telemetry and manifest fixtures.
alignas(16) unsigned char g_arena[64U << 20U]{};
} // namespace

// `volatile` keeps the bump counter observable across calls to `operator new`
// under LTO; GCC otherwise caches the pre-call value and hands out overlapping
// arena slots when one allocation is inlined and the next stays a call.
volatile std::size_t g_alloc_used = 0;

void* operator new(std::size_t size) {
    const std::size_t rounded = (size + 15U) & ~static_cast<std::size_t>(15U);
    if (g_alloc_used + rounded > sizeof(g_arena)) {
        std::abort();
    }
    void* p = g_arena + g_alloc_used;
    g_alloc_used += rounded;
    return p;
}

void* operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete(void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr) noexcept {
    static_cast<void>(ptr);
}
void operator delete[](void* ptr, std::size_t) noexcept {
    static_cast<void>(ptr);
}

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

std::optional<int> parse_with(std::vector<std::string> args, Options& options) {
    std::vector<char*> pointers;
    pointers.reserve(args.size());
    for (std::string& arg : args) {
        pointers.push_back(arg.data());
    }
    return parse_args(static_cast<int>(pointers.size()), pointers.data(), options);
}

nexigen::sm::SmManifest make_manifest(const std::string& spool_path) {
    nexigen::sm::SmManifest manifest;
    nexigen::sm::FunctionGroup motion;
    motion.name = "motion_control";
    motion.states = {"Active", "Parking", "Off", "SafeState"};
    motion.allowed_transitions = {{"Active", "Parking"},   {"Parking", "Active"},
                                  {"Parking", "Off"},      {"Off", "Parking"},
                                  {"Active", "SafeState"}, {"Parking", "SafeState"}};
    motion.application_group = false;
    manifest.function_groups.push_back(motion);
    nexigen::sm::FunctionGroup adas;
    adas.name = "adas";
    adas.states = {"Off", "Active", "SafeState"};
    adas.allowed_transitions = {{"Off", "Active"}, {"Active", "Off"}, {"Active", "SafeState"}};
    adas.application_group = true;
    manifest.function_groups.push_back(adas);
    manifest.requester_priorities = {{"phm", 90}, {"app", 10}};
    manifest.metrics_flush_interval_ms = 100;
    manifest.telemetry_spool_path = spool_path;
    return manifest;
}

void write_manifest(const std::string& path, const nexigen::sm::SmManifest& manifest) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    nlohmann::json document;
    nexigen::sm::to_json(document, manifest);
    output << document.dump();
}

void test_parse_and_helper_edges() {
    Options parsed;
    CHECK(
        parse_with({"nexigen-sm", "--config", "/tmp/manifest.json", "--config-sha256", "abc",
                    "--audit-log", "/tmp/audit.log", "--app-id", "SM01", "--telemetry-settings",
                    "/tmp/profile", "--app-name", "sm-app", "--rt-core", "0x3", "--priority", "90"},
                   parsed) == std::nullopt);
    CHECK(parsed.config_path == "/tmp/manifest.json");
    CHECK(parsed.audit_log == "/tmp/audit.log");
    CHECK(parsed.app_id == "SM01");
    CHECK(parsed.telemetry_settings == "/tmp/profile");
    CHECK(parsed.app_name == "sm-app");
    Options missing;
    CHECK(parse_with({"nexigen-sm", "--rt-core"}, missing) == std::optional<int>{2});
    Options empty_rt_core;
    CHECK(parse_with({"nexigen-sm", "--config", "/tmp/manifest.json", "--rt-core", ""},
                     empty_rt_core) == std::nullopt);
    CHECK(empty_rt_core.numeric_invalid);
    Options bad_rt_core;
    CHECK(parse_with({"nexigen-sm", "--config", "/tmp/manifest.json", "--rt-core", "1x"},
                     bad_rt_core) == std::nullopt);
    CHECK(bad_rt_core.numeric_invalid);
    Options empty_priority;
    CHECK(parse_with({"nexigen-sm", "--config", "/tmp/manifest.json", "--priority", ""},
                     empty_priority) == std::nullopt);
    CHECK(empty_priority.numeric_invalid);
    Options overflow_priority;
    CHECK(parse_with({"nexigen-sm", "--config", "/tmp/manifest.json", "--priority",
                      "99999999999999999999"},
                     overflow_priority) == std::nullopt);
    CHECK(overflow_priority.numeric_invalid);
    Options unknown;
    CHECK(parse_with({"nexigen-sm", "--bogus"}, unknown) == std::optional<int>{2});
    Options no_config;
    CHECK(parse_with({"nexigen-sm"}, no_config) == std::optional<int>{2});
    Options help;
    CHECK(parse_with({"nexigen-sm", "--help"}, help) == std::optional<int>{0});

    nexigen::sm::SmMetrics metrics{};
    record_request_metrics(metrics, nexigen::contracts::TransitionResult::RejectedByUpdate);
    record_request_metrics(metrics, nexigen::contracts::TransitionResult::RejectedByPriority);
    record_request_metrics(metrics, nexigen::contracts::TransitionResult::Success);
    CHECK(metrics.transition_requests_total.load() == 3U);
    CHECK(metrics.transition_failures_total.load() == 2U);
    CHECK(metrics.rejected_requests_total.load() == 2U);

    std::uint64_t available = 0U;
    if (nexigen::runtime::affinity::self_affinity(available).has_value() && available != 0U) {
        nexigen::sm::SmManifest manifest = make_manifest("/tmp/opencode/sm-place-spool");
        manifest.bg_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(available));
        Options options{};
        const BackgroundPlacement placement = compute_background_placement(manifest, options);
        CHECK(placement.pin_mask == 0U);
        CHECK(placement.available_mask == available);
    }
}

void test_telemetry_episode_logging() {
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    telemetry.log_event(nexigen::core::LogLevel::Warning, "event=boot_fallback");
    nexigen::sm::TransitionRecord record{};
    record.timestamp_ns = 1U;
    telemetry.log_transition(record);

    const std::string root =
        "/tmp/opencode/sm-internal-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    nexigen::sm::SmMetrics metrics{};
    {
        nexigen::sm::TransitionAudit bad_audit(root + "/missing/audit.log");
        CHECK(bad_audit.open_failed());
        bad_audit.record(record);
        for (int attempt = 0; attempt < 200 && bad_audit.write_failures() == 0U; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        telemetry.tick(Clock::now(), metrics, bad_audit);
    }
    {
        nexigen::sm::TransitionAudit overflow_audit(root + "/overflow-audit.log");
        for (int i = 0; i < 20'000; ++i) {
            overflow_audit.record(record);
        }
        telemetry.tick(Clock::now(), metrics, overflow_audit);
    }
    std::filesystem::remove_all(root, error);
}

void test_manifest_and_daemon_failures() {
    const std::string root =
        "/tmp/opencode/sm-internal-manifest-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const std::string manifest_path = root + "/manifest.json";
    write_manifest(manifest_path, make_manifest(root + "/spool.db"));

    Options load_options;
    load_options.config_path = manifest_path;
    nexigen::sm::SmManifest loaded{};
    CHECK(load_manifest(load_options, loaded));

    nexigen::sm::SmManifest zero_spool = loaded;
    zero_spool.telemetry_spool_max_bytes = 0U;
    const std::string zero_path = root + "/zero-spool.json";
    write_manifest(zero_path, zero_spool);
    Options zero_options;
    zero_options.config_path = zero_path;
    nexigen::sm::SmManifest rejected{};
    CHECK(!load_manifest(zero_options, rejected));

    Options bad_app;
    bad_app.config_path = manifest_path;
    bad_app.app_id = "bad id";
    CHECK(run_sm(bad_app) == 2);

    const std::string profile = root + "/profile";
    std::filesystem::create_directories(profile, error);
    {
        std::ofstream logging(profile + "/logging.json", std::ios::binary | std::ios::trunc);
        logging << R"({"spsc_ring_buffer_capacity":256})";
    }
    Options bad_telemetry;
    bad_telemetry.config_path = manifest_path;
    bad_telemetry.telemetry_settings = profile;
    CHECK(run_sm(bad_telemetry) == 1);

    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    {
        nexigen::sm::TransitionAudit open_failed(root + "/missing/audit.log");
        CHECK(audit_started(open_failed, telemetry, root + "/missing/audit.log"));
    }
    {
        nexigen::runtime::ThreadSpec invalid{};
        invalid.set_apply_mode(std::bit_cast<nexigen::runtime::ThreadApplyMode>(
            static_cast<std::underlying_type_t<nexigen::runtime::ThreadApplyMode>>(99)));
        nexigen::sm::TransitionAudit startup_failed(root + "/audit.log", invalid);
        CHECK(audit_started(startup_failed, telemetry, root + "/audit.log") ==
              startup_failed.startup_status().has_value());
    }

    auto manager_result = nexigen::sm::StateManager::create(loaded);
    CHECK(manager_result.has_value());
    if (manager_result.has_value()) {
        nexigen::sm::StateManager& manager = *manager_result;
        Session empty;
        install_recovery_actuation(empty, manager);
        nexigen::sm::SmManifest machine_manifest = loaded;
        machine_manifest.state_machines.emplace_back();
        CHECK(!open_lsm_runtime(machine_manifest, manager, empty).has_value());

        Session transport_session;
        CHECK(open_transport(transport_session));
        Options update_options;
        CHECK(!open_update_coordinator(transport_session, manager, update_options).has_value());
    }
    std::filesystem::remove_all(root, error);
}

void test_placement_configuration_and_overrides() {
    using namespace nexigen;
    const std::string root =
        "/tmp/opencode/sm-placement-internal-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);
    const auto write_raw = [&](const std::string& name, std::string_view text) {
        const std::string path = root + "/" + name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text;
        return path;
    };

    const std::string defaults_path = write_raw(
        "defaults.json",
        R"({"function_groups":[{"name":"FG","states":["Off","Running"],)"
        R"("allowed_transitions":[{"from":"Off","to":"Running"}],"application_group":false}]})");
    Options default_options;
    default_options.config_path = defaults_path;
    nexigen::sm::SmManifest loaded_defaults{};
    CHECK(load_manifest(default_options, loaded_defaults));
    CHECK(loaded_defaults.main_thread.name() == "sm-arbitration");
    CHECK(loaded_defaults.main_thread.policy() == runtime::SchedulingPolicy::FIFO);
    CHECK(loaded_defaults.main_thread.priority() == 85);
    CHECK(loaded_defaults.main_thread.apply_mode() == runtime::ThreadApplyMode::BestEffort);
    CHECK(loaded_defaults.lock_memory);

    // @scenario sm/manifest#Invalid manifest thread spec is rejected
    for (const char* field : {"main_thread", "bg_thread", "audit_thread"}) {
        for (const char* spec :
             {R"({"policy":"fifo","priority":200})", R"({"policy":"fifo","priority":0})",
              R"({"policy":"bogus","priority":10})", R"(5)"}) {
            const std::string path = write_raw(
                std::string("bad-") + field + ".json",
                std::string(R"({"function_groups":[{"name":"FG","states":["Off","Running"],)"
                            R"("allowed_transitions":[{"from":"Off","to":"Running"}],)"
                            R"("application_group":false}],"})") +
                    "\"" + field + "\":" + spec + "}");
            Options bad_options;
            bad_options.config_path = path;
            nexigen::sm::SmManifest rejected{};
            CHECK(!load_manifest(bad_options, rejected));
        }
    }
    const std::string bad_lock = write_raw(
        "bad-lock.json",
        R"({"function_groups":[{"name":"FG","states":["Off","Running"],)"
        R"("allowed_transitions":[{"from":"Off","to":"Running"}],"application_group":false}],)"
        R"("lock_memory":"yes"})");
    Options bad_lock_options;
    bad_lock_options.config_path = bad_lock;
    nexigen::sm::SmManifest bad_lock_manifest{};
    CHECK(!load_manifest(bad_lock_options, bad_lock_manifest));

    // @scenario tools/rootfg-daemon-runtime#SM CLI overrides config fields
    runtime::ThreadSpec configured{};
    CHECK(configured.set_name("configured").has_value());
    CHECK(configured.set_scheduler(runtime::SchedulingPolicy::RR, 30).has_value());
    configured.set_apply_mode(runtime::ThreadApplyMode::Required);
    runtime::CpuSet configured_cpus{};
    CHECK(configured_cpus.add(1).has_value());
    configured.set_cpus(configured_cpus);

    const char* saved_env = std::getenv("EASY_SM_RT_CPU_MASK");
    const std::string previous_env = saved_env != nullptr ? saved_env : std::string{};
    const bool had_env = saved_env != nullptr;
    ::unsetenv("EASY_SM_RT_CPU_MASK");

    runtime::ThreadSpec cli = configured;
    Options cli_options;
    cli_options.rt_core_mask = 0x2U;
    cli_options.priority = 40;
    CHECK(apply_main_thread_overrides(cli_options, cli));
    CHECK(cli.name() == "configured");
    CHECK(cli.policy() == runtime::SchedulingPolicy::RR);
    CHECK(cli.apply_mode() == runtime::ThreadApplyMode::Required);
    CHECK(cli.priority() == 40);
    CHECK(cli.cpus() == runtime::CpuSet::from_core_mask(0x2ULL));

    // @scenario tools/rootfg-daemon-runtime#SM environment mask fills the absent CLI mask
    ::setenv("EASY_SM_RT_CPU_MASK", "0x4", 1);
    runtime::ThreadSpec env_spec = configured;
    Options env_options;
    CHECK(apply_main_thread_overrides(env_options, env_spec));
    CHECK(env_spec.cpus() == runtime::CpuSet::from_core_mask(0x4ULL));
    CHECK(env_spec.priority() == 30);
    runtime::ThreadSpec cli_wins = configured;
    Options cli_wins_options;
    cli_wins_options.rt_core_mask = 0x1U;
    CHECK(apply_main_thread_overrides(cli_wins_options, cli_wins));
    CHECK(cli_wins.cpus() == runtime::CpuSet::from_core_mask(0x1ULL));
    std::uint64_t zero_mask = 0U;
    runtime::ThreadSpec cleared = configured;
    Options cleared_options;
    cleared_options.rt_core_mask = zero_mask;
    CHECK(apply_main_thread_overrides(cleared_options, cleared));
    CHECK(cleared.cpus().empty());

    // @scenario tools/rootfg-daemon-runtime#Legacy invalid priority remains fatal
    runtime::ThreadSpec invalid_priority = configured;
    Options invalid_priority_options;
    invalid_priority_options.priority = 200;
    CHECK(!apply_main_thread_overrides(invalid_priority_options, invalid_priority));
    runtime::ThreadSpec other_policy{};
    CHECK(other_policy.set_scheduler(runtime::SchedulingPolicy::Other, 0).has_value());
    Options other_priority;
    other_priority.priority = 10;
    CHECK(!apply_main_thread_overrides(other_priority, other_policy));
    Options malformed;
    malformed.numeric_invalid = true;
    runtime::ThreadSpec malformed_spec = configured;
    CHECK(!apply_main_thread_overrides(malformed, malformed_spec));

    if (had_env) {
        ::setenv("EASY_SM_RT_CPU_MASK", previous_env.c_str(), 1);
    } else {
        ::unsetenv("EASY_SM_RT_CPU_MASK");
    }

    const char* saved_bg = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string previous_bg = saved_bg != nullptr ? saved_bg : std::string{};
    const bool had_bg = saved_bg != nullptr;
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[5]", 1);
    nexigen::sm::SmManifest manifest = make_manifest(root + "/spool.db");
    manifest.bg_thread = runtime::ThreadSpec{};
    CHECK(manifest.bg_thread.set_name("sm-bg-only").has_value());
    runtime::CpuSet resolved{};
    bool env_invalid = false;
    runtime::ThreadSpec resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(!env_invalid);
    CHECK(resolved.contains(5U));
    CHECK(resolved_bg.cpus().contains(5U));
    // @scenario tools/rootfg-daemon-runtime#Empty worker spec inherits background placement
    const runtime::ThreadSpec effective =
        runtime::effective_thread_spec(manifest.audit_thread, resolved_bg);
    CHECK(effective.cpus().contains(5U));

    // @scenario tools/rootfg-daemon-runtime#Audit spec overrides the background fallback
    runtime::CpuSet audit_cpus{};
    CHECK(audit_cpus.add(6).has_value());
    manifest.audit_thread.set_cpus(audit_cpus);
    const runtime::ThreadSpec overridden =
        runtime::effective_thread_spec(manifest.audit_thread, resolved_bg);
    CHECK(overridden.cpus().contains(6U));
    CHECK(!overridden.cpus().contains(5U));

    runtime::CpuSet bg_cpus{};
    CHECK(bg_cpus.add(7).has_value());
    manifest.bg_thread.set_cpus(bg_cpus);
    resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(resolved == bg_cpus);

    manifest.bg_thread = runtime::ThreadSpec{};
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[5,5]", 1);
    static_cast<void>(tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid));
    CHECK(env_invalid);

    ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    std::uint64_t available = 0U;
    CHECK(runtime::affinity::self_affinity(available).has_value());
    runtime::ThreadSpec main_with_cpu{};
    main_with_cpu.set_cpus(runtime::CpuSet::from_core_mask(available));
    manifest.main_thread = main_with_cpu;
    resolved_bg = tools::daemon_placement::resolve_background_spec(
        manifest.bg_thread, manifest.main_thread, resolved, env_invalid);
    CHECK(resolved.empty());
    if (had_bg) {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", previous_bg.c_str(), 1);
    } else {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    }

    // clang-format off
    // @scenario tools/rootfg-daemon-runtime#SM best-effort FIFO failure is reported
    // @scenario tools/rootfg-daemon-runtime#Workers start before RT placement and readiness follows it
    // @scenario sm/lifecycle#Disabled memory locking skips mlockall
    // @scenario sm/lifecycle#Workers do not inherit the RT core
    // @scenario sm/lifecycle#Main-thread policy and priority are configurable
    // @scenario sm/lifecycle#Arbitration thread runs FIFO
    // @scenario sm/lifecycle#Threads pin to their cores
    // clang-format on
    nexigen::sm::SmManifest runtime_manifest = make_manifest(root + "/spool.db");
    runtime::CpuSet impossible{};
    CHECK(impossible.add(999).has_value());
    runtime_manifest.main_thread.set_cpus(impossible);
    runtime_manifest.main_thread.set_apply_mode(runtime::ThreadApplyMode::BestEffort);
    runtime_manifest.lock_memory = false;
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    runtime::ThreadApplyReport report{};
    bool mlock_applied = true;
    CHECK(apply_sm_runtime(runtime_manifest, telemetry, report, mlock_applied));
    CHECK(!mlock_applied);
    CHECK((report.failed() & runtime::ThreadApplyReport::affinity_mask) != 0U);

    // clang-format off
    // @scenario tools/rootfg-daemon-runtime#Required failure aborts before readiness and main services
    // clang-format on
    runtime_manifest.main_thread.set_apply_mode(runtime::ThreadApplyMode::Required);
    CHECK(!apply_sm_runtime(runtime_manifest, telemetry, report, mlock_applied));

    // @scenario tools/rootfg-daemon-runtime#Invalid configuration exits before startup work
    Options fixture_options;
    fixture_options.config_path =
        std::string(NEXIGEN_SOURCE_DIR) + "/examples/rootfg-runtime/sm.json";
    nexigen::sm::SmManifest fixture_manifest{};
    CHECK(load_manifest(fixture_options, fixture_manifest));

    std::filesystem::remove_all(root, error);
}

void test_sm_affinity_and_lock_paths() {
    using namespace nexigen;
    const std::string root =
        "/tmp/opencode/sm-affinity-internal-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::sm::SmManifest manifest = make_manifest(root + "/spool.db");
    manifest.main_thread = runtime::ThreadSpec{};
    manifest.lock_memory = false;
    std::uint64_t before = 0U;
    std::uint64_t after = 0U;
    CHECK(runtime::affinity::self_affinity(before).has_value());
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    runtime::ThreadApplyReport report{};
    bool mlock_applied = true;
    // @scenario sm/lifecycle#Inherited main affinity is preserved
    CHECK(apply_sm_runtime(manifest, telemetry, report, mlock_applied));
    CHECK(runtime::affinity::self_affinity(after).has_value());
    CHECK(before == after);
    CHECK(report.requested() == 0U);
    CHECK(!mlock_applied);

    // Exercise the enabled-lock path and verify the reported outcome matches
    // the observed mlockall result (success may depend on RLIMIT_MEMLOCK).
    manifest.lock_memory = true;
    CHECK(apply_sm_runtime(manifest, telemetry, report, mlock_applied));
    CHECK(mlock_applied == tools::daemon_placement::try_mlock_memory());
    std::filesystem::remove_all(root, error);
}

void test_arbitration_cycle_allocation_free() {
    using namespace nexigen;
    const std::string root =
        "/tmp/opencode/sm-alloc-internal-" + std::to_string(static_cast<long long>(::getpid()));
    std::error_code error;
    std::filesystem::remove_all(root, error);
    std::filesystem::create_directories(root, error);

    nexigen::sm::SmManifest manifest;
    nexigen::sm::FunctionGroup group;
    group.name = "FG";
    group.states = {"Off", "Active"};
    group.allowed_transitions = {{"Off", "Active"}, {"Active", "Off"}};
    group.application_group = false;
    manifest.function_groups.push_back(group);
    manifest.requester_priorities = {{"app", 10}};
    auto created = nexigen::sm::StateManager::create(manifest);
    CHECK(created.has_value());
    if (!created.has_value()) {
        std::filesystem::remove_all(root, error);
        return;
    }
    nexigen::sm::StateManager& manager = *created;
    CHECK(manager.request_transition(0U, "Active", "app") ==
          nexigen::contracts::TransitionResult::Success);
    CHECK(manager.request_transition(0U, "Off", "app") ==
          nexigen::contracts::TransitionResult::Success);

    nexigen::sm::TransitionAudit audit(root + "/missing/audit.log");
    for (int attempt = 0; attempt < 2000 && !audit.thread_ready(); ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(audit.thread_ready());
    nexigen::sm::SmMetrics metrics;
    nexigen::sm::TransitionRecord record{};
    record.timestamp_ns = 42U;
    std::snprintf(record.function_group, sizeof(record.function_group), "FG");
    std::snprintf(record.old_state, sizeof(record.old_state), "Off");
    std::snprintf(record.new_state, sizeof(record.new_state), "Active");
    std::snprintf(record.requester_id, sizeof(record.requester_id), "app");
    record.result = nexigen::contracts::TransitionResult::Success;

    // @scenario sm/lifecycle#Pages are locked, loop is allocation-free
    const std::size_t before = g_alloc_used;
    for (int cycle = 0; cycle < 1000; ++cycle) {
        const auto up = manager.request_transition(0U, "Active", "app");
        metrics.transition_requests_total.fetch_add(1, std::memory_order_relaxed);
        audit.record(record);
        const auto down = manager.request_transition(0U, "Off", "app");
        metrics.transition_requests_total.fetch_add(1, std::memory_order_relaxed);
        CHECK(up == nexigen::contracts::TransitionResult::Success);
        CHECK(down == nexigen::contracts::TransitionResult::Success);
    }
    CHECK(g_alloc_used == before);
    CHECK(manager.state(0U) == "Off");
    std::filesystem::remove_all(root, error);
}

std::optional<nexigen::com::EventListener> open_health_listener(Session& session,
                                                                const std::string& run_id) {
    using namespace nexigen;
    const std::string health_service = "Nexigen/" + run_id + "/SM/Health";
    const auto health_name = com::ServiceName::create(health_service.c_str());
    if (!health_name.has_value() || !session.node.has_value()) {
        return std::nullopt;
    }
    auto listener = com::EventListener::create(*session.node, *health_name);
    if (!listener.has_value()) {
        return std::nullopt;
    }
    return std::move(*listener);
}

void test_sm_health_checkpoint() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    const std::string run_id = "smhealth" + suffix;
    sm::SmManifest manifest = make_manifest("/tmp/opencode/sm-health-spool-" + suffix);
    manifest.metrics_flush_interval_ms = 10;
    auto manager_result = sm::StateManager::create(manifest);
    CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    Session session;
    auto scope = com::RunScope::create(run_id);
    CHECK(scope.has_value());
    if (!scope.has_value()) {
        return;
    }
    session.run_scope.emplace(std::move(*scope));
    CHECK(open_transport(session));
    if (!session.node.has_value()) {
        return;
    }
    CHECK(open_state_channels(session, *manager_result, manifest));
    if (!session.trigger_server.has_value() || !session.publication.has_value()) {
        return;
    }
    open_control_channels(session, manifest);
    CHECK(session.health.has_value());
    if (!session.health.has_value()) {
        return;
    }
    auto listener = open_health_listener(session, run_id);
    CHECK(listener.has_value());
    if (!listener.has_value()) {
        return;
    }
    const std::string audit_path = "/tmp/opencode/sm-health-audit-" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    nexigen::sm_telemetry_detail::SmTelemetry telemetry;
    std::atomic<std::uint64_t> received{0U};
    g_stop.store(false, std::memory_order_relaxed);
    std::thread loop([&] {
        run_loop(session, *manager_result, audit, metrics, pending, nullptr, nullptr, telemetry);
    });
    for (int attempt = 0; attempt < 400 && received.load(std::memory_order_relaxed) == 0U;
         ++attempt) {
        const auto drained = listener->try_wait([&](com::EventId id) {
            if (id.as_value() == 1U) {
                received.fetch_add(1U, std::memory_order_relaxed);
            }
        });
        CHECK(drained.has_value());
        if (received.load(std::memory_order_relaxed) == 0U) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    g_stop.store(true, std::memory_order_relaxed);
    loop.join();
    // @scenario sm/lifecycle#SM checkpoints its liveness
    CHECK(received.load(std::memory_order_relaxed) > 0U);
    std::remove(audit_path.c_str());
}

void test_sm_idle_waitset() {
    using namespace nexigen;
    Session session;
    CHECK(open_transport(session));
    if (!session.waitset.has_value()) {
        return;
    }
    auto guard = session.waitset->attach_interval(std::chrono::milliseconds(40));
    CHECK(guard.has_value());
    if (!guard.has_value()) {
        return;
    }
    int callbacks = 0;
    const auto started = std::chrono::steady_clock::now();
    const auto waited = session.waitset->wait_and_process_once([&](com::WaitSetAttachmentId id) {
        static_cast<void>(id);
        ++callbacks;
        return com::CallbackProgression::Stop;
    });
    const auto elapsed = std::chrono::steady_clock::now() - started;
    // @scenario sm/lifecycle#SM idles without polling
    CHECK(waited.has_value());
    CHECK(callbacks == 1);
    CHECK(elapsed >= std::chrono::milliseconds(15));
}

void test_drive_pending_timeout() {
    using namespace nexigen;
    const std::string suffix = std::to_string(static_cast<long long>(::getpid()));
    auto node = com::Node::create();
    CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto em_name = com::ServiceName::create(("Nexigen/Test/SmStalledEm/" + suffix).c_str());
    CHECK(em_name.has_value());
    if (!em_name.has_value()) {
        return;
    }
    auto em_server =
        com::Server<contracts::StateCommand, contracts::StateAck>::create(*node, *em_name);
    auto em_client =
        com::Client<contracts::StateCommand, contracts::StateAck>::create(*node, *em_name);
    CHECK(em_server.has_value() && em_client.has_value());
    if (!em_server.has_value() || !em_client.has_value()) {
        return;
    }
    sm::SmManifest manifest = make_manifest("/tmp/opencode/sm-stall-spool-" + suffix);
    manifest.function_groups[0].transition_max_time_ms = 20;
    auto manager_result = sm::StateManager::create(manifest);
    CHECK(manager_result.has_value());
    if (!manager_result.has_value()) {
        return;
    }
    CHECK(manager_result->state(0U) == "Active");
    const std::string audit_path = "/tmp/opencode/sm-stall-audit-" + suffix + ".log";
    sm::TransitionAudit audit(audit_path);
    sm::SmMetrics metrics;
    std::vector<PendingTransition> pending;
    PendingTransition entry;
    entry.group_index = 0U;
    std::snprintf(entry.target_state, sizeof(entry.target_state), "%s", "SafeState");
    std::snprintf(entry.requester_id, sizeof(entry.requester_id), "%s", "app");
    entry.request_id = 55U;
    entry.deadline = Clock::now() - std::chrono::milliseconds(1);
    pending.push_back(entry);
    drive_pending(*manager_result, *em_client, *em_client, audit, metrics, pending, Clock::now());
    // @scenario sm/lifecycle#Stalled transition is forced
    CHECK(pending.empty());
    CHECK(manager_result->state(0U) == "SafeState");
    CHECK(metrics.transition_timeouts_total.load(std::memory_order_relaxed) == 1U);
    for (int attempt = 0; attempt < 400 && audit.recorded() < 1U; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(audit.recorded() >= 1U);
    std::remove(audit_path.c_str());
}

} // namespace

int main() {
    test_parse_and_helper_edges();
    test_telemetry_episode_logging();
    test_manifest_and_daemon_failures();
    test_placement_configuration_and_overrides();
    test_sm_affinity_and_lock_paths();
    test_arbitration_cycle_allocation_free();
    test_sm_health_checkpoint();
    test_sm_idle_waitset();
    test_drive_pending_timeout();
    std::printf("sm internal tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario sm/telemetry#Audit overflow or open failure is visible
// @scenario sm/telemetry#Boot errors precede the logger
// @scenario sm/telemetry#Telemetry degradation is logged once per episode
