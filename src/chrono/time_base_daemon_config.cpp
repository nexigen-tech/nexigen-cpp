// nexigen::chrono — time-base daemon configuration serialization and loader
// (change add-time-base-service; spec chrono/time-base "Daemon configuration").
//
// Everything here is cold path: file I/O, nlohmann::json and std::string are
// explicitly allowed at daemon start and never reach the publish loop.
#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>
#include <nexigen/core/settings_io.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/chrono/time_base_daemon_config.hpp>

#include "chrono_config_validation.hpp"
#include "generated/json_schema_validation.hpp"

namespace nexigen::chrono {
namespace {

/// @brief Read a non-negative duration field in nanoseconds.
///
/// @param document JSON object to probe.
/// @param key Field name.
/// @param out Destination duration, untouched when absent or invalid.
/// @return `true` when the field was present and non-negative.
bool read_duration(const nlohmann::json& document, const char* key,
                   std::chrono::nanoseconds& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end() || !it->is_number_integer()) {
        return true;
    }
    out = std::chrono::nanoseconds{it->get<std::int64_t>()};
    return true;
}

} // namespace

core::Status TimeBaseDaemonConfig::validate() const noexcept {
    return config_validation::time_base_daemon_config_status(*this);
}

core::Result<ValidatedTimeBaseDaemonConfig>
make_validated_time_base_daemon_config(const TimeBaseDaemonConfig& config,
                                       std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::time_base_daemon_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedTimeBaseDaemonConfig out;
    out.segment_name_ = config.segment_name;
    out.publish_interval_ = config.publish_interval;
    out.max_residual_ns_ = config.max_residual_ns;
    out.publish_tsc_ = config.publish_tsc;
    out.sync_mode_ = config.sync_mode;
    out.time_sync_ = config.time_sync;
    out.holdover_window_ = config.holdover_window;
    out.record_session_path_ = config.record_session_path;
    out.history_path_ = config.history_path;
    out.telemetry_spool_path_ = config.telemetry_spool_path;
    out.telemetry_spool_max_bytes_ = config.telemetry_spool_max_bytes;
    out.domains_ = config.domains;
    out.main_thread_ = config.main_thread;
    out.bg_thread_ = config.bg_thread;
    out.lock_memory_ = config.lock_memory;
    return out;
}

std::string HardwareDomainConfig::to_string() const {
    return std::format(
        "HardwareDomainConfig(name={}, uuid={}, access={}, mode={}, simulate={}, nominal_hz={})",
        name, uuid, access, mode, simulate, nominal_hz);
}

std::string to_string(const HardwareDomainConfig& domain) {
    return domain.to_string();
}

void to_json(nlohmann::json& j, const HardwareDomainConfig& domain) {
    j = nlohmann::json{
        {"name", domain.name}, {"uuid", domain.uuid},         {"access", domain.access},
        {"mode", domain.mode}, {"simulate", domain.simulate}, {"nominal_hz", domain.nominal_hz},
    };
}

void from_json(const nlohmann::json& j, HardwareDomainConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_string(j, "name", out.name);
    core::detail::read_string(j, "uuid", out.uuid);
    core::detail::read_string(j, "access", out.access);
    if (const auto mode_it = j.find("mode"); mode_it != j.end()) {
        from_json(*mode_it, out.mode);
    }
    core::detail::read_bool(j, "simulate", out.simulate);
    std::uint64_t nominal_hz = out.nominal_hz;
    if (core::detail::read_counter(j, "nominal_hz", nominal_hz)) {
        out.nominal_hz = nominal_hz;
    }
}

std::string TimeBaseDaemonConfig::to_string() const {
    return std::format("TimeBaseDaemonConfig(segment_name={}, publish_interval_ns={}, "
                       "max_residual_ns={}, publish_tsc={}, sync_mode={}, holdover_window_ns={}, "
                       "history_path={}, record_session_path={}, telemetry_spool_path={}, "
                       "telemetry_spool_max_bytes={}, domains={}, main_thread={}, bg_thread={}, "
                       "lock_memory={})",
                       segment_name, publish_interval.count(), max_residual_ns, publish_tsc,
                       sync_mode, holdover_window.count(), history_path, record_session_path,
                       telemetry_spool_path, telemetry_spool_max_bytes, domains.size(),
                       main_thread.to_string(), bg_thread.to_string(), lock_memory);
}

std::string ValidatedTimeBaseDaemonConfig::to_string() const {
    return std::format("TimeBaseDaemonConfig(segment_name={}, publish_interval_ns={}, "
                       "max_residual_ns={}, publish_tsc={}, sync_mode={}, holdover_window_ns={}, "
                       "history_path={}, record_session_path={}, telemetry_spool_path={}, "
                       "telemetry_spool_max_bytes={}, domains={}, main_thread={}, bg_thread={}, "
                       "lock_memory={})",
                       segment_name_, publish_interval_.count(), max_residual_ns_, publish_tsc_,
                       sync_mode_, holdover_window_.count(), history_path_, record_session_path_,
                       telemetry_spool_path_, telemetry_spool_max_bytes_, domains_.size(),
                       main_thread_.to_string(), bg_thread_.to_string(), lock_memory_);
}

std::string to_string(const TimeBaseDaemonConfig& config) {
    return config.to_string();
}

