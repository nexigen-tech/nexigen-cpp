// nexigen::exec — compiled diagnostics and JSON for MetricsBridgeConfig
// (change nexigen-metrics-bridge; spec exec/app-suite; design D2).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#pragma GCC diagnostic pop

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/exec/suite/metrics_bridge_config.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

#include "../generated/json_schema_validation.hpp"

namespace nexigen::exec {

namespace {

[[nodiscard]] bool safe_process_char(const char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '_' || c == '-';
}

[[nodiscard]] bool valid_process_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > 63U || name == "." || name == ".." ||
        name.find("..") != std::string_view::npos) {
        return false;
    }
    for (const char c : name) {
        if (!safe_process_char(c)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_optional_path(std::string_view path) noexcept {
    if (path.empty()) {
        return true;
    }
    if (path.size() > 4095U || path.front() != '/' || path.find('\0') != std::string_view::npos) {
        return false;
    }
    return path.back() != '/' || path.size() == 1U;
}

template <std::size_t N>
[[nodiscard]] bool known_keys(const nlohmann::json& j, const std::string_view (&keys)[N]) noexcept {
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

[[nodiscard]] bool read_string_field(const nlohmann::json& j, const char* key,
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

[[nodiscard]] bool read_uint_field(const nlohmann::json& j, const char* key,
                                   std::uint32_t& target) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_number_unsigned()) {
        return false;
    }
    const std::uint64_t value = it->get<std::uint64_t>();
    if (value > UINT32_MAX) {
        return false;
    }
    target = static_cast<std::uint32_t>(value);
    return true;
}

[[nodiscard]] bool read_bool_field(const nlohmann::json& j, const char* key,
                                   bool& target) noexcept {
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

[[nodiscard]] bool parse_role(const nlohmann::json& object, const char* key,
                              runtime::ThreadSpec& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    runtime::ThreadSpec parsed{};
    if (!runtime::parse_thread_spec_json(*it, parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool parse_threads(const nlohmann::json& j,
                                 MetricsBridgeThreadsConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    static constexpr std::string_view keys[] = {"main", "collector", "logger", "spool"};
    if (!known_keys(j, keys)) {
        return false;
    }
    MetricsBridgeThreadsConfig parsed{};
    if (!parse_role(j, "main", parsed.main) || !parse_role(j, "collector", parsed.collector) ||
        !parse_role(j, "logger", parsed.logger) || !parse_role(j, "spool", parsed.spool) ||
        !parsed.validate()) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool parse_config_strings(const nlohmann::json& j,
                                        MetricsBridgeConfig& out) noexcept {
    return read_string_field(j, "process", out.process) &&
           read_string_field(j, "probe_socket", out.probe_socket) &&
           read_string_field(j, "probe_token_file", out.probe_token_file);
}

[[nodiscard]] bool parse_config_numbers(const nlohmann::json& j,
                                        MetricsBridgeConfig& out) noexcept {
    return read_uint_field(j, "max_series", out.max_series) &&
           read_uint_field(j, "sample_interval_ms", out.sample_interval_ms) &&
           read_uint_field(j, "publish_interval_ms", out.publish_interval_ms);
}

[[nodiscard]] bool parse_config_flags(const nlohmann::json& j, MetricsBridgeConfig& out) noexcept {
    return read_bool_field(j, "detail", out.detail) &&
           read_bool_field(j, "lifetime_stats", out.lifetime_stats);
}

[[nodiscard]] bool parse_config_threads(const nlohmann::json& j,
                                        MetricsBridgeConfig& out) noexcept {
    const auto it = j.find("threads");
    if (it == j.end()) {
        return true;
    }
    return parse_threads(*it, out.threads);
}

[[nodiscard]] bool parse_config(const nlohmann::json& j, MetricsBridgeConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    static constexpr std::string_view keys[] = {
        "process",    "probe_socket",       "probe_token_file",
        "max_series", "sample_interval_ms", "publish_interval_ms",
        "detail",     "lifetime_stats",     "threads",
    };
    if (!known_keys(j, keys)) {
        return false;
    }
    MetricsBridgeConfig parsed{};
    if (!parse_config_strings(j, parsed) || !parse_config_numbers(j, parsed) ||
        !parse_config_flags(j, parsed) || !parse_config_threads(j, parsed) || !parsed.validate()) {
        return false;
    }
    out = std::move(parsed);
    return true;
}

} // namespace

core::Status MetricsBridgeThreadsConfig::validate() const noexcept {
    const runtime::ThreadSpec* const roles[] = {&main, &collector, &logger, &spool};
    for (const runtime::ThreadSpec* role : roles) {
        if (const core::Status valid = role->validate(); !valid) {
            return valid;
        }
    }
    return {};
}

std::string MetricsBridgeThreadsConfig::to_string() const {
    return std::format("MetricsBridgeThreadsConfig(main={}, collector={}, logger={}, spool={})",
                       main.to_string(), collector.to_string(), logger.to_string(),
                       spool.to_string());
}

core::Status MetricsBridgeConfig::validate() const noexcept {
    if (!valid_process_name(process) || !valid_optional_path(probe_socket) ||
        !valid_optional_path(probe_token_file) || max_series < kMetricsBridgeMinSeries ||
        max_series > kMetricsBridgeMaxSeries ||
        sample_interval_ms < kMetricsBridgeMinSampleIntervalMs ||
        sample_interval_ms > kMetricsBridgeMaxSampleIntervalMs ||
        publish_interval_ms < kMetricsBridgeMinPublishIntervalMs ||
        publish_interval_ms > kMetricsBridgeMaxPublishIntervalMs ||
        (!probe_socket.empty() && probe_token_file.empty())) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return threads.validate();
}

std::string MetricsBridgeConfig::to_string() const {
    return std::format(
        "MetricsBridgeConfig(process={}, probe_socket={}, probe_token_file={}, max_series={}, "
        "sample_interval_ms={}, publish_interval_ms={}, detail={}, lifetime_stats={}, "
        "threads={})",
        process, probe_socket.empty() ? std::string("disabled") : probe_socket,
        probe_token_file.empty() ? std::string("disabled") : std::string("<redacted>"), max_series,
        sample_interval_ms, publish_interval_ms, detail, lifetime_stats, threads.to_string());
}

void to_json(nlohmann::json& j, const MetricsBridgeThreadsConfig& threads) {
    nlohmann::json out = nlohmann::json::object();
    if (threads.main.has_requests()) {
        out["main"] = threads.main;
    }
    if (threads.collector.has_requests()) {
        out["collector"] = threads.collector;
    }
    if (threads.logger.has_requests()) {
        out["logger"] = threads.logger;
    }
    if (threads.spool.has_requests()) {
        out["spool"] = threads.spool;
    }
    j = std::move(out);
}

void from_json(const nlohmann::json& j, MetricsBridgeThreadsConfig& threads) noexcept {
    MetricsBridgeThreadsConfig parsed{};
    if (parse_threads(j, parsed)) {
        threads = parsed;
    }
}

void to_json(nlohmann::json& j, const MetricsBridgeConfig& config) {
    nlohmann::json out = nlohmann::json::object();
    out["process"] = config.process;
    out["probe_socket"] = config.probe_socket;
    out["probe_token_file"] = config.probe_token_file;
    out["max_series"] = config.max_series;
    out["sample_interval_ms"] = config.sample_interval_ms;
    out["publish_interval_ms"] = config.publish_interval_ms;
    out["detail"] = config.detail;
    out["lifetime_stats"] = config.lifetime_stats;
    if (config.threads.main.has_requests() || config.threads.collector.has_requests() ||
        config.threads.logger.has_requests() || config.threads.spool.has_requests()) {
        out["threads"] = config.threads;
    }
    j = std::move(out);
}

void from_json(const nlohmann::json& j, MetricsBridgeConfig& config) noexcept {
    MetricsBridgeConfig parsed{};
    if (!parse_config(j, parsed)) {
        return;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_metrics_bridge_config(j, failure)) {
        return;
    }
    config = std::move(parsed);
}

} // namespace nexigen::exec
