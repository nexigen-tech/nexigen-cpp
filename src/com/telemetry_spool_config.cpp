// nexigen::com — compiled configuration helpers for the raw-frame spool.
#include <nexigen/com/telemetry_spool_config.hpp>

#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management_json.hpp>

#include "generated/json_schema_validation.hpp"
#include "telemetry_spool_config_validation.hpp"

namespace nexigen::com {

core::Status TelemetrySpoolConfig::validate() const noexcept {
    return spool_config_validation::spool_config_status(*this);
}

core::Result<ValidatedTelemetrySpoolConfig>
make_validated_telemetry_spool_config(const TelemetrySpoolConfig& config,
                                      std::string_view* failure_field) noexcept {
    if (const core::Status valid =
            spool_config_validation::spool_config_status(config, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    ValidatedTelemetrySpoolConfig out;
    out.path_ = config.path;
    out.max_bytes_ = config.max_bytes;
    out.worker_thread_ = config.worker_thread;
    return out;
}

std::string TelemetrySpoolConfig::to_string() const {
    return "TelemetrySpoolConfig(path=" + path + ", max_bytes=" + std::to_string(max_bytes) +
           ", worker_thread=" + worker_thread.to_string() + ")";
}

std::string ValidatedTelemetrySpoolConfig::to_string() const {
    return "TelemetrySpoolConfig(path=" + path_ + ", max_bytes=" + std::to_string(max_bytes_) +
           ", worker_thread=" + worker_thread_.to_string() + ")";
}

void to_json(nlohmann::json& j, const TelemetrySpoolConfig& config) {
    j = nlohmann::json{{"path", config.path}, {"max_bytes", config.max_bytes}};
    if (config.worker_thread.has_requests()) {
        j["worker_thread"] = config.worker_thread;
    }
}

void from_json(const nlohmann::json& j, TelemetrySpoolConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_telemetry_spool_config_partial(j, failure)) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        return;
    }
    TelemetrySpoolConfig parsed = config;
    if (const auto it = j.find("path"); it != j.end()) {
        parsed.path = it->get<std::string>();
    }
    if (const auto it = j.find("max_bytes"); it != j.end()) {
        if (!it->is_number_unsigned()) {
            return;
        }
        parsed.max_bytes = it->get<std::uint64_t>();
    }
    if (const auto it = j.find("worker_thread"); it != j.end()) {
        nexigen::runtime::ThreadSpec worker{};
        if (!nexigen::runtime::parse_thread_spec_json(*it, worker)) {
            return;
        }
        parsed.worker_thread = worker;
    }
    config = parsed;
}

} // namespace nexigen::com
