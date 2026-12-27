// nexigen::com — builders, validated JSON and diagnostics for the raw-frame spool.
#include <nexigen/com/telemetry_spool_config.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management_json.hpp>

#include "generated/json_schema_validation.hpp"
#include "telemetry_spool_config_validation.hpp"

namespace nexigen::com {

namespace {
std::string_view stable_failure_path(const char* path) noexcept {
    static thread_local std::string storage;
    storage.assign(path != nullptr ? path : "");
    return storage;
}
} // namespace

ValidatedTelemetrySpoolConfig::Builder&
ValidatedTelemetrySpoolConfig::Builder::set_path(std::string value) noexcept {
    path_ = std::move(value);
    return *this;
}

ValidatedTelemetrySpoolConfig::Builder&
ValidatedTelemetrySpoolConfig::Builder::set_max_bytes(std::uint64_t value) noexcept {
    max_bytes_ = value;
    return *this;
}

ValidatedTelemetrySpoolConfig::Builder& ValidatedTelemetrySpoolConfig::Builder::set_worker_thread(
    nexigen::runtime::ThreadSpec value) noexcept {
    worker_thread_ = std::move(value);
    return *this;
}

core::Result<ValidatedTelemetrySpoolConfig>
ValidatedTelemetrySpoolConfig::Builder::build(std::string_view* failure_field) const noexcept {
    ValidatedTelemetrySpoolConfig out;
    out.path_ = path_;
    out.max_bytes_ = max_bytes_;
    out.worker_thread_ = worker_thread_;
    if (const core::Status valid = spool_config_validation::spool_config_status(out, failure_field);
        !valid) {
        return std::unexpected(valid.error());
    }
    return out;
}

std::string ValidatedTelemetrySpoolConfig::to_string() const {
    return "TelemetrySpoolConfig(path=" + path_ + ", max_bytes=" + std::to_string(max_bytes_) +
           ", worker_thread=" + worker_thread_.to_string() + ")";
}

void to_json(nlohmann::json& j, const ValidatedTelemetrySpoolConfig& config) {
    j = nlohmann::json{{"path", config.path()}, {"max_bytes", config.max_bytes()}};
    if (config.worker_thread().has_requests()) {
        j["worker_thread"] = config.worker_thread();
    }
}

core::Result<ValidatedTelemetrySpoolConfig>
ValidatedTelemetrySpoolConfig::from_json(const nlohmann::json& j,
                                         std::string_view* failure_field) noexcept {
    if (!j.is_object()) {
        if (failure_field != nullptr) {
            *failure_field = "document";
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_telemetry_spool_config_partial(j, failure)) {
        static_cast<void>(failure.path);
        static_cast<void>(failure.keyword);
        if (failure_field != nullptr) {
            static_cast<void>(failure.keyword);
            *failure_field = stable_failure_path(failure.path);
        }
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    Builder builder;
    if (const auto it = j.find("path"); it != j.end()) {
        if (!it->is_string()) {
            if (failure_field != nullptr) {
                *failure_field = "path";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_path(it->get<std::string>());
    }
    if (const auto it = j.find("max_bytes"); it != j.end()) {
        if (!it->is_number_unsigned()) {
            if (failure_field != nullptr) {
                *failure_field = "max_bytes";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_max_bytes(it->get<std::uint64_t>());
    }
    if (const auto it = j.find("worker_thread"); it != j.end()) {
        nexigen::runtime::ThreadSpec worker{};
        if (!nexigen::runtime::parse_thread_spec_json(*it, worker)) {
            if (failure_field != nullptr) {
                *failure_field = "worker_thread";
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        builder.set_worker_thread(worker);
    }
    return builder.build(failure_field);
}

} // namespace nexigen::com
