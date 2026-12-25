// nexigen::logging — cold-path JSON serialization for FileLoggerConfig and
// the settings→config mapping (spec logging/file-logger, logging/logging-settings,
// logging/config-json).
//
// Strictly non-throwing under `JSON_NOEXCEPTION=1`: any malformed known field
// aborts the whole object and leaves the caller's `out` untouched; unknown keys
// are ignored and a non-object document is ignored.
// nlohmann/json headers trigger -Wnull-dereference under -O3 (pre-existing
// upstream issue). Suppress for this TU only — the JSON code is cold-path.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnull-dereference"
#include <nlohmann/json.hpp>
#include <nexigen/core/json_field.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/logging/detail/config_json.hpp>
#pragma GCC diagnostic pop

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/file_logger_config.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/logger_cold_path.hpp>
#include <nexigen/logging/rotation_schedule.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging {

void to_json(nlohmann::json& j, const FileLoggerConfig& cfg) {
    j = nlohmann::json{
        {"app_name", cfg.app_name},
        {"base_dir", cfg.base_dir},
        {"file_name", cfg.file_name},
        {"initial_level", std::string(to_string(cfg.initial_level))},
        {"spam_protection", cfg.spam_protection},
        {"background_cpus", cfg.background_cpus},
        {"worker_thread", cfg.worker_thread},
        {"max_file_size_bytes", cfg.max_file_size_bytes},
        {"max_files", cfg.max_files},
        {"max_total_bytes", cfg.max_total_bytes},
        {"worker_poll_interval_us", cfg.worker_poll_interval_us},
    };
    detail::write_throttle_json(j["throttle"], cfg.throttle);
    detail::write_rotation_json(j["rotation"], cfg.rotation);
}

void from_json(const nlohmann::json& j, FileLoggerConfig& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    FileLoggerConfig parsed = out;
    if (!core::detail::read_optional_string(j, "app_name", parsed.app_name) ||
        !core::detail::read_optional_string(j, "base_dir", parsed.base_dir) ||
        !core::detail::read_optional_string(j, "file_name", parsed.file_name) ||
        !detail::read_optional_level(j, "initial_level", parsed.initial_level) ||
        !detail::read_optional_throttle(j, "throttle", parsed.throttle) ||
        !detail::read_optional_spam(j, "spam_protection", parsed.spam_protection) ||
        !detail::read_optional_rotation(j, "rotation", parsed.rotation) ||
        !detail::read_optional_cpu_set(j, "background_cpus", parsed.background_cpus) ||
        !detail::read_optional_worker(j, "worker_thread", parsed.worker_thread) ||
        !core::detail::read_optional_unsigned(j, "max_file_size_bytes",
                                              parsed.max_file_size_bytes) ||
        !core::detail::read_optional_unsigned(j, "max_files", parsed.max_files) ||
        !core::detail::read_optional_unsigned(j, "max_total_bytes", parsed.max_total_bytes) ||
        !detail::read_optional_poll(j, "worker_poll_interval_us", parsed.worker_poll_interval_us)) {
        return;
    }
    out = std::move(parsed);
}

core::Status apply_to(const Settings& settings, FileLoggerConfig& out) noexcept {
    if (!settings.sinks.file.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const FileSinkSettings& file = *settings.sinks.file;
    if (file.log_root_directory.empty() || file.log_root_directory.size() > 511 ||
        file.log_root_directory.find('\0') != std::string::npos) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    out.base_dir = file.log_root_directory;
    out.max_file_size_bytes = file.max_file_size_bytes;
    detail::apply_common_settings(settings, out.initial_level, out.worker_poll_interval_us,
                                  out.spam_protection);
    return {};
}

} // namespace nexigen::logging
