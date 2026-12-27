// nexigen::tools::bridge — configuration, placement, and capacity tests.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "nexigen/tools/bridge/bridge_config.hpp"

namespace bridge = nexigen::tools::bridge;
namespace core = nexigen::core;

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

nlohmann::json valid_document() {
    return nlohmann::json{
        {"version", 1},
        {"process", "metrics_bridge"},
        {"run_id", "run-01"},
        {"app_name", "metrics_bridge"},
        {"app_id", "BRIDGE"},
        {"metrics_service", "Nexigen/run-01/Metrics"},
        {"log_service", "Nexigen/run-01/Log"},
        {"em_state_service", "Nexigen/run-01/EM/State/metrics_bridge"},
        {"phm_checkpoint_service", "Nexigen/run-01/PHM/BRIDGE"},
        {"phm_health_service", "Nexigen/run-01/PHM/BRIDGE/health"},
        {"probe_socket", ""},
        {"probe_token_file", ""},
        {"max_series", 128},
        {"sample_interval_ms", 1000},
        {"publish_interval_ms", 5000},
        {"detail", false},
        {"lifetime_stats", false},
        {"base_families",
         nlohmann::json::array({"cpu", "memory", "disk", "net", "thermal", "power"})},
        {"spool_path", "/tmp/nexigen-bridge-spool"},
        {"spool_max_bytes", 16777216ULL},
        {"bridge_meter", "bridge"},
        {"bridge_meter_version", "1"},
        {"bridge_self_series_prefix", "bridge."},
        {"logger_counters", true},
        {"threads", nlohmann::json::object()},
        {"background_cpus", nlohmann::json::array()},
        {"cpus", nlohmann::json::array()},
        {"resource_group", ""},
        {"allow_rt_priority", false},
        {"cpu_quota_us", 0},
        {"cpu_period_us", 0},
        {"memory_limit_mb", 0},
        {"memory_max_mb", 0},
        {"working_dir", ""},
        {"time_base_segment", ""},
        {"telemetry_settings_path", "/tmp/nexigen-telemetry"},
    };
}

void test_valid_config_and_capacities() {
    // @scenario tools/nexigen-metrics-bridge#Derived capacities admit catalog and self-series
    bridge::BridgeConfig config{};
    const nlohmann::json document = valid_document();
    const auto parsed_status = bridge::parse_bridge_config(document, config);
    if (!parsed_status.has_value()) {
        std::fprintf(stderr, "parse error %s\n",
                     std::string(core::to_string(parsed_status.error())).c_str());
    }
    NX_CHECK(parsed_status.has_value());
    NX_CHECK(config.max_series == 128U);
    NX_CHECK(config.app_id.text() == "BRIDGE");
    NX_CHECK(config.metrics_service == "Nexigen/run-01/Metrics");

    const auto provider_result = bridge::derive_provider_config(config);
    NX_CHECK(provider_result.has_value());
    if (!provider_result.has_value()) {
        return;
    }
    const auto& provider = *provider_result;
    NX_CHECK(provider.collect_interval().count() == 0);
    NX_CHECK(provider.publish_unchanged());
    NX_CHECK(provider.capacity().max_meters() == bridge::F_kind.meters &&
             provider.capacity().max_meters() == 2U);
    NX_CHECK(provider.capacity().max_counters() == bridge::F_kind.counters &&
             provider.capacity().max_counters() == 6U);
    NX_CHECK(provider.capacity().max_gauges() == 0U);
    NX_CHECK(provider.capacity().max_statistics() == 128U);
    NX_CHECK(provider.capacity().max_states() == 129U);
    NX_CHECK(provider.capacity().max_observable_counters() ==
             128U + bridge::F_kind.observable_counters);
    NX_CHECK(provider.capacity().max_explicit_histograms() == 0U &&
             provider.capacity().max_exponential_histograms() == 0U);

    const std::uint64_t plan128 = bridge::startup_memory_plan_bytes(config);
    NX_CHECK(plan128 >= 4ULL * 1024ULL * 1024ULL && plan128 <= 7ULL * 1024ULL * 1024ULL);

    bridge::BridgeConfig large = config;
    large.max_series = 1024U;
    const auto large_provider_result = bridge::derive_provider_config(large);
    NX_CHECK(large_provider_result.has_value());
    if (!large_provider_result.has_value()) {
        return;
    }
    const auto& large_provider = *large_provider_result;
    NX_CHECK(large_provider.capacity().max_statistics() == 1024U);
    NX_CHECK(large_provider.capacity().max_states() == 1025U);
    NX_CHECK(large_provider.capacity().max_observable_counters() ==
             1024U + bridge::F_kind.observable_counters);
    const std::uint64_t plan1024 = bridge::startup_memory_plan_bytes(large);
    NX_CHECK(plan1024 >= 32ULL * 1024ULL * 1024ULL && plan1024 <= 34ULL * 1024ULL * 1024ULL);
    NX_CHECK(large_provider.capacity().max_counters() >= 6U);

    bridge::BridgeConfig invalid_provider = config;
    invalid_provider.max_series = 70'000U;
    NX_CHECK(!bridge::validate_provider_config(invalid_provider).has_value());
    NX_CHECK(bridge::provider_memory_plan_bytes(invalid_provider) == 0U);
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(invalid_provider, 0U, 0U)) ==
             "provider_config_invalid");
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(config, 0U, 0U)).empty());
    NX_CHECK(bridge::validate_provider_config(config).has_value());
    bridge::BridgeConfig no_counter_config = config;
    no_counter_config.logger_counters = false;
    const auto no_counter_provider = bridge::derive_provider_config(no_counter_config);
    NX_CHECK(no_counter_provider.has_value() &&
             no_counter_provider->capacity().max_counters() == 0U);
}

