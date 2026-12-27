#pragma once
#include <chrono>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

/// Test-only mutable mirrors of the immutable policy values. Production code
/// uses the nested builders directly; draft fixtures allow tests to stage
/// arbitrary values and observe validation at build().
struct SpamProtectionDraft {
    bool enable_repeat_suppression{false};
    std::uint32_t repeat_suppression_window_ms{1000};
    std::uint32_t max_messages_per_sec_per_shard{100000};
    core::LogLevel bypass_min_level{core::LogLevel::Fatal};

    SpamProtectionDraft& operator=(const SpamProtectionConfig& cfg) noexcept {
        enable_repeat_suppression = cfg.enable_repeat_suppression();
        repeat_suppression_window_ms = cfg.repeat_suppression_window_ms();
        max_messages_per_sec_per_shard = cfg.max_messages_per_sec_per_shard();
        bypass_min_level = cfg.bypass_min_level();
        return *this;
    }
    [[nodiscard]] core::Result<SpamProtectionConfig>
    try_build(std::string_view* failure = nullptr) const noexcept {
        SpamProtectionConfig::Builder builder;
        builder.set_enable_repeat_suppression(enable_repeat_suppression)
            .set_repeat_suppression_window_ms(repeat_suppression_window_ms)
            .set_max_messages_per_sec_per_shard(max_messages_per_sec_per_shard)
            .set_bypass_min_level(bypass_min_level);
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        return "SpamProtectionConfig(enable_repeat_suppression=" +
               std::string(enable_repeat_suppression ? "true" : "false") +
               ", repeat_suppression_window_ms=" + std::to_string(repeat_suppression_window_ms) +
               ", max_messages_per_sec_per_shard=" +
               std::to_string(max_messages_per_sec_per_shard) +
               ", bypass_min_level=" + std::string(core::to_string(bypass_min_level)) + ")";
    }
};

struct ThrottleConfigDraft {
    bool enabled{false};
    std::uint64_t max_records_per_window{0};
    std::uint64_t window_ns{0};

    ThrottleConfigDraft& operator=(const ThrottleConfig& cfg) noexcept {
        enabled = cfg.enabled();
        max_records_per_window = cfg.max_records_per_window();
        window_ns = cfg.window_ns();
        return *this;
    }
    [[nodiscard]] core::Result<ThrottleConfig>
    try_build(std::string_view* failure = nullptr) const noexcept {
        ThrottleConfig::Builder builder;
        builder.set_enabled(enabled)
            .set_max_records_per_window(max_records_per_window)
            .set_window_ns(window_ns);
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        return "ThrottleConfig(enabled=" + std::string(enabled ? "true" : "false") +
               ", max_records_per_window=" + std::to_string(max_records_per_window) +
               ", window_ns=" + std::to_string(window_ns) + ")";
    }
};

struct RotationConfigDraft {
    RotationSchedule kind{RotationSchedule::Hourly};
    std::uint64_t custom_ns{0};

    RotationConfigDraft& operator=(const RotationConfig& cfg) noexcept {
        kind = cfg.kind();
        custom_ns = cfg.custom_ns();
        return *this;
    }
    [[nodiscard]] core::Result<RotationConfig>
    try_build(std::string_view* failure = nullptr) const noexcept {
        RotationConfig::Builder builder;
        builder.set_kind(kind).set_custom_ns(custom_ns);
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        return "RotationConfig(kind=" + std::string(logging::to_string(kind)) +
               ", custom_ns=" + std::to_string(custom_ns) + ")";
    }
};

struct FileLogPolicyDraft {
    RotationConfigDraft rotation{};
    std::uint64_t max_file_size_bytes{104857600ULL};
    std::uint32_t max_files{0U};
    std::uint64_t max_total_bytes{0ULL};

