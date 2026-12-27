// nexigen::tracing — ValidatedTracerProviderConfig (change
// refactor-hub-model-config-headers; extracted verbatim from
// tracer_provider.hpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_tuning.hpp>

namespace nexigen::tracing {

/// @brief Maximum accepted `max_tracers` value: the provider's compile-time
///        tracer-pool capacity.
///
/// The settings loader validates `max_tracers` against this single bound
/// (`[1, max_tracers_limit]`), and `TracerProvider` sizes its pool storage from
/// it, so the configured limit can never exceed the physical pool.
///
/// @note Spec `tracing/tracing-settings`, requirement "Invalid input degrades
///       to best effort"; spec `tracing/tracer-provider`, requirement "Provider
///       and tracer factory hierarchy".
inline constexpr std::size_t max_tracers_limit = 64;

/// @brief Immutable validated tracer-provider configuration.
///
/// Constructible through the nested `Builder`, validated `from_json` or the
/// `make_validated_tracer_provider_config()` settings factory (the former raw
/// `TracerProviderConfig` DTO is removed, ADR 0120). Every field is stored
/// privately and exposed through read-only accessors; the provider initialized
/// from this value uses the accessors without re-running config invariants.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedTracerProviderConfig {
public:
    /// @brief Fluent staged construction of an immutable provider configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_background_cpus(nexigen::runtime::CpuSet value) noexcept;
        Builder& set_max_tracers(std::uint32_t value) noexcept;
        Builder& set_max_spans_per_window(std::uint64_t value) noexcept;
        Builder& set_window_ns(std::uint64_t value) noexcept;
        Builder& set_worker_poll_interval_us(std::uint32_t value) noexcept;
        [[nodiscard]] core::Result<ValidatedTracerProviderConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        nexigen::runtime::CpuSet background_cpus_{};
        std::uint32_t max_tracers_{16};
        std::uint64_t max_spans_per_window_{0};
        std::uint64_t window_ns_{0};
        std::uint32_t worker_poll_interval_us_{
            nexigen::runtime::WorkerTuning::default_poll_interval_us};

        friend class ValidatedTracerProviderConfig;
    };

    ValidatedTracerProviderConfig(const ValidatedTracerProviderConfig&) = default;
    ValidatedTracerProviderConfig& operator=(const ValidatedTracerProviderConfig&) = default;
    ValidatedTracerProviderConfig(ValidatedTracerProviderConfig&&) noexcept = default;
    ValidatedTracerProviderConfig& operator=(ValidatedTracerProviderConfig&&) noexcept = default;

    /// @brief Parse and validate a provider configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedTracerProviderConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated background CPU set.
    [[nodiscard]] const nexigen::runtime::CpuSet& background_cpus() const noexcept {
        return background_cpus_;
    }
    /// @brief Validated effective tracer pool limit.
    [[nodiscard]] std::uint32_t max_tracers() const noexcept { return max_tracers_; }
    /// @brief Validated spans accepted per rate window (`0` = unlimited).
    [[nodiscard]] std::uint64_t max_spans_per_window() const noexcept {
        return max_spans_per_window_;
    }
    /// @brief Validated rate window length in nanoseconds (`0` = unlimited).
    [[nodiscard]] std::uint64_t window_ns() const noexcept { return window_ns_; }
    /// @brief Validated idle poll-interval ceiling in microseconds.
    [[nodiscard]] std::uint32_t worker_poll_interval_us() const noexcept {
        return worker_poll_interval_us_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         the historical provider config.
    /// @note Project mandate 9; the body lives in `record_format.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedTracerProviderConfig() noexcept = default;

    nexigen::runtime::CpuSet background_cpus_{};
    std::uint32_t max_tracers_{16};
    std::uint64_t max_spans_per_window_{0};
    std::uint64_t window_ns_{0};
    std::uint32_t worker_poll_interval_us_{
        nexigen::runtime::WorkerTuning::default_poll_interval_us};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTracerProviderConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTracerProviderConfig& config) {
    return config.to_string();
}

/// @brief Serialize the validated configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedTracerProviderConfig& config);

} // namespace nexigen::tracing

/// @brief `std::formatter` for `ValidatedTracerProviderConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::ValidatedTracerProviderConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::ValidatedTracerProviderConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