void test_config_validation_and_redaction() {
    // @scenario tools/nexigen-metrics-bridge#Invalid placement fails before launch
    bridge::BridgeConfig config{};
    NX_CHECK(bridge::parse_bridge_config(valid_document(), config).has_value());

    nlohmann::json bad = valid_document();
    bad["max_series"] = 0;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["max_series"] = 1025;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["sample_interval_ms"] = 99;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["sample_interval_ms"] = 2001;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["publish_interval_ms"] = 999;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["publish_interval_ms"] = 60001;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["unknown_key"] = 1;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["metrics_service"] = "Nexigen/other-run/Metrics";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["em_state_service"] = "Nexigen/run-01/EM/State/other";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["phm_health_service"] = "Nexigen/run-01/PHM/BRIDGE/other";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["probe_socket"] = "/run/nexigen-probe/probe.sock";
    bad["probe_token_file"] = "";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = nlohmann::json::array();
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = nlohmann::json::array({"cpu", "cpu"});
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["spool_max_bytes"] = 1;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    NX_CHECK(!bridge::parse_bridge_config(nlohmann::json::array(), config).has_value());

    nlohmann::json token = valid_document();
    token["probe_socket"] = "/run/nexigen-probe/probe.sock";
    token["probe_token_file"] = "/etc/nexigen/probe.token";
    bridge::BridgeConfig with_token{};
    NX_CHECK(bridge::parse_bridge_config(token, with_token).has_value());
    NX_CHECK(with_token.to_string().find("probe.token") == std::string::npos);
    NX_CHECK(with_token.to_string().find("<redacted>") != std::string::npos);
}