void to_json(nlohmann::json& j, const TimeBaseDaemonConfig& config) {
    j = nlohmann::json{
        {"segment_name", config.segment_name},
        {"publish_interval_ns", config.publish_interval.count()},
        {"max_residual_ns", config.max_residual_ns},
        {"publish_tsc", config.publish_tsc},
        {"sync_mode", config.sync_mode},
        {"time_sync",
         {{"max_step_ns", config.time_sync.max_step_ns},
          {"max_rate_ppm", config.time_sync.max_rate_ppm},
          {"min_window_ns", config.time_sync.min_window_ns}}},
        {"holdover_window_ns", config.holdover_window.count()},
        {"history_path", config.history_path},
        {"record_session_path", config.record_session_path},
        {"telemetry_spool_path", config.telemetry_spool_path},
        {"telemetry_spool_max_bytes", config.telemetry_spool_max_bytes},
        {"domains", config.domains},
        {"main_thread", config.main_thread},
        {"bg_thread", config.bg_thread},
        {"lock_memory", config.lock_memory},
    };
}

namespace {

void read_time_sync_policy(const nlohmann::json& j, TimeSyncPolicy& policy) noexcept {
    const auto policy_it = j.find("time_sync");
    if (policy_it == j.end() || !policy_it->is_object()) {
        return;
    }
    const auto read_int = [&policy_it](const char* key, std::int64_t& out) {
        const auto it = policy_it->find(key);
        if (it != policy_it->end() && it->is_number_integer()) {
            out = it->get<std::int64_t>();
        }
    };
    read_int("max_step_ns", policy.max_step_ns);
    read_int("max_rate_ppm", policy.max_rate_ppm);
    read_int("min_window_ns", policy.min_window_ns);
}

void read_spool_budget(const nlohmann::json& j, std::uint64_t& out) noexcept {
    const auto budget_it = j.find("telemetry_spool_max_bytes");
    if (budget_it == j.end()) {
        return;
    }
    if (budget_it->is_number_unsigned() && budget_it->get<std::uint64_t>() > 0U) {
        out = budget_it->get<std::uint64_t>();
    } else if (budget_it->is_number_integer() && budget_it->get<std::int64_t>() > 0) {
        out = static_cast<std::uint64_t>(budget_it->get<std::int64_t>());
    }
}

void read_domains(const nlohmann::json& j, std::vector<HardwareDomainConfig>& out) {
    const auto domains_it = j.find("domains");
    if (domains_it == j.end() || !domains_it->is_array()) {
        return;
    }
    out.clear();
    for (const auto& item : *domains_it) {
        HardwareDomainConfig domain{};
        from_json(item, domain);
        out.push_back(std::move(domain));
    }
}

} // namespace

void from_json(const nlohmann::json& j, TimeBaseDaemonConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_time_base_daemon_config_partial(j, failure)) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    core::detail::read_string(j, "segment_name", out.segment_name);
    static_cast<void>(read_duration(j, "publish_interval_ns", out.publish_interval));
    std::uint64_t max_residual = out.max_residual_ns;
    if (core::detail::read_counter(j, "max_residual_ns", max_residual)) {
        out.max_residual_ns = max_residual;
    }
    core::detail::read_bool(j, "publish_tsc", out.publish_tsc);
    if (const auto mode_it = j.find("sync_mode"); mode_it != j.end()) {
        from_json(*mode_it, out.sync_mode);
    }
    read_time_sync_policy(j, out.time_sync);
    static_cast<void>(read_duration(j, "holdover_window_ns", out.holdover_window));
    core::detail::read_string(j, "record_session_path", out.record_session_path);
    core::detail::read_string(j, "history_path", out.history_path);
    core::detail::read_string(j, "telemetry_spool_path", out.telemetry_spool_path);
    read_spool_budget(j, out.telemetry_spool_max_bytes);
    if (const auto thread_it = j.find("main_thread"); thread_it != j.end()) {
        nexigen::runtime::from_json(*thread_it, out.main_thread);
    }
    if (const auto thread_it = j.find("bg_thread"); thread_it != j.end()) {
        nexigen::runtime::from_json(*thread_it, out.bg_thread);
    }
    core::detail::read_bool(j, "lock_memory", out.lock_memory);
    read_domains(j, out.domains);
}

core::Status load_time_base_daemon_config(std::string_view path,
                                          TimeBaseDaemonConfig& out) noexcept {
    if (path.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::string text;
    const core::settings_io::FileRead read = core::settings_io::read_text_file(path, text);
    if (read == core::settings_io::FileRead::Absent) {
        return std::unexpected(core::ErrorCode::NotFound);
    }
    if (read == core::settings_io::FileRead::Failed) {
        return std::unexpected(core::ErrorCode::SystemError);
    }

    const nlohmann::json document = nlohmann::json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_time_base_daemon_config_partial(document, failure)) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    // Reject invalid thread specs before projection; the parser keeps the
    // previous spec on a parse miss, while the loader historically rejected
    // them as InvalidArgument.
    for (const char* key : {"main_thread", "bg_thread"}) {
        if (const auto thread_it = document.find(key); thread_it != document.end()) {
            nexigen::runtime::ThreadSpec staging{};
            if (!nexigen::runtime::parse_thread_spec_json(*thread_it, staging)) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
    }
    // The generated partial validator enforces structural types and bounds;
    // the factory below enforces the centralized semantic invariants.
    TimeBaseDaemonConfig candidate{};
    from_json(document, candidate);
    if (!make_validated_time_base_daemon_config(candidate)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    out = std::move(candidate);
    return {};
}

core::Result<ValidatedTimeBaseDaemonConfig>
load_validated_time_base_daemon_config(std::string_view path) noexcept {
    TimeBaseDaemonConfig candidate{};
    if (const core::Status loaded = load_time_base_daemon_config(path, candidate); !loaded) {
        return std::unexpected(loaded.error());
    }
    return make_validated_time_base_daemon_config(candidate);
}

} // namespace nexigen::chrono
