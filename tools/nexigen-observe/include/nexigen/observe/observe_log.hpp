// nexigen::observe — own logging facade, console ring, path validation.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <nexigen/observe/observe_console_ring.hpp>
#include <nexigen/observe/observe_logging_config.hpp>
#include <nexigen/observe/observe_threads_config.hpp>

namespace nexigen::observe {

/// @brief Validate and normalize `logging.directory` against monitored paths.
///
/// Rejects `/`, `/proc`, `/sys`, `/proc/irq`, `/sys/fs/cgroup` (and descendants),
/// monitored run/session/artifact paths, and existing symlinks.
[[nodiscard]] core::Status validate_log_directory(const std::string& raw_path,
                                                  const std::string& run_dir,
                                                  const std::string& session_path,
                                                  std::string& normalized, std::string& error);
/// @brief Create the validated log directory (the sole server write exception).
[[nodiscard]] core::Status create_log_directory(const std::string& normalized_path,
                                                std::string& error) noexcept;

/// @brief Tool-local facade over `logging::FileLogger` plus the console ring.
class ObserveLog {
public:
    using BackingLogger = logging::FileLogger<64, 1024, 8>;

    ObserveLog() noexcept = default;
    ObserveLog(const ObserveLog&) = delete;
    ObserveLog& operator=(const ObserveLog&) = delete;

    /// @brief Initialize own logging (optionally without file sink for headless modes).
    [[nodiscard]] core::Status initialize(const ObserveLoggingConfig& config,
                                          const ObserveThreadsConfig& threads,
                                          const std::string& run_dir,
                                          const std::string& session_path, bool enable_file,
                                          std::string& error);
    /// @brief Publish a preformatted record to the ring and file logger.
    void log(ObserveRole role, core::LogLevel level, std::uint32_t line,
             std::string_view message) noexcept;
    /// @brief Format and log a message into a fixed stack buffer.
    template <class... Args>
    void logf(ObserveRole role, core::LogLevel level, std::uint32_t line,
              std::format_string<Args...> fmt, Args&&... args) noexcept {
        std::array<char, kObserveConsoleMessageBytes + 1U> buffer{};
        const auto result = std::format_to_n(buffer.data(), kObserveConsoleMessageBytes, fmt,
                                             std::forward<Args>(args)...);
        const std::size_t reported = static_cast<std::size_t>(result.size);
        const std::size_t size =
            reported > kObserveConsoleMessageBytes ? kObserveConsoleMessageBytes : reported;
        log(role, level, line, std::string_view(buffer.data(), size));
    }
    /// @brief Update resolved UTC offset used for new records.
    void set_time_base(bool resolved, std::int64_t utc_offset_ns) noexcept;
    /// @brief Control-plane flush of accepted records to disk.
    [[nodiscard]] core::Status flush() noexcept;
    /// @brief Flush and quiesce the file logger after workers stop.
    [[nodiscard]] core::Status shutdown() noexcept;
    /// @brief Read console records after `after_seq`.
    [[nodiscard]] ObserveConsoleBatch read_after(std::uint64_t after_seq, core::LogLevel min_level,
                                                 std::uint32_t limit) const;
    /// @brief Latest console sequence.
    [[nodiscard]] std::uint64_t latest_seq() const noexcept;
    /// @brief Access the ring directly (tests/SSE).
    [[nodiscard]] const ObserveConsoleRing& ring() const noexcept { return ring_; }
    /// @brief Configured minimum level.
    [[nodiscard]] core::LogLevel level() const noexcept { return level_; }
    /// @brief Whether file logging is active.
    [[nodiscard]] bool file_active() const noexcept { return file_active_; }
    /// @brief Whether a file flush error latched.
    [[nodiscard]] bool flush_failed() const noexcept { return flush_failed_.load(); }
    /// @brief Normalized log directory.
    [[nodiscard]] const std::string& directory() const noexcept { return directory_; }

private:
    void now_times(std::uint64_t& mono_ns, std::int64_t& utc_ns) const noexcept;

    ObserveConsoleRing ring_{};
    BackingLogger file_logger_{};
    std::string directory_{};
    core::LogLevel level_{core::LogLevel::Info};
    bool file_active_{false};
    std::atomic<bool> time_base_resolved_{false};
    std::atomic<std::int64_t> utc_offset_ns_{0};
    std::atomic<bool> flush_failed_{false};
};

/// @brief Escape/redact configured token occurrences in a diagnostic string.
[[nodiscard]] std::string redact_secret(std::string text, std::string_view secret);
/// @brief Emit a structured startup diagnostic to stderr (`OBS-BOOT`).
void emit_boot_diagnostic(std::string_view event, std::string_view detail) noexcept;

} // namespace nexigen::observe
