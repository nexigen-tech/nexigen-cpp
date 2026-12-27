// nexigen::com — configuration for the raw-frame telemetry spool.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::com {

/// @brief Default maximum spool file budget (16 MiB).
inline constexpr std::uint64_t kDefaultTelemetrySpoolMaxBytes = 16ULL * 1024ULL * 1024ULL;

/// @brief Immutable validated spool configuration.
///
/// Constructible through the nested `Builder` or validated `from_json` (the
/// former raw `TelemetrySpoolConfig` DTO is removed, ADR 0120). Every field is
/// stored privately and exposed through read-only accessors;
/// `TelemetrySpool::open` consumes this value without re-running config
/// invariants.
///
/// @note Spec `com/spool-config-api`, requirement "ValidatedTelemetrySpoolConfig is
///       an immutable validated value".
class ValidatedTelemetrySpoolConfig {
public:
    /// @brief Fluent staged construction of an immutable spool configuration.
    class Builder {
    public:
        Builder() = default;

        /// @brief Set the spool file path.
        Builder& set_path(std::string value) noexcept;
        /// @brief Set the maximum spool byte budget.
        Builder& set_max_bytes(std::uint64_t value) noexcept;
        /// @brief Set the background-writer thread specification.
        Builder& set_worker_thread(nexigen::runtime::ThreadSpec value) noexcept;
        /// @brief Validate the staged values and produce the immutable config.
        [[nodiscard]] core::Result<ValidatedTelemetrySpoolConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string path_{};
        std::uint64_t max_bytes_{kDefaultTelemetrySpoolMaxBytes};
        nexigen::runtime::ThreadSpec worker_thread_{};

        friend class ValidatedTelemetrySpoolConfig;
    };

    ValidatedTelemetrySpoolConfig(const ValidatedTelemetrySpoolConfig&) = default;
    ValidatedTelemetrySpoolConfig& operator=(const ValidatedTelemetrySpoolConfig&) = default;
    ValidatedTelemetrySpoolConfig(ValidatedTelemetrySpoolConfig&&) noexcept = default;
    ValidatedTelemetrySpoolConfig& operator=(ValidatedTelemetrySpoolConfig&&) noexcept = default;

    /// @brief Parse and validate a spool configuration from JSON (cold path).
    ///
    /// The JSON dialect and structural partial-profile validation are unchanged;
    /// missing or malformed fields produce an atomic `InvalidArgument` failure.
    [[nodiscard]] static core::Result<ValidatedTelemetrySpoolConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated spool file path.
    [[nodiscard]] std::string_view path() const noexcept { return path_; }
    /// @brief Validated maximum file budget in bytes.
    [[nodiscard]] std::uint64_t max_bytes() const noexcept { return max_bytes_; }
    /// @brief Validated background-writer thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept {
        return worker_thread_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    /// @return The same field order and spelling as
    ///         the historical spool config.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedTelemetrySpoolConfig() noexcept = default;

    std::string path_{};
    std::uint64_t max_bytes_{kDefaultTelemetrySpoolMaxBytes};
    nexigen::runtime::ThreadSpec worker_thread_{};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTelemetrySpoolConfig::to_string()`.
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTelemetrySpoolConfig& config) {
    return config.to_string();
}

/// @brief Write the validated spool configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedTelemetrySpoolConfig& config);

} // namespace nexigen::com

/// @brief `std::formatter` for `ValidatedTelemetrySpoolConfig`.
template <>
struct std::formatter<nexigen::com::ValidatedTelemetrySpoolConfig>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::ValidatedTelemetrySpoolConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
