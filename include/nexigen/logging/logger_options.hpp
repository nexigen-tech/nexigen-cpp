// nexigen::logging — unified runtime configuration for the async hot-path
// engine (change rework-logging-hot-path-engine, design D1/D7/D8; spec
// logging/logger-options).
//
// `LoggerOptions` is the settings-facing request consumed by validated logger
// settings factories and `check_capacity`; the engine's shard, producer-slot and message capacities
// remain compile-time template parameters. Construction and validation are
// cold path; all runtime reconfiguration goes through wait-free relaxed-atomic
// setters.
//
// Hot-path impact: zero. `LoggerOptions` is read once at `initialize()`;
// thereafter producers consult the relaxed atomic level/spam config
// published by `set_log_level()` / `set_spam_protection_config()`.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_tuning.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/shard_state.hpp>
#include <nexigen/logging/spam_protection_config.hpp>

namespace nexigen::logging {

namespace detail {
struct LoggingSettingsStaging;
} // namespace detail

/// @brief Shared logger construction policy composed by every async logger config.
///
/// Immutable cold-path value: private storage, read-only accessors, a nested
/// `Builder` and a validated static `from_json` factory.
///
/// @note Spec `logging/logger-options`, requirement
///       "LoggerPolicyConfig is shared across logger configs".
class LoggerPolicyConfig {
public:
    /// @brief Fluent staged construction of an immutable shared logger policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const LoggerPolicyConfig& seed) noexcept;

        Builder& set_initial_level(core::LogLevel value) noexcept;
        Builder& set_worker_poll_interval_us(std::uint32_t value) noexcept;
        Builder& set_spam_protection(SpamProtectionConfig value) noexcept;
        [[nodiscard]] core::Result<LoggerPolicyConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        core::LogLevel initial_level_{core::LogLevel::Info};
        std::uint32_t worker_poll_interval_us_{
            nexigen::runtime::WorkerTuning::default_poll_interval_us};
        SpamProtectionConfig spam_protection_{};

        friend class LoggerPolicyConfig;
    };

    LoggerPolicyConfig() noexcept = default;
    LoggerPolicyConfig(const LoggerPolicyConfig&) = default;
    LoggerPolicyConfig& operator=(const LoggerPolicyConfig&) = default;
    LoggerPolicyConfig(LoggerPolicyConfig&&) noexcept = default;
    LoggerPolicyConfig& operator=(LoggerPolicyConfig&&) noexcept = default;

    /// @brief Parse and validate a shared logger policy document (cold path).
    [[nodiscard]] static core::Result<LoggerPolicyConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Severity threshold applied at initialization.
    [[nodiscard]] core::LogLevel initial_level() const noexcept { return initial_level_; }
    /// @brief Ceiling of the worker's idle sleep, in microseconds.
    [[nodiscard]] std::uint32_t worker_poll_interval_us() const noexcept {
        return worker_poll_interval_us_;
    }
    /// @brief Anti-spam policy published to the producer before the writer starts.
    [[nodiscard]] const SpamProtectionConfig& spam_protection() const noexcept {
        return spam_protection_;
    }

    /// @brief Cold-path diagnostic rendering of every policy field.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `initial_level_` replaced (immutable update helper).
    [[nodiscard]] LoggerPolicyConfig with_initial_level(core::LogLevel value) const noexcept {
        LoggerPolicyConfig out = *this;
        out.initial_level_ = value;
        return out;
    }
    /// @brief Return a copy with `worker_poll_interval_us_` replaced (immutable update helper).
    [[nodiscard]] LoggerPolicyConfig
    with_worker_poll_interval_us(std::uint32_t value) const noexcept {
        LoggerPolicyConfig out = *this;
        out.worker_poll_interval_us_ = value;
        return out;
    }
    /// @brief Return a copy with the anti-spam policy replaced.
    [[nodiscard]] LoggerPolicyConfig
    with_spam_protection(SpamProtectionConfig value) const noexcept {
        LoggerPolicyConfig out = *this;
        out.spam_protection_ = value;
        return out;
    }

private:
    core::LogLevel initial_level_{core::LogLevel::Info};
    std::uint32_t worker_poll_interval_us_{
        nexigen::runtime::WorkerTuning::default_poll_interval_us};
    SpamProtectionConfig spam_protection_{};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the shared logger policy (mandate 9).
[[nodiscard]] inline std::string to_string(const LoggerPolicyConfig& cfg) {
    return cfg.to_string();
}

/// @brief ADL JSON writer for the shared logger policy.
void to_json(nlohmann::json& j, const LoggerPolicyConfig& cfg);

/// @brief Unified runtime configuration for the async logging engine.
///
/// Immutable cold-path settings value: private storage, read-only accessors, a
/// nested `Builder` and a lenient static `from_json` factory matching the
/// historical absent/wrong-typed-field semantics. The engine consults only its
/// own relaxed atomics after initialization.
///
/// @note Spec `logging/logger-options`, requirement
///       "LoggerOptions is the validated settings request".
class LoggerOptions {
public:
    /// @brief Fluent staged construction of immutable logger options.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const LoggerOptions& seed) noexcept;

