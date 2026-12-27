// nexigen::logging — window throttle parameters (design D9; spec
// logging/file-logger). Immutable public vocabulary consumed by
// ValidatedFileLoggerConfig and Producer::configure_throttle.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::logging {

namespace detail {
struct LoggingSettingsStaging;
} // namespace detail

/// @brief Window throttle parameters shared by the file and iceoryx2 sinks.
///
/// Immutable cold-path policy value: private storage, read-only accessors, a
/// nested `Builder` and a strict static `from_json` factory. A disabled throttle
/// costs no hot-path work; an enabled throttle requires both a non-zero record
/// budget and a non-zero window.
///
/// @note Spec `logging/file-logger`, requirement "Hot-path rate limiting".
class ThrottleConfig {
public:
    /// @brief Fluent staged construction of an immutable throttle policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const ThrottleConfig& seed) noexcept;

        Builder& set_enabled(bool value) noexcept;
        Builder& set_max_records_per_window(std::uint64_t value) noexcept;
        Builder& set_window_ns(std::uint64_t value) noexcept;
        [[nodiscard]] core::Result<ThrottleConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        bool enabled_{false};
        std::uint64_t max_records_per_window_{0};
        std::uint64_t window_ns_{0};

        friend class ThrottleConfig;
    };

    ThrottleConfig() noexcept = default;
    ThrottleConfig(const ThrottleConfig&) = default;
    ThrottleConfig& operator=(const ThrottleConfig&) = default;
    ThrottleConfig(ThrottleConfig&&) noexcept = default;
    ThrottleConfig& operator=(ThrottleConfig&&) noexcept = default;

    /// @brief Parse and validate a throttle policy document (cold path).
    [[nodiscard]] static core::Result<ThrottleConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Turns the window throttle on; a disabled throttle costs no hot-path work.
    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    /// @brief Accepted-record budget for each window; `0` with a non-zero window is invalid.
    [[nodiscard]] std::uint64_t max_records_per_window() const noexcept {
        return max_records_per_window_;
    }
    /// @brief Window length in nanoseconds, measured in the monotonic clock domain.
    [[nodiscard]] std::uint64_t window_ns() const noexcept { return window_ns_; }

    /// @brief Cold-path diagnostic rendering of the full throttle policy.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `enabled_` replaced (immutable update helper).
    [[nodiscard]] ThrottleConfig with_enabled(bool value) const noexcept {
        ThrottleConfig out = *this;
        out.enabled_ = value;
        return out;
    }
    /// @brief Return a copy with `max_records_per_window_` replaced (immutable update helper).
    [[nodiscard]] ThrottleConfig with_max_records_per_window(std::uint64_t value) const noexcept {
        ThrottleConfig out = *this;
        out.max_records_per_window_ = value;
        return out;
    }
    /// @brief Return a copy with `window_ns_` replaced (immutable update helper).
    [[nodiscard]] ThrottleConfig with_window_ns(std::uint64_t value) const noexcept {
        ThrottleConfig out = *this;
        out.window_ns_ = value;
        return out;
    }

private:
    bool enabled_{false};
    std::uint64_t max_records_per_window_{0};
    std::uint64_t window_ns_{0};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the throttle policy (mandate 9).
[[nodiscard]] inline std::string to_string(const ThrottleConfig& cfg) {
    return cfg.to_string();
}

/// @brief ADL JSON writer for the throttle policy.
void to_json(nlohmann::json& j, const ThrottleConfig& cfg);

} // namespace nexigen::logging