    FileLogPolicyDraft& operator=(const FileLogPolicy& cfg) noexcept {
        rotation = cfg.rotation();
        max_file_size_bytes = cfg.max_file_size_bytes();
        max_files = cfg.max_files();
        max_total_bytes = cfg.max_total_bytes();
        return *this;
    }
    [[nodiscard]] core::Result<FileLogPolicy>
    try_build(std::string_view* failure = nullptr) const noexcept {
        auto rotation_cfg = rotation.try_build(failure);
        if (!rotation_cfg) {
            return std::unexpected(rotation_cfg.error());
        }
        FileLogPolicy::Builder builder;
        builder.set_rotation(std::move(*rotation_cfg))
            .set_max_file_size_bytes(max_file_size_bytes)
            .set_max_files(max_files)
            .set_max_total_bytes(max_total_bytes);
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        return "FileLogPolicy(rotation=" + rotation.to_string() +
               ", max_file_size_bytes=" + std::to_string(max_file_size_bytes) +
               ", max_files=" + std::to_string(max_files) +
               ", max_total_bytes=" + std::to_string(max_total_bytes) + ")";
    }
};

struct LoggerPolicyConfigDraft {
    core::LogLevel initial_level{core::LogLevel::Info};
    std::uint32_t worker_poll_interval_us{1000};
    SpamProtectionDraft spam_protection{};

    LoggerPolicyConfigDraft& operator=(const LoggerPolicyConfig& cfg) noexcept {
        initial_level = cfg.initial_level();
        worker_poll_interval_us = cfg.worker_poll_interval_us();
        spam_protection = cfg.spam_protection();
        return *this;
    }
    [[nodiscard]] core::Result<LoggerPolicyConfig>
    try_build(std::string_view* failure = nullptr) const noexcept {
        auto spam = spam_protection.try_build(failure);
        if (!spam) {
            return std::unexpected(spam.error());
        }
        LoggerPolicyConfig::Builder builder;
        builder.set_initial_level(initial_level)
            .set_worker_poll_interval_us(worker_poll_interval_us)
            .set_spam_protection(std::move(*spam));
        return builder.build(failure);
    }
    [[nodiscard]] std::string to_string() const {
        return "LoggerPolicyConfig(initial_level=" + std::string(core::to_string(initial_level)) +
               ", worker_poll_interval_us=" + std::to_string(worker_poll_interval_us) +
               ", spam_protection=" + spam_protection.to_string() + ")";
    }
};

struct FileLogDraft;
struct ConsoleLogDraft;
struct Iceoryx2LogDraft;
struct LogDaemonDraft;
} // namespace nexigen::logging

namespace nexigen::test_support {
inline void copy_file(const logging::ValidatedFileLoggerConfig&, logging::FileLogDraft&) noexcept;
inline void copy_console(const logging::ValidatedConsoleLoggerConfig&,
                         logging::ConsoleLogDraft&) noexcept;
inline void copy_ice(const logging::ValidatedIceoryx2LoggerConfig&,
                     logging::Iceoryx2LogDraft&) noexcept;
inline void copy_daemon(const logging::ValidatedLogDaemonConfig&,
                        logging::LogDaemonDraft&) noexcept;
} // namespace nexigen::test_support

