// nexigen::logging — anti-spam quotas and suppression policy (spec
// logging/logger-options "SpamProtectionConfig defines anti-spam quotas").
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::logging {

namespace detail {
struct LoggingSettingsStaging;
} // namespace detail

/// @brief Anti-spam quotas and suppression policy nested inside `LoggerOptions`.
///
/// Immutable cold-path value: private storage, read-only accessors, a nested
/// `Builder` and a strict static `from_json` factory. Repeat suppression is
/// opt-in; quotas are published once at initialization. The value is copyable
/// and movable; no public field or setter exists.
///
/// @note Spec `logging/logger-options`, requirement
///       "SpamProtectionConfig defines anti-spam quotas".
/// @note Spec `logging/spam-protection`, requirement "Dynamic quota updates are race-free".
class SpamProtectionConfig {
public:
    /// @brief Fluent staged construction of an immutable anti-spam policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const SpamProtectionConfig& seed) noexcept;

        Builder& set_enable_repeat_suppression(bool value) noexcept;
        Builder& set_repeat_suppression_window_ms(std::uint32_t value) noexcept;
        Builder& set_max_messages_per_sec_per_shard(std::uint32_t value) noexcept;
        Builder& set_bypass_min_level(core::LogLevel value) noexcept;
        [[nodiscard]] core::Result<SpamProtectionConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        bool enable_repeat_suppression_{false};
        std::uint32_t repeat_suppression_window_ms_{1000};
        std::uint32_t max_messages_per_sec_per_shard_{100000};
        core::LogLevel bypass_min_level_{core::LogLevel::Fatal};

        friend class SpamProtectionConfig;
    };

    SpamProtectionConfig() noexcept = default;
    SpamProtectionConfig(const SpamProtectionConfig&) = default;
    SpamProtectionConfig& operator=(const SpamProtectionConfig&) = default;
    SpamProtectionConfig(SpamProtectionConfig&&) noexcept = default;
    SpamProtectionConfig& operator=(SpamProtectionConfig&&) noexcept = default;

    /// @brief Parse and validate an anti-spam policy document (cold path).
    ///
    /// Unknown keys are ignored and absent fields take documented defaults.
    /// A non-object document or a malformed known field fails atomically.
    [[nodiscard]] static core::Result<SpamProtectionConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Enables Level 1 repeat suppression (collapsing identical consecutive messages).
    [[nodiscard]] bool enable_repeat_suppression() const noexcept {
        return enable_repeat_suppression_;
    }
    /// @brief Repeat-suppression collapse window in milliseconds.
    [[nodiscard]] std::uint32_t repeat_suppression_window_ms() const noexcept {
        return repeat_suppression_window_ms_;
    }
    /// @brief Level 2 quota of messages per second per producer shard; `0` = no limit.
    [[nodiscard]] std::uint32_t max_messages_per_sec_per_shard() const noexcept {
        return max_messages_per_sec_per_shard_;
    }
    /// @brief Always-pass floor: records at or above this level skip the quota check.
    [[nodiscard]] core::LogLevel bypass_min_level() const noexcept { return bypass_min_level_; }

    /// @brief Cold-path diagnostic rendering of every anti-spam field.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `enable_repeat_suppression_` replaced (immutable update helper).
    [[nodiscard]] SpamProtectionConfig with_enable_repeat_suppression(bool value) const noexcept {
        SpamProtectionConfig out = *this;
        out.enable_repeat_suppression_ = value;
        return out;
    }
    /// @brief Return a copy with `repeat_suppression_window_ms_` replaced (immutable update
    /// helper).
    [[nodiscard]] SpamProtectionConfig
    with_repeat_suppression_window_ms(std::uint32_t value) const noexcept {
        SpamProtectionConfig out = *this;
        out.repeat_suppression_window_ms_ = value;
        return out;
    }
    /// @brief Return a copy with `max_messages_per_sec_per_shard_` replaced (immutable update
    /// helper).
    [[nodiscard]] SpamProtectionConfig
    with_max_messages_per_sec_per_shard(std::uint32_t value) const noexcept {
        SpamProtectionConfig out = *this;
        out.max_messages_per_sec_per_shard_ = value;
        return out;
    }
    /// @brief Return a copy with `bypass_min_level_` replaced (immutable update helper).
    [[nodiscard]] SpamProtectionConfig with_bypass_min_level(core::LogLevel value) const noexcept {
        SpamProtectionConfig out = *this;
        out.bypass_min_level_ = value;
        return out;
    }

private:
    bool enable_repeat_suppression_{false};
    std::uint32_t repeat_suppression_window_ms_{1000};
    std::uint32_t max_messages_per_sec_per_shard_{100000};
    core::LogLevel bypass_min_level_{core::LogLevel::Fatal};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the anti-spam policy (mandate 9).
[[nodiscard]] inline std::string to_string(const SpamProtectionConfig& cfg) {
    return cfg.to_string();
}

/// @brief ADL JSON writer: serializes every anti-spam field by name.
void to_json(nlohmann::json& j, const SpamProtectionConfig& cfg);

} // namespace nexigen::logging
