// nexigen::tracing — validated TraceDaemon configuration builder and JSON.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/tracing/trace_daemon_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "tracing_config_validation.hpp"

namespace nexigen::tracing {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_recovery_service_name(std::string value) noexcept {
    recovery_service_name_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_recovery_event_name(std::string value) noexcept {
    recovery_event_name_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_subscriber_max_buffer_depth(std::uint64_t value) noexcept {
    subscriber_max_buffer_depth_ = value;
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_drain_interval_ms(std::uint32_t value) noexcept {
    drain_interval_ms_ = value;
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_ring_capacity_records(std::uint64_t value) noexcept {
    ring_capacity_records_ = value;
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_dump_directory(std::string value) noexcept {
    dump_directory_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_max_dump_files(std::uint32_t value) noexcept {
    max_dump_files_ = value;
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_trigger_on_recovery(bool value) noexcept {
    trigger_on_recovery_ = value;
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_app_name(std::string value) noexcept {
    app_name_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder&
ValidatedTraceDaemonConfig::Builder::set_time_base_segment_name(std::string value) noexcept {
    time_base_segment_name_ = std::move(value);
    return *this;
}
ValidatedTraceDaemonConfig::Builder& ValidatedTraceDaemonConfig::Builder::set_bg_cpu_affinity(
    nexigen::runtime::ThreadSpec value) noexcept {
    bg_cpu_affinity_ = std::move(value);
    return *this;
}

core::Result<ValidatedTraceDaemonConfig>
ValidatedTraceDaemonConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedTraceDaemonConfig out;
    out.service_name_ = service_name_;
    out.recovery_service_name_ = recovery_service_name_;
    out.recovery_event_name_ = recovery_event_name_;
    out.subscriber_max_buffer_depth_ = subscriber_max_buffer_depth_;
    out.drain_interval_ms_ = drain_interval_ms_;
    out.ring_capacity_records_ = ring_capacity_records_;
    out.dump_directory_ = dump_directory_;
    out.max_dump_files_ = max_dump_files_;
    out.trigger_on_recovery_ = trigger_on_recovery_;
    out.app_name_ = app_name_;
    out.time_base_segment_name_ = time_base_segment_name_;
    out.bg_cpu_affinity_ = bg_cpu_affinity_;
    if (const core::Status valid =
            config_validation::trace_daemon_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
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

void to_json(nlohmann::json& j, const ValidatedTraceDaemonConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name()},
        {"recovery_service_name", config.recovery_service_name()},
        {"recovery_event_name", config.recovery_event_name()},
        {"subscriber_max_buffer_depth", config.subscriber_max_buffer_depth()},
        {"drain_interval_ms", config.drain_interval_ms()},
        {"ring_capacity_records", config.ring_capacity_records()},
        {"dump_directory", config.dump_directory()},
        {"max_dump_files", config.max_dump_files()},
        {"trigger_on_recovery", config.trigger_on_recovery()},
        {"app_name", config.app_name()},
        {"time_base_segment_name", config.time_base_segment_name()},
        {"bg_cpu_affinity", config.bg_cpu_affinity()},
    };
}

core::Result<ValidatedTraceDaemonConfig>
ValidatedTraceDaemonConfig::from_json(const nlohmann::json& j,
                                      std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_trace_daemon_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::string service = com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen");
    core::json_field::read_string(j, "service_name", service);
    builder.set_service_name(std::move(service));
    std::string recovery = "Nexigen/SM/Recovery";
    core::json_field::read_string(j, "recovery_service_name", recovery);
    builder.set_recovery_service_name(std::move(recovery));
    std::string event = "Nexigen/SM/RecoveryEvent";
    core::json_field::read_string(j, "recovery_event_name", event);
    builder.set_recovery_event_name(std::move(event));
    std::uint64_t depth = 4096;
    core::json_field::read_unsigned(j, "subscriber_max_buffer_depth", depth);
    builder.set_subscriber_max_buffer_depth(depth);
    std::uint32_t drain = 20;
    core::json_field::read_unsigned(j, "drain_interval_ms", drain);
    builder.set_drain_interval_ms(drain);
    std::uint64_t ring = 65536;
    core::json_field::read_unsigned(j, "ring_capacity_records", ring);
    builder.set_ring_capacity_records(ring);
    std::string dump = "/var/log/nexigen/traces";
    core::json_field::read_string(j, "dump_directory", dump);
    builder.set_dump_directory(std::move(dump));
    std::uint32_t max_dump = 8;
    core::json_field::read_unsigned(j, "max_dump_files", max_dump);
    builder.set_max_dump_files(max_dump);
    bool trigger = true;
    core::json_field::read_bool(j, "trigger_on_recovery", trigger);
    builder.set_trigger_on_recovery(trigger);
    std::string app = "TRCD";
    core::json_field::read_string(j, "app_name", app);
    builder.set_app_name(std::move(app));
    std::string segment = "/nexigen-timebase";
    core::json_field::read_string(j, "time_base_segment_name", segment);
    builder.set_time_base_segment_name(std::move(segment));
    if (const auto it = j.find("bg_cpu_affinity"); it != j.end()) {
        nexigen::runtime::ThreadSpec affinity{};
        if (!nexigen::runtime::parse_thread_spec_json(*it, affinity)) {
            if (failure_field != nullptr) {
                *failure_field = "bg_cpu_affinity";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_bg_cpu_affinity(std::move(affinity));
    }
    return builder.build(failure_field);
}

} // namespace nexigen::tracing