namespace nexigen::logging {

namespace draft_json {
[[nodiscard]] inline bool decode_string(const nlohmann::json& j, const char* key,
                                        std::string& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}
[[nodiscard]] inline bool decode_bool(const nlohmann::json& j, const char* key,
                                      bool& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    out = it->get<bool>();
    return true;
}
template <class T>
[[nodiscard]] inline bool decode_unsigned(const nlohmann::json& j, const char* key,
                                          T& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_number_unsigned()) {
        return false;
    }
    const auto value = it->get<std::uint64_t>();
    if (value > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
        return false;
    }
    out = static_cast<T>(value);
    return true;
}
template <class Enum>
[[nodiscard]] inline bool decode_enum(const nlohmann::json& j, const char* key,
                                      Enum& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    Enum parsed = out;
    if (!from_string(it->get_ref<const std::string&>(), parsed)) {
        return false;
    }
    out = parsed;
    return true;
}
[[nodiscard]] inline bool read_optional_throttle(const nlohmann::json& document, const char* key,
                                                 ThrottleConfigDraft& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    if (!it->is_object()) {
        return false;
    }
    ThrottleConfigDraft parsed = out;
    if (!decode_bool(*it, "enabled", parsed.enabled) ||
        !decode_unsigned(*it, "max_records_per_window", parsed.max_records_per_window) ||
        !decode_unsigned(*it, "window_ns", parsed.window_ns)) {
        return false;
    }
    out = parsed;
    return true;
}
[[nodiscard]] inline bool read_optional_rotation(const nlohmann::json& document, const char* key,
                                                 RotationConfigDraft& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    if (!it->is_object()) {
        return false;
    }
    RotationConfigDraft parsed = out;
    if (!decode_enum(*it, "kind", parsed.kind) ||
        !decode_unsigned(*it, "custom_ns", parsed.custom_ns)) {
        return false;
    }
    out = parsed;
    return true;
}
[[nodiscard]] inline bool read_optional_spam(const nlohmann::json& document, const char* key,
                                             SpamProtectionDraft& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    if (!it->is_object()) {
        return false;
    }
    SpamProtectionDraft parsed = out;
    if (!decode_bool(*it, "enable_repeat_suppression", parsed.enable_repeat_suppression) ||
        !decode_unsigned(*it, "repeat_suppression_window_ms",
                         parsed.repeat_suppression_window_ms) ||
        !decode_unsigned(*it, "max_messages_per_sec_per_shard",
                         parsed.max_messages_per_sec_per_shard) ||
        !decode_enum(*it, "bypass_min_level", parsed.bypass_min_level)) {
        return false;
    }
    out = parsed;
    return true;
}
[[nodiscard]] inline bool read_optional_level(const nlohmann::json& document, const char* key,
                                              core::LogLevel& out) noexcept {
    return decode_enum(document, key, out);
}
[[nodiscard]] inline bool read_optional_worker(const nlohmann::json& document, const char* key,
                                               nexigen::runtime::ThreadSpec& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    return nexigen::runtime::parse_thread_spec_json(*it, out);
}
[[nodiscard]] inline bool read_optional_cpu_set(const nlohmann::json& document, const char* key,
                                                nexigen::runtime::CpuSet& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    nexigen::runtime::CpuSet parsed = out;
    if (!nexigen::runtime::parse_cpu_set_json(*it, parsed)) {
        return false;
    }
    out = parsed;
    return true;
}
[[nodiscard]] inline bool read_optional_poll(const nlohmann::json& document, const char* key,
                                             std::uint32_t& out) noexcept {
    return decode_unsigned(document, key, out);
}
[[nodiscard]] inline bool read_optional_app_id(const nlohmann::json& document, const char* key,
                                               core::AppId& out) noexcept {
    const auto it = document.find(key);
    if (it == document.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto created = core::AppId::create(it->get<std::string>());
    if (!created) {
        return false;
    }
    out = *created;
    return true;
}
[[nodiscard]] inline nlohmann::json throttle_json(const ThrottleConfigDraft& cfg) {
    return nlohmann::json{{"enabled", cfg.enabled},
                          {"max_records_per_window", cfg.max_records_per_window},
                          {"window_ns", cfg.window_ns}};
}
[[nodiscard]] inline nlohmann::json rotation_json(const RotationConfigDraft& cfg) {
    return nlohmann::json{{"kind", std::string(to_string(cfg.kind))}, {"custom_ns", cfg.custom_ns}};
}
} // namespace draft_json

struct FileLogDraft {
    std::string app_name{"nexigen"};
    std::string base_dir{};
    std::string file_name{"app.jsonl"};
    LoggerPolicyConfigDraft policy{};
    ThrottleConfigDraft throttle{};
    FileLogPolicyDraft file{};
    nexigen::runtime::ThreadSpec worker_thread{};
    [[nodiscard]] core::Result<ValidatedFileLoggerConfig>
    build(std::string_view* f = nullptr) const noexcept {
        std::string_view policy_error{};
        std::string_view throttle_error{};
        std::string_view file_error{};
        auto policy_cfg = policy.try_build(&policy_error);
        auto throttle_cfg = throttle.try_build(&throttle_error);
        auto file_cfg = file.try_build(&file_error);
        if (!policy_cfg || !throttle_cfg || !file_cfg) {
            // Preserve the historical validation precedence: outer fields
            // (base_dir, file_name, app_name) before nested policy values and
            // worker_thread after throttle/rotation.
            ValidatedFileLoggerConfig::Builder probe;
            probe.set_app_name(app_name)
                .set_base_dir(base_dir)
                .set_file_name(file_name)
                .set_policy(LoggerPolicyConfig{})
                .set_throttle(ThrottleConfig{})
                .set_file(FileLogPolicy{})
                .set_worker_thread(worker_thread);
            std::string_view outer_error{};
            const auto outer = probe.build(&outer_error);
            if (!outer) {
                if (outer_error != "worker_thread" || throttle_cfg) {
                    if (f != nullptr) {
                        *f = outer_error;
                    }
                    return std::unexpected(core::ErrorCode::InvalidArgument);
                }
            }
            std::string_view token = !throttle_cfg ? throttle_error
                                     : !file_cfg   ? file_error
                                     : !policy_cfg ? policy_error
                                                   : outer_error;
            if (f != nullptr) {
                *f = token;
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        ValidatedFileLoggerConfig::Builder b;
        b.set_app_name(app_name)
            .set_base_dir(base_dir)
            .set_file_name(file_name)
            .set_policy(std::move(*policy_cfg))
            .set_throttle(std::move(*throttle_cfg))
            .set_file(std::move(*file_cfg))
            .set_worker_thread(worker_thread);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        std::string out =
            "FileLoggerConfig(app=" + app_name + ", base_dir=" + base_dir +
            ", file_name=" + file_name +
            ", level=" + std::string(core::to_string(policy.initial_level)) +
            ", max_file_size_bytes=" + std::to_string(file.max_file_size_bytes) +
            ", max_files=" + std::to_string(file.max_files) +
            ", max_total_bytes=" + std::to_string(file.max_total_bytes) +
            ", throttle=" + throttle.to_string() +
            ", spam_protection=" + policy.spam_protection.to_string() +
            ", rotation=" + file.rotation.to_string() +
            ", worker_thread=" + worker_thread.to_string() +
            ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) + ")";
        return out;
    }
    operator ValidatedFileLoggerConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const FileLogDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const FileLogDraft& cfg) {
    j = nlohmann::json{
        {"app_name", cfg.app_name},
        {"base_dir", cfg.base_dir},
        {"file_name", cfg.file_name},
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"spam_protection", cfg.policy.spam_protection.try_build().has_value()
                                ? *cfg.policy.spam_protection.try_build()
                                : SpamProtectionConfig{}},
        {"worker_thread", cfg.worker_thread},
        {"max_file_size_bytes", cfg.file.max_file_size_bytes},
        {"max_files", cfg.file.max_files},
        {"max_total_bytes", cfg.file.max_total_bytes},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
    };
    j["throttle"] = draft_json::throttle_json(cfg.throttle);
    j["rotation"] = draft_json::rotation_json(cfg.file.rotation);
}
namespace file_draft_decode {
[[nodiscard]] inline bool identity(const nlohmann::json& j, FileLogDraft& parsed,
                                   nexigen::runtime::CpuSet& legacy) noexcept {
    return draft_json::decode_string(j, "app_name", parsed.app_name) &&
           draft_json::decode_string(j, "base_dir", parsed.base_dir) &&
           draft_json::decode_string(j, "file_name", parsed.file_name) &&
           draft_json::read_optional_rotation(j, "rotation", parsed.file.rotation) &&
           draft_json::read_optional_worker(j, "worker_thread", parsed.worker_thread) &&
           draft_json::read_optional_cpu_set(j, "background_cpus", legacy);
}
[[nodiscard]] inline bool policy(const nlohmann::json& j, FileLogDraft& parsed) noexcept {
    return draft_json::read_optional_level(j, "initial_level", parsed.policy.initial_level) &&
           draft_json::read_optional_throttle(j, "throttle", parsed.throttle) &&
           draft_json::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection) &&
           draft_json::decode_unsigned(j, "max_file_size_bytes", parsed.file.max_file_size_bytes) &&
           draft_json::decode_unsigned(j, "max_files", parsed.file.max_files) &&
           draft_json::decode_unsigned(j, "max_total_bytes", parsed.file.max_total_bytes) &&
           draft_json::read_optional_poll(j, "worker_poll_interval_us",
                                          parsed.policy.worker_poll_interval_us);
}
} // namespace file_draft_decode
inline void from_json(const nlohmann::json& j, FileLogDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    FileLogDraft parsed = o;
    runtime::CpuSet legacy_background{};
    if (!file_draft_decode::identity(j, parsed, legacy_background) ||
        !file_draft_decode::policy(j, parsed)) {
        return;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    o = std::move(parsed);
}
inline core::Result<ValidatedFileLoggerConfig>
make_validated_file_logger_config(const FileLogDraft& c, std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status apply_to(const Settings& settings, FileLogDraft& out) noexcept {
    if (!settings.sinks().file().has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const FileSinkSettings& file = *settings.sinks().file();
    if (file.log_root_directory.empty() || file.log_root_directory.size() > 511 ||
        file.log_root_directory.find('\0') != std::string::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    out.base_dir = file.log_root_directory;
    out.file.max_file_size_bytes = file.max_file_size_bytes;
    out.policy.initial_level = settings.options().initial_log_level();
    out.policy.worker_poll_interval_us = settings.options().worker_poll_interval_us();
    out.policy.spam_protection = settings.options().spam_protection();
    return {};
}

struct ConsoleLogDraft {
    LoggerPolicyConfigDraft policy{};
    nexigen::runtime::ThreadSpec worker_thread{};
    [[nodiscard]] core::Result<ValidatedConsoleLoggerConfig>
    build(std::string_view* f = nullptr) const noexcept {
        auto policy_cfg = policy.try_build(f);
        if (!policy_cfg) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        ValidatedConsoleLoggerConfig::Builder b;
        b.set_policy(std::move(*policy_cfg)).set_worker_thread(worker_thread);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        return "ConsoleLogger::Config(level=" + std::string(core::to_string(policy.initial_level)) +
               ", worker_thread=" + worker_thread.to_string() +
               ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) +
               ", spam_protection=" + policy.spam_protection.to_string() + ")";
    }
    operator ValidatedConsoleLoggerConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const ConsoleLogDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const ConsoleLogDraft& cfg) {
    SpamProtectionConfig::Builder spam_builder;
    spam_builder.set_enable_repeat_suppression(cfg.policy.spam_protection.enable_repeat_suppression)
        .set_repeat_suppression_window_ms(cfg.policy.spam_protection.repeat_suppression_window_ms)
        .set_max_messages_per_sec_per_shard(
            cfg.policy.spam_protection.max_messages_per_sec_per_shard)
        .set_bypass_min_level(cfg.policy.spam_protection.bypass_min_level);
    auto spam = spam_builder.build();
    j = nlohmann::json{
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
        {"spam_protection", spam ? *spam : SpamProtectionConfig{}},
    };
}
inline void from_json(const nlohmann::json& j, ConsoleLogDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    ConsoleLogDraft parsed = o;
    runtime::CpuSet legacy_background{};
    const bool ok =
        draft_json::read_optional_level(j, "initial_level", parsed.policy.initial_level) &&
        draft_json::read_optional_cpu_set(j, "background_cpus", legacy_background) &&
        draft_json::read_optional_worker(j, "worker_thread", parsed.worker_thread) &&
        draft_json::read_optional_poll(j, "worker_poll_interval_us",
                                       parsed.policy.worker_poll_interval_us) &&
        draft_json::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection);
    if (!ok) {
        return;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    o = parsed;
}
inline core::Result<ValidatedConsoleLoggerConfig>
make_validated_console_logger_config(const ConsoleLogDraft& c,
                                     std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status apply_to(const Settings& settings, ConsoleLogDraft& out) noexcept {
    out.policy.initial_level = settings.options().initial_log_level();
    out.policy.worker_poll_interval_us = settings.options().worker_poll_interval_us();
    out.policy.spam_protection = settings.options().spam_protection();
    return {};
}

struct Iceoryx2LogDraft {
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
    core::AppId app_id{core::AppId::from_literal("NEXG")};
    std::uint32_t max_subscribers{static_cast<std::uint32_t>(kLogServiceMaxSubscribers)};
    std::uint32_t history_size{static_cast<std::uint32_t>(kLogServiceHistoryDepth)};
    LoggerPolicyConfigDraft policy{};
    ThrottleConfigDraft throttle{};
    nexigen::runtime::ThreadSpec worker_thread{};
    [[nodiscard]] core::Result<ValidatedIceoryx2LoggerConfig>
    build(std::string_view* f = nullptr) const noexcept {
        std::string_view policy_error{};
        std::string_view throttle_error{};
        auto policy_cfg = policy.try_build(&policy_error);
        auto throttle_cfg = throttle.try_build(&throttle_error);
        if (!policy_cfg || !throttle_cfg) {
            // Transport fields and worker_thread validate before throttle.
            ValidatedIceoryx2LoggerConfig::Builder probe;
            probe.set_service_name(service_name)
                .set_app_id(app_id)
                .set_max_subscribers(max_subscribers)
                .set_history_size(history_size)
                .set_policy(LoggerPolicyConfig{})
                .set_throttle(ThrottleConfig{})
                .set_worker_thread(worker_thread);
            std::string_view outer_error{};
            const auto outer = probe.build(&outer_error);
            if (!outer) {
                if (outer_error != "worker_thread" || throttle_cfg) {
                    if (f != nullptr) {
                        *f = outer_error;
                    }
                    return std::unexpected(core::ErrorCode::InvalidArgument);
                }
            }
            std::string_view token = !throttle_cfg ? throttle_error
                                     : !policy_cfg ? policy_error
                                                   : outer_error;
            if (f != nullptr) {
                *f = token;
            }
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        ValidatedIceoryx2LoggerConfig::Builder b;
        b.set_service_name(service_name)
            .set_app_id(app_id)
            .set_max_subscribers(max_subscribers)
            .set_history_size(history_size)
            .set_policy(std::move(*policy_cfg))
            .set_throttle(std::move(*throttle_cfg))
            .set_worker_thread(worker_thread);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        std::string out =
            "Iceoryx2LoggerConfig(service=" + service_name + ", app=" + app_id.to_string() +
            ", subscribers=" + std::to_string(max_subscribers) +
            ", history=" + std::to_string(history_size) +
            ", level=" + std::string(core::to_string(policy.initial_level)) +
            ", throttle=" + throttle.to_string() +
            ", spam_protection=" + policy.spam_protection.to_string() +
            ", worker_thread=" + worker_thread.to_string() +
            ", worker_poll_interval_us=" + std::to_string(policy.worker_poll_interval_us) + ")";
        return out;
    }
    operator ValidatedIceoryx2LoggerConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const Iceoryx2LogDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const Iceoryx2LogDraft& cfg) {
    SpamProtectionConfig::Builder spam_builder;
    spam_builder.set_enable_repeat_suppression(cfg.policy.spam_protection.enable_repeat_suppression)
        .set_repeat_suppression_window_ms(cfg.policy.spam_protection.repeat_suppression_window_ms)
        .set_max_messages_per_sec_per_shard(
            cfg.policy.spam_protection.max_messages_per_sec_per_shard)
        .set_bypass_min_level(cfg.policy.spam_protection.bypass_min_level);
    auto spam = spam_builder.build();
    j = nlohmann::json{
        {"service_name", cfg.service_name},
        {"app_id", cfg.app_id},
        {"max_subscribers", cfg.max_subscribers},
        {"history_size", cfg.history_size},
        {"initial_level", std::string(core::to_string(cfg.policy.initial_level))},
        {"spam_protection", spam ? *spam : SpamProtectionConfig{}},
        {"worker_thread", cfg.worker_thread},
        {"worker_poll_interval_us", cfg.policy.worker_poll_interval_us},
    };
    j["throttle"] = draft_json::throttle_json(cfg.throttle);
}
inline void from_json(const nlohmann::json& j, Iceoryx2LogDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    Iceoryx2LogDraft parsed = o;
    runtime::CpuSet legacy_background{};
    const bool ok =
        draft_json::decode_string(j, "service_name", parsed.service_name) &&
        draft_json::read_optional_app_id(j, "app_id", parsed.app_id) &&
        draft_json::decode_unsigned(j, "max_subscribers", parsed.max_subscribers) &&
        draft_json::decode_unsigned(j, "history_size", parsed.history_size) &&
        draft_json::read_optional_level(j, "initial_level", parsed.policy.initial_level) &&
        draft_json::read_optional_throttle(j, "throttle", parsed.throttle) &&
        draft_json::read_optional_spam(j, "spam_protection", parsed.policy.spam_protection) &&
        draft_json::read_optional_cpu_set(j, "background_cpus", legacy_background) &&
        draft_json::read_optional_worker(j, "worker_thread", parsed.worker_thread) &&
        draft_json::read_optional_poll(j, "worker_poll_interval_us",
                                       parsed.policy.worker_poll_interval_us);
    if (!ok) {
        return;
    }
    if (parsed.worker_thread.cpus().empty() && !legacy_background.empty()) {
        parsed.worker_thread.set_cpus(legacy_background);
    }
    if (!parsed.build().has_value()) {
        return;
    }
    o = std::move(parsed);
}
inline core::Result<ValidatedIceoryx2LoggerConfig>
make_validated_iceoryx2_logger_config(const Iceoryx2LogDraft& c,
                                      std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status apply_to(const Settings& settings, Iceoryx2LogDraft& out) noexcept {
    out.policy.initial_level = settings.options().initial_log_level();
    out.policy.worker_poll_interval_us = settings.options().worker_poll_interval_us();
    out.policy.spam_protection = settings.options().spam_protection();
    if (!settings.sinks().iceoryx2().service_name.empty()) {
        out.service_name = settings.sinks().iceoryx2().service_name;
    }
    out.throttle = settings.sinks().iceoryx2().throttle;
    return {};
}

struct LogDaemonDraft {
    std::string service_name{com::run_scoped_service("Log", "Nexigen/Log/nexigen")};
    std::string log_directory{"/var/log/nexigen"};
    std::uint64_t max_file_size_mb{20};
    std::uint32_t max_archive_files{5};
    core::LogLevel min_log_level_storage{core::LogLevel::Warning};
    std::uint32_t batch_flush_interval_ms{500};
    nexigen::runtime::ThreadSpec main_thread{};
    [[nodiscard]] core::Result<ValidatedLogDaemonConfig>
    build(std::string_view* f = nullptr) const noexcept {
        ValidatedLogDaemonConfig::Builder b;
        b.set_service_name(service_name)
            .set_log_directory(log_directory)
            .set_max_file_size_mb(max_file_size_mb)
            .set_max_archive_files(max_archive_files)
            .set_min_log_level_storage(min_log_level_storage)
            .set_batch_flush_interval_ms(batch_flush_interval_ms)
            .set_main_thread(main_thread);
        return b.build(f);
    }
    [[nodiscard]] core::Status validate(std::string_view* f = nullptr) const noexcept {
        auto r = build(f);
        return r ? core::Status{} : core::Status{std::unexpected(r.error())};
    }
    [[nodiscard]] std::string to_string() const {
        std::string out = "LogDaemonConfig(service=" + service_name + ", log_dir=" + log_directory +
                          ", max_file_mb=" + std::to_string(max_file_size_mb) +
                          ", max_archives=" + std::to_string(max_archive_files) +
                          ", min_level=" + std::string(core::to_string(min_log_level_storage)) +
                          ", flush_interval_ms=" + std::to_string(batch_flush_interval_ms) +
                          ", main_thread=" + main_thread.to_string() + ")";
        return out;
    }
    operator ValidatedLogDaemonConfig() const {
        auto v = build();
        return *v;
    }
};
inline std::string to_string(const LogDaemonDraft& c) {
    return c.to_string();
}
inline void to_json(nlohmann::json& j, const LogDaemonDraft& cfg) {
    j = nlohmann::json{
        {"service_name", cfg.service_name},
        {"log_directory", cfg.log_directory},
        {"max_file_size_mb", cfg.max_file_size_mb},
        {"max_archive_files", cfg.max_archive_files},
        {"min_log_level_storage", cfg.min_log_level_storage},
        {"main_thread", cfg.main_thread},
        {"batch_flush_interval_ms", cfg.batch_flush_interval_ms},
    };
}
inline void from_json(const nlohmann::json& j, LogDaemonDraft& o) noexcept {
    if (!j.is_object()) {
        return;
    }
    nlohmann::json merged = nlohmann::json::object();
    to_json(merged, o);
    for (auto it = j.begin(); it != j.end(); ++it) {
        merged[it.key()] = *it;
    }
    auto v = ValidatedLogDaemonConfig::from_json(merged);
    if (!v) {
        return;
    }
    test_support::copy_daemon(*v, o);
}
inline core::Result<ValidatedLogDaemonConfig>
make_validated_log_daemon_config(const LogDaemonDraft& c, std::string_view* f = nullptr) noexcept {
    return c.build(f);
}
inline core::Status parse_log_daemon_config(const nlohmann::json& j, LogDaemonDraft& o,
                                            core::SettingsDiagnostic* why = nullptr) noexcept {
    if (!j.is_object()) {
        return {};
    }
    core::SettingsDiagnostic local{};
    auto v = nexigen::logging::parse_log_daemon_config(j, &local);
    if (!v) {
        if (why != nullptr) *why = local;
        return std::unexpected(v.error());
    }
    test_support::copy_daemon(*v, o);
    return {};
}
} // namespace nexigen::logging

namespace nexigen::test_support {
inline void copy_file(const logging::ValidatedFileLoggerConfig& v,
                      logging::FileLogDraft& d) noexcept {
    d.app_name = std::string(v.app_name());
    d.base_dir = std::string(v.base_dir());
    d.file_name = std::string(v.file_name());
    d.policy = v.policy();
    d.throttle = v.throttle();
    d.file = v.file();
    d.worker_thread = v.worker_thread();
}
inline void copy_console(const logging::ValidatedConsoleLoggerConfig& v,
                         logging::ConsoleLogDraft& d) noexcept {
    d.policy = v.policy();
    d.worker_thread = v.worker_thread();
}
inline void copy_ice(const logging::ValidatedIceoryx2LoggerConfig& v,
                     logging::Iceoryx2LogDraft& d) noexcept {
    d.service_name = std::string(v.service_name());
    d.app_id = v.app_id();
    d.max_subscribers = v.max_subscribers();
    d.history_size = v.history_size();
    d.policy = v.policy();
    d.throttle = v.throttle();
    d.worker_thread = v.worker_thread();
}
inline void copy_daemon(const logging::ValidatedLogDaemonConfig& v,
                        logging::LogDaemonDraft& d) noexcept {
    d.service_name = std::string(v.service_name());
    d.log_directory = std::string(v.log_directory());
    d.max_file_size_mb = v.max_file_size_mb();
    d.max_archive_files = v.max_archive_files();
    d.min_log_level_storage = v.min_log_level_storage();
    d.batch_flush_interval_ms = v.batch_flush_interval_ms();
    d.main_thread = v.main_thread();
}
} // namespace nexigen::test_support
