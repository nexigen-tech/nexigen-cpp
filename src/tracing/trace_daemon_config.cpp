// nexigen::tracing — cold-path JSON serialization for TraceDaemonConfig
// (change add-trace-daemon; spec tracing/trace-daemon "Trace daemon
// configuration diagnostics").
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: fields are updated in place
// so a missing or wrongly typed field keeps its prior value. nlohmann/json
// headers trigger
// -Wnull-dereference under -O3 (pre-existing upstream issue); suppress for
// this cold-path TU only.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "tracing_config_validation.hpp"

namespace nexigen::tracing {

core::Status TraceDaemonConfig::validate() const noexcept {
    return config_validation::trace_daemon_config_status(*this);
}

core::Result<ValidatedTraceDaemonConfig>
make_validated_trace_daemon_config(const TraceDaemonConfig& config,
                                   std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            config_validation::trace_daemon_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedTraceDaemonConfig out;
    out.service_name_ = config.service_name;
    out.recovery_service_name_ = config.recovery_service_name;
    out.recovery_event_name_ = config.recovery_event_name;
    out.subscriber_max_buffer_depth_ = config.subscriber_max_buffer_depth;
    out.drain_interval_ms_ = config.drain_interval_ms;
    out.ring_capacity_records_ = config.ring_capacity_records;
    out.dump_directory_ = config.dump_directory;
    out.max_dump_files_ = config.max_dump_files;
    out.trigger_on_recovery_ = config.trigger_on_recovery;
    out.app_name_ = config.app_name;
    out.time_base_segment_name_ = config.time_base_segment_name;
    out.bg_cpu_affinity_ = config.bg_cpu_affinity;
    return out;
}

std::string ValidatedTraceDaemonConfig::to_string() const {
    std::string out = "TraceDaemonConfig(service=" + service_name_;
    out += ", recovery=" + recovery_service_name_;
    out += ", recovery_event=" + recovery_event_name_;
    out += ", interval_ms=" + std::to_string(drain_interval_ms_);
    out += ", ring_records=" + std::to_string(ring_capacity_records_);
    out += ", dump_dir=" + dump_directory_;
    out += ", max_dumps=" + std::to_string(max_dump_files_);
    out += ", trigger=" + std::string(trigger_on_recovery_ ? "true" : "false");
    out += ", app=" + app_name_;
    out += ", time_base=" + time_base_segment_name_;
    out += ", bg=" + bg_cpu_affinity_.to_string() + ")";
    return out;
}

void to_json(nlohmann::json& j, const TraceDaemonConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name},
        {"recovery_service_name", config.recovery_service_name},
        {"recovery_event_name", config.recovery_event_name},
        {"subscriber_max_buffer_depth", config.subscriber_max_buffer_depth},
        {"drain_interval_ms", config.drain_interval_ms},
        {"ring_capacity_records", config.ring_capacity_records},
        {"dump_directory", config.dump_directory},
        {"max_dump_files", config.max_dump_files},
        {"trigger_on_recovery", config.trigger_on_recovery},
        {"app_name", config.app_name},
        {"time_base_segment_name", config.time_base_segment_name},
        {"bg_cpu_affinity", config.bg_cpu_affinity},
    };
}

void from_json(const nlohmann::json& j, TraceDaemonConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    const bool schema_ok = generated_json_schema::validate_trace_daemon_config_partial(j, failure);
    if (!schema_ok) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    core::detail::read_string(j, "service_name", out.service_name);
    core::detail::read_string(j, "recovery_service_name", out.recovery_service_name);
    core::detail::read_string(j, "recovery_event_name", out.recovery_event_name);
    core::detail::read_unsigned(j, "subscriber_max_buffer_depth", out.subscriber_max_buffer_depth);
    core::detail::read_unsigned(j, "drain_interval_ms", out.drain_interval_ms);
    core::detail::read_unsigned(j, "ring_capacity_records", out.ring_capacity_records);
    core::detail::read_string(j, "dump_directory", out.dump_directory);
    core::detail::read_unsigned(j, "max_dump_files", out.max_dump_files);
    core::detail::read_bool(j, "trigger_on_recovery", out.trigger_on_recovery);
    core::detail::read_string(j, "app_name", out.app_name);
    core::detail::read_string(j, "time_base_segment_name", out.time_base_segment_name);
    core::detail::read_object(j, "bg_cpu_affinity",
                              [&out](const nlohmann::json& affinity) noexcept {
                                  from_json(affinity, out.bg_cpu_affinity);
                              });
}

} // namespace nexigen::tracing
