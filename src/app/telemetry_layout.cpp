// nexigen::app — cold-path identity and telemetry layout implementation
// (change add-telemetry-output-contract; spec app/telemetry-layout).
//
// Initialization-time only: getenv, std::string, and JSON are allowed here and
// never reach a producer, tick, snapshot, or sink path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/json_field.hpp>
#pragma GCC diagnostic pop

#include <nexigen/app/telemetry_layout.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/metrics/metrics_settings.hpp>
#include <nexigen/tracing/tracing_settings.hpp>

#include <cstdlib>
#include <string>
#include <string_view>

namespace nexigen::app {
namespace {

[[nodiscard]] std::string_view env_value(const char* name) noexcept {
    const char* const value = std::getenv(name);
    return value == nullptr ? std::string_view{} : std::string_view{value};
}

/// Identifier alphabet: ASCII alphanumerics plus '.', '_' and '-'.
[[nodiscard]] constexpr bool allowed_id_char(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

[[nodiscard]] bool safe_id(std::string_view id) noexcept {
    if (id.empty() || id.size() > 128U) {
        return false;
    }
    if (id == "." || id == ".." || id.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : id) {
        if (!allowed_id_char(c)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool absolute_path(std::string_view path) noexcept {
    return !path.empty() && path.front() == '/';
}

[[nodiscard]] std::string choose_path(const RunIdentity& identity, std::string_view explicit_path,
                                      std::string_view filename) {
    if (!explicit_path.empty()) {
        return std::string(explicit_path);
    }
    if (!identity.instance_dir.empty()) {
        std::string out{identity.instance_dir};
        while (!out.empty() && out.back() == '/') {
            out.pop_back();
        }
        out += '/';
        out += filename;
        return out;
    }
    return {};
}

} // namespace

[[nodiscard]] std::string derive_instance_dir(std::string_view run_dir, std::string_view app_name,
                                              std::string_view instance_id) {
    std::string out{run_dir};
    while (!out.empty() && out.back() == '/') {
        out.pop_back();
    }
    out += '/';
    out += app_name;
    out += '/';
    out += instance_id;
    return out;
}

std::string RunIdentity::to_string() const {
    return "RunIdentity(run_id=" + run_id + ", run_dir=" + run_dir +
           ", instance_id=" + instance_id + ", instance_dir=" + instance_dir + ")";
}

std::string TelemetryPaths::to_string() const {
    return "TelemetryPaths(metrics=" + metrics + ", traces=" + traces + ")";
}

RunIdentity load_run_identity() noexcept {
    RunIdentity identity;
    identity.run_id = std::string(env_value("NEXIGEN_RUN_ID"));
    identity.run_dir = std::string(env_value("NEXIGEN_EXEC_DIR"));
    identity.instance_id = std::string(env_value("NEXIGEN_INSTANCE_ID"));
    identity.instance_dir = std::string(env_value("NEXIGEN_INSTANCE_DIR"));
    return identity;
}

core::Status validate_run_identity(const RunIdentity& identity) noexcept {
    if (!identity.run_id.empty() && !safe_id(identity.run_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!identity.instance_id.empty() && !safe_id(identity.instance_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!identity.run_dir.empty() && !absolute_path(identity.run_dir)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!identity.instance_dir.empty() && !absolute_path(identity.instance_dir)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

core::Status resolve_telemetry_paths(const RunIdentity& identity,
                                     std::string_view explicit_metrics_path,
                                     std::string_view explicit_traces_path,
                                     TelemetryPaths& out) noexcept {
    const core::Status valid = validate_run_identity(identity);
    if (!valid) {
        return valid;
    }
    TelemetryPaths resolved{choose_path(identity, explicit_metrics_path, "metrics.jsonl"),
                            choose_path(identity, explicit_traces_path, "traces.jsonl")};
    out = resolved;
    return {};
}

core::Status resolve_telemetry_paths(const RunIdentity& identity, const metrics::Settings& metrics,
                                     const tracing::Settings& tracing,
                                     TelemetryPaths& out) noexcept {
    return resolve_telemetry_paths(identity, metrics.sinks().file().path,
                                   tracing.sinks().file().path, out);
}

void to_json(nlohmann::json& j, const RunIdentity& identity) {
    j = nlohmann::json{{"run_id", identity.run_id},
                       {"run_dir", identity.run_dir},
                       {"instance_id", identity.instance_id},
                       {"instance_dir", identity.instance_dir}};
}

void from_json(const nlohmann::json& j, RunIdentity& identity) noexcept {
    core::json_field::read_string(j, "run_id", identity.run_id);
    core::json_field::read_string(j, "run_dir", identity.run_dir);
    core::json_field::read_string(j, "instance_id", identity.instance_id);
    core::json_field::read_string(j, "instance_dir", identity.instance_dir);
}

void to_json(nlohmann::json& j, const TelemetryPaths& paths) {
    j = nlohmann::json{{"metrics", paths.metrics}, {"traces", paths.traces}};
}

void to_json(nlohmann::json& j, const TelemetryIdentity& identity) {
    j = nlohmann::json{{"app_name", std::string(identity.app_name)}, {"app_id", identity.app_id}};
}

void from_json(const nlohmann::json& j, TelemetryPaths& paths) noexcept {
    core::json_field::read_string(j, "metrics", paths.metrics);
    core::json_field::read_string(j, "traces", paths.traces);
}

} // namespace nexigen::app
