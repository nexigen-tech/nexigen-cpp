// nexigen::tools::bridge — runtime configuration parsing and validation.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "nexigen/tools/bridge/bridge_config.hpp"

namespace nexigen::tools::bridge {

namespace {

[[nodiscard]] bool valid_path(std::string_view path, bool allow_empty) noexcept {
    if (path.empty()) {
        return allow_empty;
    }
    if (path.size() > 4095U || path.front() != '/' || path.find('\0') != std::string_view::npos) {
        return false;
    }
    return path.back() != '/' || path.size() == 1U;
}

[[nodiscard]] std::string scoped_name(std::string_view run_id, std::string_view path) {
    return "Nexigen/" + std::string(run_id) + "/" + std::string(path);
}

[[nodiscard]] bool is_allowed_family(std::string_view family) noexcept {
    return family == "cpu" || family == "memory" || family == "disk" || family == "net" ||
           family == "thermal" || family == "power";
}

[[nodiscard]] bool parse_threads(const nlohmann::json& j, BridgeThreadsConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    static constexpr std::string_view keys[] = {"main", "collector", "logger", "spool"};
    for (auto it = j.begin(); it != j.end(); ++it) {
        bool known = false;
        for (const std::string_view key : keys) {
            if (it.key() == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            return false;
        }
    }
    BridgeThreadsConfig parsed{};
    for (const char* role : {"main", "collector", "logger", "spool"}) {
        const auto it = j.find(role);
        if (it == j.end()) {
            continue;
        }
        runtime::ThreadSpec spec{};
        if (!runtime::parse_thread_spec_json(*it, spec)) {
            return false;
        }
        if (std::string_view(role) == "main") {
            parsed.main = spec;
        } else if (std::string_view(role) == "collector") {
            parsed.collector = spec;
        } else if (std::string_view(role) == "logger") {
            parsed.logger = spec;
        } else {
            parsed.spool = spec;
        }
    }
    if (!parsed.validate().has_value()) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool cpu_subset_or_empty(const runtime::CpuSet& set,
                                       const runtime::CpuSet& cpus) noexcept {
    if (set.empty() || cpus.empty()) {
        return true;
    }
    for (std::uint32_t cpu = 0; cpu <= runtime::CpuSet::max_cpu_id; ++cpu) {
        if (set.contains(cpu) && !cpus.contains(cpu)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool role_rt_allowed(const runtime::ThreadSpec& role,
                                   const BridgeConfig& config) noexcept {
    if (!role.scheduler_configured()) {
        return true;
    }
    if (role.policy() != runtime::SchedulingPolicy::FIFO &&
        role.policy() != runtime::SchedulingPolicy::RR) {
        return true;
    }
    return config.allow_rt_priority && config.cpu_quota_us == 0U;
}

[[nodiscard]] bool validate_identity(const BridgeConfig& config) noexcept {
    if (config.version != 1U || config.process.empty() || config.process.size() > 63U) {
        return false;
    }
    if (config.run_id.empty() || config.app_name.empty() || config.app_name.size() > 63U) {
        return false;
    }
    if (config.app_id_text.empty() || !core::AppId::create(config.app_id_text).has_value() ||
        config.app_id.empty()) {
        return false;
    }
    return com::run_scope_detail::valid_run_id(config.run_id);
}

[[nodiscard]] bool validate_services(const BridgeConfig& config) noexcept {
    const std::string expected_metrics = scoped_name(config.run_id, "Metrics");
    const std::string expected_log = scoped_name(config.run_id, "Log");
    const std::string expected_em = scoped_name(config.run_id, "EM/State/" + config.app_name);
    const std::string expected_phm = scoped_name(config.run_id, "PHM/" + config.app_id_text);
    const std::string expected_health = expected_phm + "/health";
    if (config.metrics_service != expected_metrics || config.log_service != expected_log ||
        config.em_state_service != expected_em || config.phm_checkpoint_service != expected_phm ||
        config.phm_health_service != expected_health) {
        return false;
    }
    for (const std::string& service :
         {config.metrics_service, config.log_service, config.em_state_service,
          config.phm_checkpoint_service, config.phm_health_service}) {
        if (!com::run_scope_detail::contains_service(config.run_id, service)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validate_bounds_and_paths(const BridgeConfig& config) noexcept {
    if (!valid_path(config.probe_socket, true) || !valid_path(config.probe_token_file, true)) {
        return false;
    }
    if (!config.probe_socket.empty() && config.probe_token_file.empty()) {
        return false;
    }
    if (config.max_series < 1U || config.max_series > 1024U) {
        return false;
    }
    if (config.sample_interval_ms < 100U || config.sample_interval_ms > 2000U) {
        return false;
    }
    if (config.publish_interval_ms < 1000U || config.publish_interval_ms > 60000U) {
        return false;
    }
    if (!valid_path(config.spool_path, true) ||
        (!config.spool_path.empty() && config.spool_max_bytes < 128U)) {
        return false;
    }
    return true;
}

[[nodiscard]] bool validate_base_families(const BridgeConfig& config) noexcept {
    if (config.base_families.empty()) {
        return false;
    }
    for (std::size_t i = 0; i < config.base_families.size(); ++i) {
        if (!is_allowed_family(config.base_families[i])) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (config.base_families[i] == config.base_families[j]) {
                return false;
            }
        }
    }
    return true;
}

[[nodiscard]] bool validate_runtime_options(const BridgeConfig& config) noexcept {
    if (config.bridge_meter != "bridge" || config.bridge_meter_version != "1" ||
        config.self_series_prefix != "bridge.") {
        return false;
    }
    if (!config.threads.validate().has_value()) {
        return false;
    }
    if (!valid_path(config.working_dir, true) ||
        !valid_path(config.telemetry_settings_path, true)) {
        return false;
    }
    return true;
}

[[nodiscard]] bool validate_placement(const BridgeConfig& config) noexcept {
    if (!cpu_subset_or_empty(config.background_cpus, config.cpus)) {
        return false;
    }
    const runtime::ThreadSpec* const roles[] = {&config.threads.main, &config.threads.collector,
                                                &config.threads.logger, &config.threads.spool};
    for (const runtime::ThreadSpec* role : roles) {
        if (!cpu_subset_or_empty(role->cpus(), config.cpus)) {
            return false;
        }
        if (!role_rt_allowed(*role, config)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validate_environment(const BridgeConfig& config) noexcept {
    if (const char* const env_run = std::getenv("NEXIGEN_RUN_ID"); env_run != nullptr) {
        if (std::string_view(env_run) != config.run_id) {
            return false;
        }
    }
    if (const char* const env_app = std::getenv("NEXIGEN_APP_NAME"); env_app != nullptr) {
        if (std::string_view(env_app) != config.app_name) {
            return false;
        }
    }
    if (const char* const env_pool = std::getenv("NEXIGEN_BACKGROUND_CPUS"); env_pool != nullptr) {
        const std::string_view text(env_pool);
        const auto document = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
        runtime::CpuSet env_set{};
        if (document.is_discarded() || !runtime::parse_cpu_set_json(document, env_set) ||
            env_set != config.background_cpus) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool validate_memory_plan(const BridgeConfig& config) noexcept {
    if (config.memory_limit_mb == 0U) {
        return true;
    }
    const std::uint64_t limit_bytes = config.memory_limit_mb * 1024ULL * 1024ULL;
    return startup_memory_plan_bytes(config) <= limit_bytes;
}

template <std::size_t N>
[[nodiscard]] bool known_json_keys(const nlohmann::json& j,
                                   const std::string_view (&keys)[N]) noexcept {
    for (auto it = j.begin(); it != j.end(); ++it) {
        bool known = false;
        for (const std::string_view key : keys) {
            if (it.key() == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool read_json_string(const nlohmann::json& j, const char* key,
                                    std::string& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr || text->size() > 4095U || text->find('\0') != std::string::npos) {
        return false;
    }
    target = *text;
    return true;
}

[[nodiscard]] bool read_json_uint(const nlohmann::json& j, const char* key, auto& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_number_integer()) {
        return false;
    }
    std::uint64_t value = 0U;
    if (it->is_number_unsigned()) {
        value = it->get<std::uint64_t>();
    } else {
        const std::int64_t signed_value = it->get<std::int64_t>();
        if (signed_value < 0) {
            return false;
        }
        value = static_cast<std::uint64_t>(signed_value);
    }
    if (value > static_cast<std::uint64_t>(UINT32_MAX) &&
        std::is_same_v<std::decay_t<decltype(target)>, std::uint32_t>) {
        return false;
    }
    target = static_cast<std::decay_t<decltype(target)>>(value);
    return true;
}

[[nodiscard]] bool read_json_bool(const nlohmann::json& j, const char* key, bool& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    target = it->get<bool>();
    return true;
}

[[nodiscard]] bool parse_identity_strings(const nlohmann::json& j, BridgeConfig& config) noexcept {
    return read_json_string(j, "process", config.process) &&
           read_json_string(j, "run_id", config.run_id) &&
           read_json_string(j, "app_name", config.app_name) &&
           read_json_string(j, "app_id", config.app_id_text) &&
           read_json_string(j, "metrics_service", config.metrics_service) &&
           read_json_string(j, "log_service", config.log_service) &&
           read_json_string(j, "em_state_service", config.em_state_service) &&
           read_json_string(j, "phm_checkpoint_service", config.phm_checkpoint_service) &&
           read_json_string(j, "phm_health_service", config.phm_health_service);
}

[[nodiscard]] bool parse_runtime_strings(const nlohmann::json& j, BridgeConfig& config) noexcept {
    return read_json_string(j, "probe_socket", config.probe_socket) &&
           read_json_string(j, "probe_token_file", config.probe_token_file) &&
           read_json_string(j, "spool_path", config.spool_path) &&
           read_json_string(j, "bridge_meter", config.bridge_meter) &&
           read_json_string(j, "bridge_meter_version", config.bridge_meter_version) &&
           read_json_string(j, "bridge_self_series_prefix", config.self_series_prefix) &&
           read_json_string(j, "resource_group", config.resource_group) &&
           read_json_string(j, "working_dir", config.working_dir) &&
           read_json_string(j, "time_base_segment", config.time_base_segment) &&
           read_json_string(j, "telemetry_settings_path", config.telemetry_settings_path);
}

[[nodiscard]] bool parse_uint_fields(const nlohmann::json& j, BridgeConfig& config) noexcept {
    return read_json_uint(j, "version", config.version) &&
           read_json_uint(j, "max_series", config.max_series) &&
           read_json_uint(j, "sample_interval_ms", config.sample_interval_ms) &&
           read_json_uint(j, "publish_interval_ms", config.publish_interval_ms) &&
           read_json_uint(j, "spool_max_bytes", config.spool_max_bytes) &&
           read_json_uint(j, "cpu_quota_us", config.cpu_quota_us) &&
           read_json_uint(j, "cpu_period_us", config.cpu_period_us) &&
           read_json_uint(j, "memory_limit_mb", config.memory_limit_mb) &&
           read_json_uint(j, "memory_max_mb", config.memory_max_mb);
}

[[nodiscard]] bool parse_bool_fields(const nlohmann::json& j, BridgeConfig& config) noexcept {
    return read_json_bool(j, "detail", config.detail) &&
           read_json_bool(j, "lifetime_stats", config.lifetime_stats) &&
           read_json_bool(j, "logger_counters", config.logger_counters) &&
           read_json_bool(j, "allow_rt_priority", config.allow_rt_priority);
}

[[nodiscard]] bool parse_extra_fields(const nlohmann::json& j, BridgeConfig& config) noexcept {
    if (const auto it = j.find("base_families"); it != j.end()) {
        if (!it->is_array()) {
            return false;
        }
        for (const auto& item : *it) {
            if (!item.is_string() || item.get<std::string>().size() > 32U) {
                return false;
            }
            config.base_families.push_back(item.get<std::string>());
        }
    }
    if (const auto it = j.find("threads"); it != j.end()) {
        if (!parse_threads(*it, config.threads)) {
            return false;
        }
    }
    if (const auto it = j.find("background_cpus"); it != j.end()) {
        if (!runtime::parse_cpu_set_json(*it, config.background_cpus)) {
            return false;
        }
    }
    if (const auto it = j.find("cpus"); it != j.end()) {
        if (!runtime::parse_cpu_set_json(*it, config.cpus)) {
            return false;
        }
    }
    return true;
}

} // namespace

core::Status BridgeThreadsConfig::validate() const noexcept {
    const runtime::ThreadSpec* const roles[] = {&main, &collector, &logger, &spool};
    for (const runtime::ThreadSpec* role : roles) {
        if (const core::Status valid = role->validate(); !valid) {
            return valid;
        }
    }
    return {};
}

std::string BridgeThreadsConfig::to_string() const {
    return std::format("BridgeThreadsConfig(main={}, collector={}, logger={}, spool={})",
                       main.to_string(), collector.to_string(), logger.to_string(),
                       spool.to_string());
}

core::Status BridgeConfig::validate() const noexcept {
    if (!validate_identity(*this) || !validate_services(*this) ||
        !validate_bounds_and_paths(*this) || !validate_base_families(*this) ||
        !validate_runtime_options(*this) || !validate_placement(*this) ||
        !validate_memory_plan(*this) || !validate_environment(*this)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string BridgeConfig::to_string() const {
    return std::format(
        "BridgeConfig(version={}, process={}, run_id={}, app_name={}, app_id={}, "
        "metrics_service={}, log_service={}, em_state_service={}, phm_checkpoint_service={}, "
        "phm_health_service={}, probe_socket={}, probe_token_file={}, max_series={}, "
        "sample_interval_ms={}, publish_interval_ms={}, detail={}, lifetime_stats={}, "
        "spool_path={}, spool_max_bytes={}, background_cpus={}, cpus={}, resource_group={}, "
        "allow_rt_priority={}, cpu_quota_us={}, cpu_period_us={}, memory_limit_mb={}, "
        "memory_max_mb={}, working_dir={}, time_base_segment={}, telemetry_settings_path={})",
        version, process, run_id, app_name, app_id_text, metrics_service, log_service,
        em_state_service, phm_checkpoint_service, phm_health_service, probe_socket,
        probe_token_file.empty() ? std::string("disabled") : std::string("<redacted>"), max_series,
        sample_interval_ms, publish_interval_ms, detail, lifetime_stats, spool_path,
        spool_max_bytes, background_cpus.to_string(), cpus.to_string(), resource_group,
        allow_rt_priority, cpu_quota_us, cpu_period_us, memory_limit_mb, memory_max_mb, working_dir,
        time_base_segment.empty() ? std::string("disabled") : time_base_segment,
        telemetry_settings_path);
}

core::Status parse_bridge_config(const nlohmann::json& j, BridgeConfig& out) noexcept {
    if (!j.is_object()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    static constexpr std::string_view keys[] = {
        "version",
        "process",
        "run_id",
        "app_name",
        "app_id",
        "metrics_service",
        "log_service",
        "em_state_service",
        "phm_checkpoint_service",
        "phm_health_service",
        "probe_socket",
        "probe_token_file",
        "max_series",
        "sample_interval_ms",
        "publish_interval_ms",
        "detail",
        "lifetime_stats",
        "base_families",
        "spool_path",
        "spool_max_bytes",
        "bridge_meter",
        "bridge_meter_version",
        "bridge_self_series_prefix",
        "logger_counters",
        "threads",
        "background_cpus",
        "cpus",
        "resource_group",
        "allow_rt_priority",
        "cpu_quota_us",
        "cpu_period_us",
        "memory_limit_mb",
        "memory_max_mb",
        "working_dir",
        "time_base_segment",
        "telemetry_settings_path",
    };
    if (!known_json_keys(j, keys)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    BridgeConfig parsed{};
    if (!parse_identity_strings(j, parsed) || !parse_runtime_strings(j, parsed) ||
        !parse_uint_fields(j, parsed) || !parse_bool_fields(j, parsed) ||
        !parse_extra_fields(j, parsed)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const auto id = core::AppId::create(parsed.app_id_text);
    if (!id) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    parsed.app_id = *id;
    if (const core::Status valid = parsed.validate(); !valid) {
        return valid;
    }
    out = std::move(parsed);
    return {};
}

core::Status load_bridge_config(std::string_view path, BridgeConfig& out) {
    if (path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::ifstream input{std::string(path), std::ios::binary};
    if (!input) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    const auto document = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if (document.is_discarded()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return parse_bridge_config(document, out);
}

namespace {

[[nodiscard]] core::Result<metrics::MetricCapacityConfig>
derived_capacity(const BridgeConfig& config) noexcept {
    metrics::MetricCapacityConfig::Builder capacity;
    capacity.set_max_meters(F_kind.meters)
        .set_max_counters(config.logger_counters ? F_kind.counters : 0U)
        .set_max_gauges(F_kind.gauges)
        .set_max_statistics(config.max_series + F_kind.statistics)
        .set_max_states(config.max_series + F_kind.states)
        .set_max_observable_counters(config.max_series + F_kind.observable_counters)
        .set_max_explicit_histograms(0U)
        .set_max_exponential_histograms(0U);
    return capacity.build();
}

} // namespace

core::Result<metrics::ValidatedMetricProviderConfig>
derive_provider_config(const BridgeConfig& config) noexcept {
    auto capacity = derived_capacity(config);
    if (!capacity) {
        return std::unexpected(capacity.error());
    }
    metrics::ValidatedMetricProviderConfig::Builder builder;
    builder.set_collect_interval(std::chrono::nanoseconds{0});
    builder.set_background_cpus(config.background_cpus);
    builder.set_capacity(std::move(*capacity));
    builder.set_publish_unchanged(true);
    return builder.build();
}

core::Status validate_provider_config(const BridgeConfig& config) noexcept {
    const auto provider = derive_provider_config(config);
    if (!provider) {
        return std::unexpected(provider.error());
    }
    return {};
}

std::uint64_t provider_memory_plan_bytes(const BridgeConfig& config) noexcept {
    const auto provider = derive_provider_config(config);
    if (!provider) {
        return 0U;
    }
    return metrics::detail::registry_block_bytes(*provider);
}

std::uint64_t startup_memory_plan_bytes(const BridgeConfig& config) noexcept {
    const std::uint64_t spool_shards = static_cast<std::uint64_t>(com::kTelemetrySpoolShards) *
                                       com::kTelemetrySpoolShardCapacity *
                                       sizeof(com::SpooledFrame);
    return provider_memory_plan_bytes(config) + (config.spool_path.empty() ? 0U : spool_shards);
}

core::Status validate_startup_memory_plan(const BridgeConfig& config,
                                          std::uint64_t rlimit_as_bytes) noexcept {
    if (rlimit_as_bytes != 0U && startup_memory_plan_bytes(config) > rlimit_as_bytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

const char* startup_precondition_failure(const BridgeConfig& config, std::uint64_t rlimit_as_bytes,
                                         std::uint64_t cgroup_max_bytes) noexcept {
    if (!validate_provider_config(config).has_value()) {
        return "provider_config_invalid";
    }
    if (!config.validate().has_value()) {
        return "invalid_config";
    }
    const std::uint64_t plan = startup_memory_plan_bytes(config);
    if (rlimit_as_bytes != 0U && plan > rlimit_as_bytes) {
        return "memory_plan_exceeds_rlimit_as";
    }
    if (cgroup_max_bytes != 0U && plan > cgroup_max_bytes) {
        return "memory_plan_exceeds_cgroup_max";
    }
    return "";
}

} // namespace nexigen::tools::bridge
