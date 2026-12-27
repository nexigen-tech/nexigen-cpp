// nexigen::logging — module-private best-effort staging for the settings
// loader (ADR 0121). Never installed or included from a public header.
#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <nexigen/core/settings_diagnostic.hpp>
#include <nexigen/core/settings_source.hpp>
#include <nexigen/logging/iceoryx2_sink_settings.hpp>
#include <nexigen/logging/settings.hpp>

namespace nexigen::logging::detail {

/// @brief Mutable best-effort staging buffer committed to an immutable `Settings`.
///
/// Friend of the logging policy/snapshot types so best-effort loaders preserve
/// partial values and diagnostics without exposing public mutable fields.
struct LoggingSettingsStaging {
    LoggerOptions options_{};
    Sinks sinks_{};
    bool loaded{false};
    bool ring_capacity_set_{false};
    bool max_threads_set_{false};
    bool message_capacity_set_{false};
    bool max_file_size_set_{false};
    std::vector<core::SettingsDiagnostic> diagnostics{};

    [[nodiscard]] core::LogLevel initial_log_level() const noexcept {
        return options_.initial_log_level_;
    }
    [[nodiscard]] std::uint32_t spsc_ring_buffer_capacity() const noexcept {
        return options_.spsc_ring_buffer_capacity_;
    }
    [[nodiscard]] std::uint32_t message_capacity() const noexcept {
        return options_.message_capacity_;
    }
    [[nodiscard]] std::uint32_t max_producer_threads() const noexcept {
        return options_.max_producer_threads_;
    }
    [[nodiscard]] std::uint32_t worker_poll_interval_us() const noexcept {
        return options_.worker_poll_interval_us_;
    }
    void set_initial_log_level(core::LogLevel value) noexcept {
        options_.initial_log_level_ = value;
    }
    void set_spsc_ring_buffer_capacity(std::uint32_t value) noexcept {
        options_.spsc_ring_buffer_capacity_ = value;
    }
    void set_message_capacity(std::uint32_t value) noexcept { options_.message_capacity_ = value; }
    void set_max_producer_threads(std::uint32_t value) noexcept {
        options_.max_producer_threads_ = value;
    }
    void set_worker_poll_interval_us(std::uint32_t value) noexcept {
        options_.worker_poll_interval_us_ = value;
    }
    void set_spam_protection(SpamProtectionConfig value) noexcept {
        options_.spam_protection_ = std::move(value);
    }
    [[nodiscard]] core::LogLevel bypass_min_level() const noexcept {
        return options_.spam_protection_.bypass_min_level_;
    }
    void set_bypass_min_level(core::LogLevel value) noexcept {
        options_.spam_protection_.bypass_min_level_ = value;
    }
    [[nodiscard]] bool ring_capacity_set() const noexcept { return ring_capacity_set_; }
    void set_ring_capacity_set(bool value) noexcept { ring_capacity_set_ = value; }
    [[nodiscard]] bool max_threads_set() const noexcept { return max_threads_set_; }
    void set_max_threads_set(bool value) noexcept { max_threads_set_ = value; }
    [[nodiscard]] bool message_capacity_set() const noexcept { return message_capacity_set_; }
    void set_message_capacity_set(bool value) noexcept { message_capacity_set_ = value; }
    [[nodiscard]] bool max_file_size_set() const noexcept { return max_file_size_set_; }
    void set_max_file_size_set(bool value) noexcept { max_file_size_set_ = value; }

    [[nodiscard]] Iceoryx2SinkSettings& iceoryx2() noexcept { return sinks_.iceoryx2_; }
    void set_iceoryx2_throttle_enabled(bool value) noexcept {
        sinks_.iceoryx2_.throttle.enabled_ = value;
    }
    void set_iceoryx2_throttle_max_records_per_window(std::uint64_t value) noexcept {
        sinks_.iceoryx2_.throttle.max_records_per_window_ = value;
    }
    void set_iceoryx2_throttle_window_ns(std::uint64_t value) noexcept {
        sinks_.iceoryx2_.throttle.window_ns_ = value;
    }
    [[nodiscard]] std::optional<FileSinkSettings>& file() noexcept { return sinks_.file_; }
    [[nodiscard]] const std::optional<FileSinkSettings>& file() const noexcept {
        return sinks_.file_;
    }
    void set_options(LoggerOptions value) noexcept { options_ = std::move(value); }

    [[nodiscard]] Settings commit() const {
        Settings out;
        out.options_ = options_;
        out.sinks_ = sinks_;
        out.loaded_ = loaded;
        out.ring_capacity_set_ = ring_capacity_set_;
        out.max_threads_set_ = max_threads_set_;
        out.message_capacity_set_ = message_capacity_set_;
        out.max_file_size_set_ = max_file_size_set_;
        out.diagnostics_ = diagnostics;
        return out;
    }
};

} // namespace nexigen::logging::detail