void test_placement_and_rt_validation() {
    // @scenario tools/nexigen-metrics-bridge#RT scheduling requires opt-in and no CPU quota
    nlohmann::json doc = valid_document();
    doc["cpus"] = nlohmann::json::array({2U, 3U});
    doc["threads"] = {{"collector",
                       {{"name", "bridge-col"},
                        {"cpus", nlohmann::json::array({2U})},
                        {"policy", "fifo"},
                        {"priority", 10},
                        {"mode", "best_effort"}}}};
    bridge::BridgeConfig config{};
    NX_CHECK(!bridge::parse_bridge_config(doc, config).has_value());

    doc["allow_rt_priority"] = true;
    NX_CHECK(bridge::parse_bridge_config(doc, config).has_value());
    doc["cpu_quota_us"] = 50000;
    NX_CHECK(!bridge::parse_bridge_config(doc, config).has_value());
    doc["cpu_quota_us"] = 0;
    doc["threads"]["collector"]["cpus"] = nlohmann::json::array({4U});
    NX_CHECK(!bridge::parse_bridge_config(doc, config).has_value());
    doc["threads"]["collector"]["cpus"] = nlohmann::json::array({2U});
    doc["threads"]["collector"]["policy"] = "other";
    doc["threads"]["collector"]["priority"] = 0;
    NX_CHECK(bridge::parse_bridge_config(doc, config).has_value());

    // @scenario tools/nexigen-metrics-bridge#Memory limit below startup plan fails before publish
    nlohmann::json limited = valid_document();
    limited["max_series"] = 1024;
    limited["memory_limit_mb"] = 4;
    NX_CHECK(!bridge::parse_bridge_config(limited, config).has_value());
    limited["memory_limit_mb"] = 64;
    NX_CHECK(bridge::parse_bridge_config(limited, config).has_value());
    const std::uint64_t plan = bridge::startup_memory_plan_bytes(config);
    NX_CHECK(!bridge::validate_startup_memory_plan(config, plan - 1U).has_value());
    NX_CHECK(bridge::validate_startup_memory_plan(config, plan).has_value());
    NX_CHECK(bridge::validate_startup_memory_plan(config, 0U).has_value());
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(config, plan - 1U, 0U)) ==
             "memory_plan_exceeds_rlimit_as");
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(config, plan, plan - 1U)) ==
             "memory_plan_exceeds_cgroup_max");
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(config, plan, plan)).empty());
}

void test_environment_consistency() {
    bridge::BridgeConfig config{};
    NX_CHECK(bridge::parse_bridge_config(valid_document(), config).has_value());
    const char* const previous_run = std::getenv("NEXIGEN_RUN_ID");
    const char* const previous_app = std::getenv("NEXIGEN_APP_NAME");
    const char* const previous_pool = std::getenv("NEXIGEN_BACKGROUND_CPUS");
    const std::string saved_run = previous_run == nullptr ? std::string{} : previous_run;
    const std::string saved_app = previous_app == nullptr ? std::string{} : previous_app;
    const std::string saved_pool = previous_pool == nullptr ? std::string{} : previous_pool;

    ::setenv("NEXIGEN_RUN_ID", "run-01", 1);
    ::setenv("NEXIGEN_APP_NAME", "metrics_bridge", 1);
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[]", 1);
    NX_CHECK(config.validate().has_value());
    ::setenv("NEXIGEN_RUN_ID", "run-02", 1);
    NX_CHECK(!config.validate().has_value());
    ::setenv("NEXIGEN_RUN_ID", "run-01", 1);
    ::setenv("NEXIGEN_APP_NAME", "other", 1);
    NX_CHECK(!config.validate().has_value());
    ::setenv("NEXIGEN_APP_NAME", "metrics_bridge", 1);
    bridge::BridgeConfig with_pool = config;
    static_cast<void>(with_pool.background_cpus.add(2));
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[2]", 1);
    NX_CHECK(with_pool.validate().has_value());
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "[3]", 1);
    NX_CHECK(!with_pool.validate().has_value());
    ::setenv("NEXIGEN_BACKGROUND_CPUS", "not-json", 1);
    NX_CHECK(!with_pool.validate().has_value());

    if (previous_run == nullptr) {
        ::unsetenv("NEXIGEN_RUN_ID");
    } else {
        ::setenv("NEXIGEN_RUN_ID", saved_run.c_str(), 1);
    }
    if (previous_app == nullptr) {
        ::unsetenv("NEXIGEN_APP_NAME");
    } else {
        ::setenv("NEXIGEN_APP_NAME", saved_app.c_str(), 1);
    }
    if (previous_pool == nullptr) {
        ::unsetenv("NEXIGEN_BACKGROUND_CPUS");
    } else {
        ::setenv("NEXIGEN_BACKGROUND_CPUS", saved_pool.c_str(), 1);
    }
}

