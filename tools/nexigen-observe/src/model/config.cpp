// nexigen::observe — configuration conversions, validation, JSON loading, CLI.
#include "nexigen/observe/observe_config.hpp"

#include "nexigen/observe/json_helpers.hpp"
#include "nexigen/observe/observe_cgroup_audit_config.hpp"
#include "nexigen/observe/observe_logging_config.hpp"
#include "nexigen/observe/observe_resource_limits_config.hpp"
#include "nexigen/observe/observe_threads_config.hpp"

#include <nexigen/runtime/thread_management_json.hpp>

#include "../generated/json_schema_validation.hpp"

#include <array>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

namespace nexigen::observe {

namespace {

bool has_nul(std::string_view text) noexcept {
    return text.find('\0') != std::string_view::npos;
}

bool strict_keys(const nlohmann::json& j, std::initializer_list<std::string_view> allowed) {
    for (const auto& [key, value] : j.items()) {
        static_cast<void>(value);
        bool known = false;
        for (const std::string_view candidate : allowed) {
            if (key == candidate) {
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

bool parse_uint64_text(std::string_view text, std::uint64_t& out) noexcept {
    if (text.empty() || text.size() > 20U) {
        return false;
    }
    std::uint64_t value = 0U;
    for (const char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
        if (value > (UINT64_MAX - digit) / 10U) {
            return false;
        }
        value = value * 10U + digit;
    }
    out = value;
    return true;
}

bool parse_host_port(std::string_view endpoint, std::string& host, std::uint16_t& port) noexcept {
    if (endpoint.empty() || endpoint.size() > 260U) {
        return false;
    }
    std::string_view port_text;
    if (endpoint.front() == '[') {
        const std::size_t close = endpoint.find(']');
        if (close == std::string_view::npos || close + 2U > endpoint.size() ||
            endpoint[close + 1U] != ':') {
            return false;
        }
        host.assign(endpoint.substr(1U, close - 1U));
        port_text = endpoint.substr(close + 2U);
    } else {
        const std::size_t colon = endpoint.rfind(':');
        if (colon == std::string_view::npos || colon == 0U) {
            return false;
        }
        host.assign(endpoint.substr(0U, colon));
        port_text = endpoint.substr(colon + 1U);
    }
    if (host.empty() || has_nul(host)) {
        return false;
    }
    std::uint64_t value = 0U;
    if (!parse_uint64_text(port_text, value) || value == 0U || value > 65535U) {
        return false;
    }
    port = static_cast<std::uint16_t>(value);
    return true;
}

bool is_loopback(std::string_view host) noexcept {
    if (host == "localhost" || host == "::1") {
        return true;
    }
    return host.starts_with("127.");
}

bool parse_log_level(std::string_view text, core::LogLevel& out) noexcept {
    if (text == "verbose") {
        out = core::LogLevel::Verbose;
        return true;
    }
    if (text == "debug") {
        out = core::LogLevel::Debug;
        return true;
    }
    if (text == "info") {
        out = core::LogLevel::Info;
        return true;
    }
    if (text == "warning") {
        out = core::LogLevel::Warning;
        return true;
    }
    if (text == "error") {
        out = core::LogLevel::Error;
        return true;
    }
    if (text == "fatal") {
        out = core::LogLevel::Fatal;
        return true;
    }
    return false;
}

std::string redact_token(const std::string& token) {
    return token.empty() ? "" : "<redacted>";
}

bool read_string_field(const nlohmann::json& j, std::string_view key,
                       std::string& target) noexcept {
    if (!j.contains(std::string(key))) {
        return true;
    }
    const std::string* text = json_string(j, key);
    if (text == nullptr) {
        return false;
    }
    target = *text;
    return true;
}

bool read_u64_field(const nlohmann::json& j, std::string_view key, std::uint64_t& target) noexcept {
    if (!j.contains(std::string(key))) {
        return true;
    }
    return json_u64(j, key, target);
}

bool read_u32_field(const nlohmann::json& j, std::string_view key, std::uint32_t& target) noexcept {
    std::uint64_t number = 0U;
    if (!j.contains(std::string(key))) {
        return true;
    }
    if (!json_u64(j, key, number) || number > 0xFFFFFFFFULL) {
        return false;
    }
    target = static_cast<std::uint32_t>(number);
    return true;
}

bool read_level_field(const nlohmann::json& j, core::LogLevel& target) noexcept {
    if (!j.contains("level")) {
        return true;
    }
    const std::string* text = json_string(j, "level");
    return text != nullptr && parse_log_level(*text, target);
}

std::string config_core_error(const ObserveConfig& config) {
    if (config.listen_host.empty() || has_nul(config.listen_host) || config.listen_port == 0U) {
        return "invalid listen address";
    }
    if (!is_loopback(config.listen_host) && config.auth_token.empty() &&
        config.auth_token_file.empty()) {
        return "non-loopback listen requires an authentication token";
    }
    if (config.tls_cert.empty() != config.tls_key.empty()) {
        return "tls cert and key must be configured together";
    }
    if (config.sample_interval_ms < 100U || config.sample_interval_ms > 60000U) {
        return "sample interval out of range";
    }
    if (config.live_window_minutes < 1U || config.live_window_minutes > 1440U) {
        return "live window out of range";
    }
    if (config.max_series < 1U || config.max_series > 1024U) {
        return "max series out of range";
    }
    return {};
}

std::string config_nested_error(const ObserveConfig& config) {
    if (!config.logging.validate()) {
        return "invalid logging configuration";
    }
    if (!config.threads.validate()) {
        return "invalid thread placement configuration";
    }
    if (!config.resources.validate()) {
        return "invalid resource limits configuration";
    }
    if (config.threads.requests_rt() && !config.resources.allow_rt_priority) {
        return "real-time thread policy requires allow_rt_priority";
    }
    return {};
}

} // namespace

// --- cgroup audit -----------------------------------------------------------

std::string ObserveCgroupAuditConfig::to_string() const {
    return "ObserveCgroupAuditConfig(expected_path=" + expected_path +
           ", cpu_quota_us=" + std::to_string(cpu_quota_us) +
           ", cpu_period_us=" + std::to_string(cpu_period_us) +
           ", memory_max_bytes=" + std::to_string(memory_max_bytes) +
           ", pids_max=" + std::to_string(pids_max) + ")";
}

core::Status ObserveCgroupAuditConfig::validate() const noexcept {
    if (expected_path.size() > 255U || has_nul(expected_path) || memory_max_bytes > (1ULL << 40)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if ((cpu_quota_us == 0U) != (cpu_period_us == 0U)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

void to_json(nlohmann::json& j, const ObserveCgroupAuditConfig& config) {
    j = nlohmann::json{{"expected_path", config.expected_path},
                       {"cpu_quota_us", config.cpu_quota_us},
                       {"cpu_period_us", config.cpu_period_us},
                       {"memory_max_bytes", config.memory_max_bytes},
                       {"pids_max", config.pids_max}};
}

bool from_json_strict(const nlohmann::json& j, ObserveCgroupAuditConfig& out) noexcept {
    if (!j.is_object() || !strict_keys(j, {"expected_path", "cpu_quota_us", "cpu_period_us",
                                           "memory_max_bytes", "pids_max"})) {
        return false;
    }
    ObserveCgroupAuditConfig staged = out;
    if (j.contains("expected_path")) {
        const std::string* text = json_string(j, "expected_path");
        if (text == nullptr || has_nul(*text)) {
            return false;
        }
        staged.expected_path = *text;
    }
    if (j.contains("cpu_quota_us") && !json_u64(j, "cpu_quota_us", staged.cpu_quota_us)) {
        return false;
    }
    if (j.contains("cpu_period_us") && !json_u64(j, "cpu_period_us", staged.cpu_period_us)) {
        return false;
    }
    if (j.contains("memory_max_bytes") &&
        !json_u64(j, "memory_max_bytes", staged.memory_max_bytes)) {
        return false;
    }
    if (j.contains("pids_max") && !json_u64(j, "pids_max", staged.pids_max)) {
        return false;
    }
    if (!staged.validate()) {
        return false;
    }
    out = std::move(staged);
    return true;
}

// --- logging ----------------------------------------------------------------

std::string ObserveLoggingConfig::to_string() const {
    return "ObserveLoggingConfig(directory=" + directory + ", file_name=" + file_name +
           ", level=" + std::string(core::to_string(level)) +
           ", max_file_size_bytes=" + std::to_string(max_file_size_bytes) +
           ", max_files=" + std::to_string(max_files) +
           ", max_total_bytes=" + std::to_string(max_total_bytes) + ")";
}

core::Status ObserveLoggingConfig::validate() const noexcept {
    if (directory.empty() || directory.size() > 511U || has_nul(directory) || file_name.empty() ||
        file_name.size() > 63U || file_name.find('/') != std::string::npos || has_nul(file_name) ||
        level == core::LogLevel::Off || max_file_size_bytes < (1ULL << 20) ||
        max_file_size_bytes > (1ULL << 30) || max_files > 1024U ||
        (max_total_bytes != 0U &&
         (max_total_bytes < (1ULL << 20) || max_total_bytes > (1ULL << 40)))) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

void to_json(nlohmann::json& j, const ObserveLoggingConfig& config) {
    j = nlohmann::json{{"directory", config.directory},
                       {"file_name", config.file_name},
                       {"level", core::to_string(config.level)},
                       {"max_file_size_bytes", config.max_file_size_bytes},
                       {"max_files", config.max_files},
                       {"max_total_bytes", config.max_total_bytes}};
}

bool from_json_strict(const nlohmann::json& j, ObserveLoggingConfig& out) noexcept {
    if (!j.is_object() || !strict_keys(j, {"directory", "file_name", "level", "max_file_size_bytes",
                                           "max_files", "max_total_bytes"})) {
        return false;
    }
    ObserveLoggingConfig staged = out;
    if (!read_string_field(j, "directory", staged.directory) ||
        !read_string_field(j, "file_name", staged.file_name) ||
        !read_level_field(j, staged.level) ||
        !read_u64_field(j, "max_file_size_bytes", staged.max_file_size_bytes) ||
        !read_u32_field(j, "max_files", staged.max_files) ||
        !read_u64_field(j, "max_total_bytes", staged.max_total_bytes) || !staged.validate()) {
        return false;
    }
    out = std::move(staged);
    return true;
}

// --- threads ----------------------------------------------------------------

core::Status ObserveThreadsConfig::validate() const noexcept {
    if (!main.validate() || !collector.validate() || !http.validate() || !file_logger.validate()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

bool ObserveThreadsConfig::requests_rt() const noexcept {
    for (const runtime::ThreadSpec* spec : {&main, &collector, &http, &file_logger}) {
        if (spec->scheduler_configured() && (spec->policy() == runtime::SchedulingPolicy::FIFO ||
                                             spec->policy() == runtime::SchedulingPolicy::RR)) {
            return true;
        }
    }
    return false;
}

std::string ObserveThreadsConfig::to_string() const {
    return "ObserveThreadsConfig(main=" + main.to_string() +
           ", collector=" + collector.to_string() + ", http=" + http.to_string() +
           ", file_logger=" + file_logger.to_string() + ")";
}

void to_json(nlohmann::json& j, const ObserveThreadsConfig& config) {
    j = nlohmann::json{{"main", config.main},
                       {"collector", config.collector},
                       {"http", config.http},
                       {"file_logger", config.file_logger}};
}

bool parse_role(const nlohmann::json& parent, std::string_view key, runtime::ThreadSpec& out) {
    if (!parent.contains(std::string(key))) {
        return true;
    }
    const auto* object = json_object(parent, key);
    if (object == nullptr) {
        return false;
    }
    if (!strict_keys(*object, {"name", "cpus", "mode", "policy", "priority"})) {
        return false;
    }
    runtime::ThreadSpec staged = out;
    if (!runtime::parse_thread_spec_json(*object, staged)) {
        return false;
    }
    if (!staged.validate()) {
        return false;
    }
    out = staged;
    return true;
}

bool from_json_strict(const nlohmann::json& j, ObserveThreadsConfig& out) noexcept {
    if (!j.is_object() || !strict_keys(j, {"main", "collector", "http", "file_logger"})) {
        return false;
    }
    ObserveThreadsConfig staged = out;
    if (!parse_role(j, "main", staged.main) || !parse_role(j, "collector", staged.collector) ||
        !parse_role(j, "http", staged.http) || !parse_role(j, "file_logger", staged.file_logger)) {
        return false;
    }
    out = std::move(staged);
    return true;
}

// --- resources --------------------------------------------------------------

core::Status ObserveResourceLimitsConfig::validate() const noexcept {
    if (memory_limit_bytes > (1ULL << 40) || max_open_files > 65536U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return cgroup.validate();
}

std::string ObserveResourceLimitsConfig::to_string() const {
    return "ObserveResourceLimitsConfig(memory_limit_bytes=" + std::to_string(memory_limit_bytes) +
           ", max_open_files=" + std::to_string(max_open_files) +
           ", allow_rt_priority=" + (allow_rt_priority ? "true" : "false") +
           ", cgroup=" + cgroup.to_string() + ")";
}

void to_json(nlohmann::json& j, const ObserveResourceLimitsConfig& config) {
    j = nlohmann::json{{"memory_limit_bytes", config.memory_limit_bytes},
                       {"max_open_files", config.max_open_files},
                       {"allow_rt_priority", config.allow_rt_priority},
                       {"cgroup", config.cgroup}};
}

bool from_json_strict(const nlohmann::json& j, ObserveResourceLimitsConfig& out) noexcept {
    if (!j.is_object() ||
        !strict_keys(j, {"memory_limit_bytes", "max_open_files", "allow_rt_priority", "cgroup"})) {
        return false;
    }
    ObserveResourceLimitsConfig staged = out;
    if (j.contains("memory_limit_bytes") &&
        !json_u64(j, "memory_limit_bytes", staged.memory_limit_bytes)) {
        return false;
    }
    std::uint64_t open_files = staged.max_open_files;
    if (j.contains("max_open_files")) {
        if (!json_u64(j, "max_open_files", open_files) || open_files > 0xFFFFFFFFULL) {
            return false;
        }
        staged.max_open_files = static_cast<std::uint32_t>(open_files);
    }
    if (j.contains("allow_rt_priority") &&
        !json_bool(j, "allow_rt_priority", staged.allow_rt_priority)) {
        return false;
    }
    if (j.contains("cgroup")) {
        const auto* object = json_object(j, "cgroup");
        if (object == nullptr || !from_json_strict(*object, staged.cgroup)) {
            return false;
        }
    }
    if (!staged.validate()) {
        return false;
    }
    out = std::move(staged);
    return true;
}

// --- ObserveConfig ----------------------------------------------------------

core::Status ObserveConfig::validate() const noexcept {
    if (!config_core_error(*this).empty() || !config_nested_error(*this).empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string ObserveConfig::validation_error() const {
    const std::string core_error = config_core_error(*this);
    if (!core_error.empty()) {
        return core_error;
    }
    return config_nested_error(*this);
}

std::string ObserveConfig::listen_endpoint() const {
    const bool ipv6 = listen_host.find(':') != std::string::npos;
    return (ipv6 ? "[" + listen_host + "]" : listen_host) + ":" + std::to_string(listen_port);
}

std::string ObserveConfig::to_string() const {
    return "ObserveConfig(listen=" + listen_endpoint() +
           ", auth_token=" + redact_token(auth_token) + ", auth_token_file=" + auth_token_file +
           ", tls_cert=" + tls_cert + ", tls_key=" + tls_key + ", run_dir=" + run_dir +
           ", session_path=" + session_path + ", snapshot_out=" + snapshot_out +
           ", snapshot_json=" + (snapshot_json ? "true" : "false") +
           ", mode=" + std::string(observe::to_string(mode)) +
           ", sample_interval_ms=" + std::to_string(sample_interval_ms) +
           ", live_window_minutes=" + std::to_string(live_window_minutes) +
           ", max_series=" + std::to_string(max_series) + ", logging=" + logging.to_string() +
           ", threads=" + threads.to_string() + ", resources=" + resources.to_string() + ")";
}

void to_json(nlohmann::json& j, const ObserveConfig& config) {
    j = nlohmann::json{{"listen", config.listen_endpoint()},
                       {"auth_token", config.auth_token},
                       {"auth_token_file", config.auth_token_file},
                       {"auth_token_configured", !config.auth_token.empty()},
                       {"tls_cert", config.tls_cert},
                       {"tls_key", config.tls_key},
                       {"run_dir", config.run_dir},
                       {"session_path", config.session_path},
                       {"snapshot_out", config.snapshot_out},
                       {"snapshot_json", config.snapshot_json},
                       {"mode", to_string(config.mode)},
                       {"sample_interval_ms", config.sample_interval_ms},
                       {"live_window_minutes", config.live_window_minutes},
                       {"max_series", config.max_series},
                       {"logging", config.logging},
                       {"threads", config.threads},
                       {"resources", config.resources}};
}

bool parse_config_strings(const nlohmann::json& j, ObserveConfig& staged) noexcept {
    if (j.contains("listen")) {
        const std::string* text = json_string(j, "listen");
        if (text == nullptr || !parse_host_port(*text, staged.listen_host, staged.listen_port)) {
            return false;
        }
    }
    return read_string_field(j, "auth_token", staged.auth_token) &&
           read_string_field(j, "auth_token_file", staged.auth_token_file) &&
           read_string_field(j, "tls_cert", staged.tls_cert) &&
           read_string_field(j, "tls_key", staged.tls_key) &&
           read_string_field(j, "run_dir", staged.run_dir) &&
           read_string_field(j, "session_path", staged.session_path) &&
           read_string_field(j, "snapshot_out", staged.snapshot_out);
}

bool parse_config_scalars(const nlohmann::json& j, ObserveConfig& staged) noexcept {
    if (j.contains("snapshot_json") && !json_bool(j, "snapshot_json", staged.snapshot_json)) {
        return false;
    }
    if (j.contains("mode")) {
        const std::string* text = json_string(j, "mode");
        if (text == nullptr || !from_string(*text, staged.mode)) {
            return false;
        }
    }
    return read_u32_field(j, "sample_interval_ms", staged.sample_interval_ms) &&
           read_u32_field(j, "live_window_minutes", staged.live_window_minutes) &&
           read_u32_field(j, "max_series", staged.max_series);
}

bool parse_config_sections(const nlohmann::json& j, ObserveConfig& staged) noexcept {
    if (j.contains("logging")) {
        const auto* object = json_object(j, "logging");
        if (object == nullptr || !from_json_strict(*object, staged.logging)) {
            return false;
        }
    }
    if (j.contains("threads")) {
        const auto* object = json_object(j, "threads");
        if (object == nullptr || !from_json_strict(*object, staged.threads)) {
            return false;
        }
    }
    if (j.contains("resources")) {
        const auto* object = json_object(j, "resources");
        if (object == nullptr || !from_json_strict(*object, staged.resources)) {
            return false;
        }
    }
    return true;
}

bool from_json_strict(const nlohmann::json& j, ObserveConfig& out) noexcept {
    if (!j.is_object() ||
        !strict_keys(j, {"listen", "auth_token", "auth_token_file", "auth_token_configured",
                         "tls_cert", "tls_key", "run_dir", "session_path", "snapshot_out",
                         "snapshot_json", "mode", "sample_interval_ms", "live_window_minutes",
                         "max_series", "logging", "threads", "resources"})) {
        return false;
    }
    ObserveConfig staged = out;
    if (!parse_config_strings(j, staged) || !parse_config_scalars(j, staged) ||
        !parse_config_sections(j, staged) || !staged.validate()) {
        return false;
    }
    generated_json_schema::ValidationFailure failure{};
    if (!generated_json_schema::validate_observe_config(j, failure)) {
        return false;
    }
    out = std::move(staged);
    return true;
}

core::Status load_config_file(std::string_view path, ObserveConfig& out,
                              std::string& error) noexcept {
    if (path.empty()) {
        error = "config path is empty";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::ifstream file(std::string(path), std::ios::in | std::ios::binary);
    if (!file) {
        error = "cannot open config file";
        return std::unexpected(core::ErrorCode::NotFound);
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    const std::string text = buffer.str();
    if (text.size() > (1U << 20)) {
        error = "config file too large";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        error = "config JSON is malformed";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ObserveConfig staged = out;
    if (!from_json_strict(parsed, staged)) {
        error = "config JSON has invalid fields or unknown keys";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    out = std::move(staged);
    return {};
}

enum class CliStep { Continue, StopOk, StopError };

bool take_cli_value(int argc, char** argv, int& index, std::string_view arg,
                    std::string_view& value, std::string& error) {
    if (index + 1 >= argc) {
        error = std::string(arg) + " requires a value";
        return false;
    }
    value = argv[++index];
    return true;
}

CliStep apply_cli_string_option(std::string_view arg, int argc, char** argv, int& i,
                                ObserveConfig& config, std::string& error) {
    std::string_view value;
    if (arg == "--log-level") {
        if (!take_cli_value(argc, argv, i, arg, value, error)) {
            return CliStep::StopError;
        }
        if (!parse_log_level(value, config.logging.level)) {
            error = "invalid --log-level value";
            return CliStep::StopError;
        }
        return CliStep::Continue;
    }
    if (!take_cli_value(argc, argv, i, arg, value, error)) {
        return CliStep::StopError;
    }
    if (arg == "--auth-token-file") {
        config.auth_token_file = std::string(value);
    } else if (arg == "--tls-cert") {
        config.tls_cert = std::string(value);
    } else if (arg == "--tls-key") {
        config.tls_key = std::string(value);
    } else if (arg == "--run-dir") {
        config.run_dir = std::string(value);
    } else if (arg == "--session") {
        config.session_path = std::string(value);
    } else if (arg == "--snapshot-out") {
        config.snapshot_out = std::string(value);
    } else {
        config.logging.directory = std::string(value);
    }
    return CliStep::Continue;
}

CliStep apply_cli_numeric_option(std::string_view arg, int argc, char** argv, int& i,
                                 ObserveConfig& config, std::string& error) {
    std::string_view value;
    std::uint64_t number = 0U;
    if (!take_cli_value(argc, argv, i, arg, value, error) || !parse_uint64_text(value, number)) {
        error = "invalid numeric value for " + std::string(arg);
        return CliStep::StopError;
    }
    if (arg == "--sample-interval-ms") {
        config.sample_interval_ms = static_cast<std::uint32_t>(number);
    } else if (arg == "--live-window-minutes") {
        config.live_window_minutes = static_cast<std::uint32_t>(number);
    } else if (arg == "--max-series") {
        config.max_series = static_cast<std::uint32_t>(number);
    } else if (arg == "--log-max-file-size-bytes") {
        config.logging.max_file_size_bytes = number;
    } else if (arg == "--log-max-files") {
        config.logging.max_files = static_cast<std::uint32_t>(number);
    } else {
        config.logging.max_total_bytes = number;
    }
    return CliStep::Continue;
}

bool is_cli_string_option(std::string_view arg) {
    for (const std::string_view candidate :
         {"--auth-token-file", "--tls-cert", "--tls-key", "--run-dir", "--session",
          "--snapshot-out", "--log-dir", "--log-level"}) {
        if (arg == candidate) {
            return true;
        }
    }
    return false;
}

bool is_cli_numeric_option(std::string_view arg) {
    for (const std::string_view candidate :
         {"--sample-interval-ms", "--live-window-minutes", "--max-series",
          "--log-max-file-size-bytes", "--log-max-files", "--log-max-total-bytes"}) {
        if (arg == candidate) {
            return true;
        }
    }
    return false;
}

CliStep apply_cli_arg(int argc, char** argv, int& i, ObserveConfig& config, std::string& error) {
    const std::string_view arg(argv[i]);
    if (arg == "--config") {
        std::string_view ignored;
        return take_cli_value(argc, argv, i, arg, ignored, error) ? CliStep::Continue
                                                                  : CliStep::StopError;
    }
    if (arg == "--help" || arg == "-h") {
        config.help = true;
        return CliStep::Continue;
    }
    if (arg == "--offline") {
        config.mode = ObserveRunMode::Offline;
        return CliStep::Continue;
    }
    if (arg == "--snapshot-json") {
        config.snapshot_json = true;
        return CliStep::Continue;
    }
    if (arg == "--listen") {
        std::string_view value;
        if (!take_cli_value(argc, argv, i, arg, value, error) ||
            !parse_host_port(value, config.listen_host, config.listen_port)) {
            error = "invalid --listen value";
            return CliStep::StopError;
        }
        return CliStep::Continue;
    }
    if (is_cli_string_option(arg)) {
        return apply_cli_string_option(arg, argc, argv, i, config, error);
    }
    if (is_cli_numeric_option(arg)) {
        return apply_cli_numeric_option(arg, argc, argv, i, config, error);
    }
    error = "unknown option " + std::string(arg);
    return CliStep::StopError;
}

std::string find_config_path(int argc, char** argv, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) != "--config") {
            continue;
        }
        if (i + 1 >= argc) {
            error = "--config requires a path";
            return {};
        }
        return argv[i + 1];
    }
    return {};
}

bool has_missing_config_value(int argc, char** argv) noexcept {
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--config" && i + 1 >= argc) {
            return true;
        }
    }
    return false;
}

bool apply_cli_args(int argc, char** argv, ObserveConfig& config, std::string& error) {
    for (int i = 1; i < argc; ++i) {
        const CliStep step = apply_cli_arg(argc, argv, i, config, error);
        if (step == CliStep::StopError) {
            return false;
        }
        if (step == CliStep::StopOk) {
            return true;
        }
    }
    return true;
}

core::Status finalize_cli_config(ObserveConfig& config, std::string& error) {
    if (config.mode != ObserveRunMode::Offline &&
        (config.snapshot_json || !config.snapshot_out.empty())) {
        config.mode = ObserveRunMode::Snapshot;
    }
    if (config.help) {
        return {};
    }
    if (const core::Status token = load_auth_token(config, error); !token) {
        return token;
    }
    if (const core::Status valid = config.validate(); !valid) {
        error = config.validation_error();
        return valid;
    }
    return {};
}

core::Status parse_cli(int argc, char** argv, ObserveConfig& config, std::string& error) {
    if (has_missing_config_value(argc, argv)) {
        error = "--config requires a path";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string config_path = find_config_path(argc, argv, error);
    if (!config_path.empty()) {
        if (const core::Status loaded = load_config_file(config_path, config, error); !loaded) {
            return loaded;
        }
    }
    if (!apply_cli_args(argc, argv, config, error)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return finalize_cli_config(config, error);
}

// --- token loading ----------------------------------------------------------

core::Status load_auth_token(ObserveConfig& config, std::string& error) noexcept {
    if (!config.auth_token_file.empty()) {
        std::ifstream file(config.auth_token_file, std::ios::in | std::ios::binary);
        if (!file) {
            error = "cannot read auth token file";
            return std::unexpected(core::ErrorCode::NotFound);
        }
        std::string token;
        std::getline(file, token);
        while (!token.empty() && (token.back() == '\r' || token.back() == '\n' ||
                                  token.back() == ' ' || token.back() == '\t')) {
            token.pop_back();
        }
        if (token.empty() || token.size() > 4096U) {
            error = "auth token file is empty or too large";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        config.auth_token = std::move(token);
        return {};
    }
    if (config.auth_token.empty()) {
        const char* env = std::getenv("NEXIGEN_OBSERVE_TOKEN");
        if (env != nullptr && env[0] != '\0') {
            const std::string token(env);
            if (token.size() > 4096U) {
                error = "NEXIGEN_OBSERVE_TOKEN is too large";
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
            config.auth_token = token;
        }
    }
    return {};
}

} // namespace nexigen::observe