        Builder& set_initial_log_level(core::LogLevel value) noexcept;
        Builder& set_spsc_ring_buffer_capacity(std::uint32_t value) noexcept;
        Builder& set_message_capacity(std::uint32_t value) noexcept;
        Builder& set_max_producer_threads(std::uint32_t value) noexcept;
        Builder& set_worker_poll_interval_us(std::uint32_t value) noexcept;
        Builder& set_spam_protection(SpamProtectionConfig value) noexcept;
        [[nodiscard]] core::Result<LoggerOptions>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        core::LogLevel initial_log_level_{core::LogLevel::Info};
        std::uint32_t spsc_ring_buffer_capacity_{128U};
        std::uint32_t message_capacity_{128U};
        std::uint32_t max_producer_threads_{32U};
        std::uint32_t worker_poll_interval_us_{1000U};
        SpamProtectionConfig spam_protection_{};

        friend class LoggerOptions;
    };

    LoggerOptions() noexcept = default;
    LoggerOptions(const LoggerOptions&) = default;
    LoggerOptions& operator=(const LoggerOptions&) = default;
    LoggerOptions(LoggerOptions&&) noexcept = default;
    LoggerOptions& operator=(LoggerOptions&&) noexcept = default;

    /// @brief Lenient static JSON factory matching the historical field-wise parse.
    [[nodiscard]] static core::Result<LoggerOptions>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Severity threshold applied at initialization.
    [[nodiscard]] core::LogLevel initial_log_level() const noexcept { return initial_log_level_; }
    /// @brief Requested shard ring capacity; validated against the compile-time capacity.
    [[nodiscard]] std::uint32_t spsc_ring_buffer_capacity() const noexcept {
        return spsc_ring_buffer_capacity_;
    }
    /// @brief Inline argument blob capacity: the maximum serialized bytes per record.
    [[nodiscard]] std::uint32_t message_capacity() const noexcept { return message_capacity_; }
    /// @brief Number of producer shard slots reserved at initialization.
    [[nodiscard]] std::uint32_t max_producer_threads() const noexcept {
        return max_producer_threads_;
    }
    /// @brief Ceiling of the background writer's idle sleep, in microseconds.
    [[nodiscard]] std::uint32_t worker_poll_interval_us() const noexcept {
        return worker_poll_interval_us_;
    }
    /// @brief Anti-spam quotas and suppression policy consumed by the producer hot path.
    [[nodiscard]] const SpamProtectionConfig& spam_protection() const noexcept {
        return spam_protection_;
    }

    /// @brief Cold-path diagnostic rendering of every option field.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `initial_log_level_` replaced (immutable update helper).
    [[nodiscard]] LoggerOptions with_initial_log_level(core::LogLevel value) const noexcept {
        LoggerOptions out = *this;
        out.initial_log_level_ = value;
        return out;
    }
    /// @brief Return a copy with `spsc_ring_buffer_capacity_` replaced (immutable update helper).
    [[nodiscard]] LoggerOptions with_spsc_ring_buffer_capacity(std::uint32_t value) const noexcept {
        LoggerOptions out = *this;
        out.spsc_ring_buffer_capacity_ = value;
        return out;
    }
    /// @brief Return a copy with `message_capacity_` replaced (immutable update helper).
    [[nodiscard]] LoggerOptions with_message_capacity(std::uint32_t value) const noexcept {
        LoggerOptions out = *this;
        out.message_capacity_ = value;
        return out;
    }
    /// @brief Return a copy with `max_producer_threads_` replaced (immutable update helper).
    [[nodiscard]] LoggerOptions with_max_producer_threads(std::uint32_t value) const noexcept {
        LoggerOptions out = *this;
        out.max_producer_threads_ = value;
        return out;
    }
    /// @brief Return a copy with `worker_poll_interval_us_` replaced (immutable update helper).
    [[nodiscard]] LoggerOptions with_worker_poll_interval_us(std::uint32_t value) const noexcept {
        LoggerOptions out = *this;
        out.worker_poll_interval_us_ = value;
        return out;
    }
    /// @brief Return a copy with the anti-spam policy replaced.
    [[nodiscard]] LoggerOptions with_spam_protection(SpamProtectionConfig value) const noexcept {
        LoggerOptions out = *this;
        out.spam_protection_ = value;
        return out;
    }

private:
    core::LogLevel initial_log_level_{core::LogLevel::Info};
    std::uint32_t spsc_ring_buffer_capacity_{128U};
    std::uint32_t message_capacity_{128U};
    std::uint32_t max_producer_threads_{32U};
    std::uint32_t worker_poll_interval_us_{1000U};
    SpamProtectionConfig spam_protection_{};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the engine options (mandate 9).
[[nodiscard]] inline std::string to_string(const LoggerOptions& opts) {
    return opts.to_string();
}

/// @brief ADL JSON writer: serializes every option field.
void to_json(nlohmann::json& j, const LoggerOptions& opts);

} // namespace nexigen::logging
