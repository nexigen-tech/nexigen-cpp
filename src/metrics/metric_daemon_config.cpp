// nexigen::metrics — MetricsDaemon validated config builder and JSON.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/metrics/metric_daemon_config.hpp>

#include "generated/json_schema_validation.hpp"
#include "metric_config_validation.hpp"

namespace nexigen::metrics {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

ValidatedMetricDaemonConfig::Builder&
ValidatedMetricDaemonConfig::Builder::set_service_name(std::string value) noexcept {
    service_name_ = std::move(value);
    return *this;
}

ValidatedMetricDaemonConfig::Builder&
ValidatedMetricDaemonConfig::Builder::set_storage_directory(std::string value) noexcept {
    storage_directory_ = std::move(value);
    return *this;
}

ValidatedMetricDaemonConfig::Builder&
ValidatedMetricDaemonConfig::Builder::set_max_storage_mb(std::uint64_t value) noexcept {
    max_storage_mb_ = value;
    return *this;
}

ValidatedMetricDaemonConfig::Builder&
ValidatedMetricDaemonConfig::Builder::set_batch_flush_interval_ms(std::uint32_t value) noexcept {
    batch_flush_interval_ms_ = value;
    return *this;
}

ValidatedMetricDaemonConfig::Builder&
ValidatedMetricDaemonConfig::Builder::set_max_metrics(std::uint32_t value) noexcept {
    max_metrics_ = value;
    return *this;
}

ValidatedMetricDaemonConfig::Builder& ValidatedMetricDaemonConfig::Builder::set_bg_cpu_affinity(
    nexigen::runtime::ThreadSpec value) noexcept {
    bg_cpu_affinity_ = std::move(value);
    return *this;
}

core::Result<ValidatedMetricDaemonConfig>
ValidatedMetricDaemonConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedMetricDaemonConfig out;
    out.service_name_ = service_name_;
    out.storage_directory_ = storage_directory_;
    out.max_storage_mb_ = max_storage_mb_;
    out.batch_flush_interval_ms_ = batch_flush_interval_ms_;
    out.max_metrics_ = max_metrics_;
    out.bg_cpu_affinity_ = bg_cpu_affinity_;
    if (const core::Status valid =
            config_validation::metric_daemon_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedMetricDaemonConfig::to_string() const {
    std::string out = "MetricDaemonConfig(service=" + service_name_;
    out += ", storage=" + storage_directory_;
    out += ", max_storage_mb=" + std::to_string(max_storage_mb_);
    out += ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms_);
    out += ", max_metrics=" + std::to_string(max_metrics_);
    out += ", bg_affinity=" + bg_cpu_affinity_.to_string() + ")";
    return out;
}

void to_json(nlohmann::json& j, const ValidatedMetricDaemonConfig& config) {
    j = nlohmann::json{
        {"service_name", config.service_name()},
        {"storage_directory", config.storage_directory()},
        {"max_storage_mb", config.max_storage_mb()},
        {"batch_flush_interval_ms", config.batch_flush_interval_ms()},
        {"max_metrics", config.max_metrics()},
        {"bg_cpu_affinity", config.bg_cpu_affinity()},
    };
}

core::Result<ValidatedMetricDaemonConfig>
ValidatedMetricDaemonConfig::from_json(const nlohmann::json& j,
                                       std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_metric_daemon_config_partial(j, failure)) {
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    std::string service = com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen");
    core::json_field::read_string(j, "service_name", service);
    builder.set_service_name(std::move(service));
    std::string storage = "/var/log/nexigen/metrics";
    core::json_field::read_string(j, "storage_directory", storage);
    builder.set_storage_directory(std::move(storage));
    std::uint64_t max_storage = 50;
    core::json_field::read_unsigned(j, "max_storage_mb", max_storage);
    builder.set_max_storage_mb(max_storage);
    std::uint32_t flush = 500;
    core::json_field::read_unsigned(j, "batch_flush_interval_ms", flush);
    builder.set_batch_flush_interval_ms(flush);
    std::uint32_t max_metrics = 256;
    core::json_field::read_unsigned(j, "max_metrics", max_metrics);
    builder.set_max_metrics(max_metrics);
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

} // namespace nexigen::metrics
