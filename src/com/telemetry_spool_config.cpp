// nexigen::com — compiled configuration helpers for the raw-frame spool.
#include <nexigen/com/telemetry_spool_config.hpp>

#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management_json.hpp>

namespace nexigen::com {

namespace {

/// @brief Minimum possible spool size: the file header plus one record header.
inline constexpr std::uint64_t kMinimumSpoolBytes = 128U;

} // namespace

core::Status TelemetrySpoolConfig::validate() const noexcept {
    if (path.empty() || max_bytes < kMinimumSpoolBytes) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return worker_thread.validate();
}

std::string TelemetrySpoolConfig::to_string() const {
    return "TelemetrySpoolConfig(path=" + path + ", max_bytes=" + std::to_string(max_bytes) +
           ", worker_thread=" + worker_thread.to_string() + ")";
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
    TelemetrySpoolConfig parsed = config;
    if (const auto it = j.find("path"); it != j.end()) {
        if (!it->is_string()) {
            return;
        }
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
    if (!parsed.worker_thread.validate().has_value()) {
        return;
    }
    config = parsed;
}

} // namespace nexigen::com
