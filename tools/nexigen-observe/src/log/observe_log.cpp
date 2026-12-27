// nexigen::observe — own logging facade and log-directory validation.
#include "nexigen/observe/observe_log.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>

namespace nexigen::observe {

namespace {

bool is_under(const std::filesystem::path& candidate, const std::filesystem::path& base) {
    auto candidate_it = candidate.begin();
    auto base_it = base.begin();
    for (; base_it != base.end(); ++base_it, ++candidate_it) {
        if (candidate_it == candidate.end() || *candidate_it != *base_it) {
            return false;
        }
    }
    return true;
}

bool is_pseudo_path(const std::filesystem::path& absolute) {
    for (const char* blocked : {"/proc", "/sys", "/proc/irq", "/sys/fs/cgroup"}) {
        const std::filesystem::path base(blocked);
        if (is_under(absolute, base)) {
            return true;
        }
    }
    return absolute == std::filesystem::path("/");
}

bool has_symlink_component(const std::filesystem::path& absolute) {
    std::filesystem::path current;
    for (const auto& part : absolute) {
        current /= part;
        std::error_code code;
        const std::filesystem::file_status status = std::filesystem::symlink_status(current, code);
        if (!code && std::filesystem::is_symlink(status)) {
            return true;
        }
    }
    return false;
}

std::filesystem::path normalized_abs(const std::string& raw) {
    std::error_code code;
    std::filesystem::path path(raw);
    if (path.is_relative()) {
        const std::filesystem::path cwd = std::filesystem::current_path(code);
        if (code) {
            return {};
        }
        path = cwd / path;
    }
    return path.lexically_normal();
}

} // namespace

core::Status validate_log_directory(const std::string& raw_path, const std::string& run_dir,
                                    const std::string& session_path, std::string& normalized,
                                    std::string& error) {
    if (raw_path.empty() || raw_path.find('\0') != std::string::npos) {
        error = "log directory is empty or invalid";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::filesystem::path absolute = normalized_abs(raw_path);
    if (absolute.empty() || is_pseudo_path(absolute)) {
        error = "log directory lies on a forbidden pseudo-filesystem";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    for (const std::string& monitored : {run_dir, session_path}) {
        if (monitored.empty()) {
            continue;
        }
        const std::filesystem::path monitored_abs = normalized_abs(monitored);
        if (!monitored_abs.empty() &&
            (is_under(absolute, monitored_abs) || is_under(monitored_abs, absolute))) {
            error = "log directory overlaps a monitored run/session path";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    if (has_symlink_component(absolute)) {
        error = "log directory or one of its components is a symlink";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::string text = absolute.string();
    if (text.size() > 511U) {
        error = "log directory is longer than 511 bytes";
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    normalized = text;
    return {};
}

core::Status create_log_directory(const std::string& normalized_path, std::string& error) noexcept {
    std::error_code code;
    const std::filesystem::path path(normalized_path);
    if (std::filesystem::exists(path, code)) {
        if (code || !std::filesystem::is_directory(path, code) || code) {
            error = "log directory path exists and is not a directory";
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    }
    std::filesystem::create_directories(path, code);
    if (code) {
        error = "cannot create log directory";
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status ObserveLog::initialize(const ObserveLoggingConfig& config,
                                    const ObserveThreadsConfig& threads, const std::string& run_dir,
                                    const std::string& session_path, bool enable_file,
                                    std::string& error) {
    level_ = config.level;
    file_active_ = false;
    flush_failed_.store(false);
    if (const core::Status valid = config.validate(); !valid) {
        error = "invalid logging configuration";
        return valid;
    }
    std::string normalized;
    if (const core::Status checked =
            validate_log_directory(config.directory, run_dir, session_path, normalized, error);
        !checked) {
        return checked;
    }
    directory_ = normalized;
    if (!enable_file) {
        return {};
    }
    if (const core::Status created = create_log_directory(normalized, error); !created) {
        return created;
    }
    const auto policy =
        logging::LoggerPolicyConfig::Builder{}.set_initial_level(config.level).build();
    const auto rotation =
        logging::RotationConfig::Builder{}.set_kind(logging::RotationSchedule::None).build();
    const auto file_policy = logging::FileLogPolicy::Builder{}
                                 .set_rotation(*rotation)
                                 .set_max_file_size_bytes(config.max_file_size_bytes)
                                 .set_max_files(config.max_files)
                                 .set_max_total_bytes(config.max_total_bytes)
                                 .build();
    logging::ValidatedFileLoggerConfig::Builder builder;
    builder.set_app_name("observe");
    builder.set_base_dir(normalized);
    builder.set_file_name(config.file_name);
    builder.set_policy(*policy);
    builder.set_file(*file_policy);
    builder.set_worker_thread(threads.file_logger);
    const auto validated = builder.build();
    if (!validated) {
        error = "file logger initialization failed";
        return std::unexpected(validated.error());
    }
    if (const core::Status started = file_logger_.initialize(*validated); !started) {
        error = "file logger initialization failed";
        return started;
    }
    file_active_ = true;
    return {};
}

void ObserveLog::now_times(std::uint64_t& mono_ns, std::int64_t& utc_ns) const noexcept {
    timespec now{};
    static_cast<void>(::clock_gettime(CLOCK_MONOTONIC_RAW, &now));
    mono_ns = static_cast<std::uint64_t>(now.tv_sec) * 1000000000ULL +
              static_cast<std::uint64_t>(now.tv_nsec);
    if (time_base_resolved_.load(std::memory_order_relaxed)) {
        utc_ns =
            static_cast<std::int64_t>(mono_ns) + utc_offset_ns_.load(std::memory_order_relaxed);
    } else {
        utc_ns = INT64_MIN;
    }
}

void ObserveLog::log(ObserveRole role, core::LogLevel level, std::uint32_t line,
                     std::string_view message) noexcept {
    if (static_cast<unsigned>(level) < static_cast<unsigned>(level_)) {
        return;
    }
    std::uint64_t mono_ns = 0U;
    std::int64_t utc_ns = INT64_MIN;
    now_times(mono_ns, utc_ns);
    ring_.publish(role, mono_ns, utc_ns, level, line, message);
    if (file_active_) {
        file_logger_.log(level, "{}", message);
    }
}

void ObserveLog::set_time_base(bool resolved, std::int64_t utc_offset_ns) noexcept {
    time_base_resolved_.store(resolved, std::memory_order_relaxed);
    utc_offset_ns_.store(utc_offset_ns, std::memory_order_relaxed);
}

core::Status ObserveLog::flush() noexcept {
    if (!file_active_) {
        return {};
    }
    const core::Status result = file_logger_.flush();
    if (!result) {
        flush_failed_.store(true, std::memory_order_relaxed);
    }
    return result;
}

core::Status ObserveLog::shutdown() noexcept {
    if (!file_active_) {
        return {};
    }
    file_active_ = false;
    const core::Status result = file_logger_.quiesce();
    if (!result) {
        flush_failed_.store(true, std::memory_order_relaxed);
    }
    return result;
}

ObserveConsoleBatch ObserveLog::read_after(std::uint64_t after_seq, core::LogLevel min_level,
                                           std::uint32_t limit) const {
    return ring_.read_after(after_seq, min_level, limit);
}

std::uint64_t ObserveLog::latest_seq() const noexcept {
    return ring_.latest_seq();
}

std::string redact_secret(std::string text, std::string_view secret) {
    if (secret.empty()) {
        return text;
    }
    std::size_t position = 0U;
    while ((position = text.find(secret, position)) != std::string::npos) {
        text.replace(position, secret.size(), "<redacted>");
        position += 10U;
    }
    return text;
}

void emit_boot_diagnostic(std::string_view event, std::string_view detail) noexcept {
    std::string clean;
    clean.reserve(detail.size());
    for (const char c : detail) {
        clean.push_back((c == '\n' || c == '\r') ? ' ' : c);
    }
    std::fprintf(stderr, "OBS-BOOT event=%.*s detail=%.*s\n", static_cast<int>(event.size()),
                 event.data(), static_cast<int>(clean.size()), clean.c_str());
    std::fflush(stderr);
}

} // namespace nexigen::observe