void test_config_parse_error_paths() {
    bridge::BridgeConfig config{};
    NX_CHECK(bridge::parse_bridge_config(valid_document(), config).has_value());

    // Optional keys may be omitted.
    nlohmann::json sparse = valid_document();
    sparse.erase("resource_group");
    sparse.erase("memory_max_mb");
    sparse.erase("lifetime_stats");
    bridge::BridgeConfig sparse_out{};
    NX_CHECK(bridge::parse_bridge_config(sparse, sparse_out).has_value());

    // Wrong-typed strings, oversized strings, embedded NUL and bad paths.
    nlohmann::json bad = valid_document();
    bad["process"] = 7;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["resource_group"] = std::string(5000, 'r');
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["resource_group"] = std::string("a\0b", 3);
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["process"] = "";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["process"] = std::string(64, 'p');
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["version"] = 2;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["run_id"] = "";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["app_name"] = "";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["app_name"] = std::string(64, 'a');
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["app_id"] = "bad id";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["app_id"] = "";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["probe_socket"] = "relative.sock";
    bad["probe_token_file"] = "/tmp/token";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["probe_socket"] = "/tmp/probe.sock";
    bad["probe_token_file"] = "relative-token";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = "cpu";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = nlohmann::json::array({7});
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = nlohmann::json::array({std::string(33, 'f')});
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["base_families"] = nlohmann::json::array({"bogus"});
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());

    // Numeric and boolean field parsing edge cases.
    bad = valid_document();
    bad["max_series"] = "128";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["max_series"] = 1.5;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["max_series"] = -1;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["max_series"] = 5000000000LL;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["detail"] = 1;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());

    // Runtime strings, threads and CPU set parsing.
    bad = valid_document();
    bad["bridge_meter"] = "other";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["bridge_meter_version"] = "2";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["bridge_self_series_prefix"] = "x.";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["working_dir"] = "relative";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["telemetry_settings_path"] = "relative";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["threads"] = 7;
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["threads"] = nlohmann::json{{"bogus", nlohmann::json::object()}};
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["threads"] = nlohmann::json{{"main", 7}};
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["background_cpus"] = "bad";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["cpus"] = "bad";
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());
    bad = valid_document();
    bad["background_cpus"] = nlohmann::json::array({4U});
    bad["cpus"] = nlohmann::json::array({2U});
    NX_CHECK(!bridge::parse_bridge_config(bad, config).has_value());

    // Direct validation catches paths and invalid thread specs.
    bridge::BridgeConfig mutated = config;
    mutated.probe_socket = std::string(5000, '/');
    mutated.probe_token_file = "/tmp/token";
    NX_CHECK(!mutated.validate().has_value());
    mutated = config;
    mutated.probe_socket = "relative";
    mutated.probe_token_file = "/tmp/token";
    NX_CHECK(!mutated.validate().has_value());
    mutated = config;
    mutated.app_id_text = "bad id";
    mutated.app_id = nexigen::core::AppId{};
    NX_CHECK(!mutated.validate().has_value());
    mutated = config;
    mutated.threads.main.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(99));
    NX_CHECK(!mutated.validate().has_value());
    bridge::BridgeThreadsConfig roles{};
    roles.main.set_apply_mode(static_cast<nexigen::runtime::ThreadApplyMode>(99));
    NX_CHECK(!roles.validate().has_value());
    NX_CHECK(!roles.to_string().empty());
    NX_CHECK(config.threads.to_string().find("BridgeThreadsConfig") != std::string::npos);

    // startup_precondition_failure reports an invalid config distinctly.
    bridge::BridgeConfig invalid_cfg = config;
    invalid_cfg.version = 2;
    NX_CHECK(std::string_view(bridge::startup_precondition_failure(invalid_cfg, 0U, 0U)) ==
             "invalid_config");

    // Config file loader failure paths.
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "nexigen-bridge-config-test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    NX_CHECK(!bridge::load_bridge_config("", config).has_value());
    NX_CHECK(!bridge::load_bridge_config((dir / "missing.json").string(), config).has_value());
    const fs::path malformed = dir / "malformed.json";
    {
        std::ofstream file(malformed);
        file << "{";
    }
    NX_CHECK(!bridge::load_bridge_config(malformed.string(), config).has_value());
    const fs::path valid = dir / "valid.json";
    {
        std::ofstream file(valid);
        file << valid_document().dump();
    }
    bridge::BridgeConfig loaded{};
    NX_CHECK(bridge::load_bridge_config(valid.string(), loaded).has_value());
    fs::remove_all(dir, ec);
}

} // namespace

int main() {
    test_valid_config_and_capacities();
    test_config_validation_and_redaction();
    test_placement_and_rt_validation();
    test_environment_consistency();
    test_config_parse_error_paths();
    std::printf("bridge_config_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
