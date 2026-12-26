// nexigen::tracing — TracerProviderConfig (change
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

/// @brief Configuration of `TracerProvider`.
///
/// A plain value type consumed once when a provider is constructed: the
/// background consumer's app-level CPU pool (affinity only), the effective
/// tracer pool limit, the optional span-rate budget (two zeros = unlimited),
/// and the idle-poll ceiling. Full serialization trio: member and free
/// `to_string`, non-throwing JSON round-trip, and `std::formatter`.
///
/// @note Spec `tracing/tracer-provider`, requirements "CPU-pinned background
///       consumer", "Dynamic runtime control", and "Provider serialization
///       surfaces".
struct TracerProviderConfig {
    /// Application background core pool; empty inherits the app placement.
    nexigen::runtime::CpuSet background_cpus{};
    std::uint32_t max_tracers{16};         ///< effective pool limit (≤ 64).
    std::uint64_t max_spans_per_window{0}; ///< 0 = no rate limiting.
    std::uint64_t window_ns{0};            ///< 0 = no rate limiting.
    /// Ceiling of the consumer's idle sleep (backoff grows up to it); clamped
    /// to [50, 100000] us. Larger = fewer wake-ups on a shared pinned core,
    /// but the shard rings must absorb bursts for that long.
    std::uint32_t worker_poll_interval_us{nexigen::runtime::WorkerTuning::default_poll_interval_us};

    /// @brief Validate the fields before a provider consumes them.
    ///
    /// Rejects `max_tracers` outside `[1, max_tracers_limit]`, a half-zero
    /// rate-budget pair (both zero means unlimited), a poll interval outside
    /// `[WorkerTuning::min_poll_interval_us, WorkerTuning::max_poll_interval_us]`
    /// and an invalid CPU placement.
    ///
    /// @return Success when every field is in range, otherwise
    ///         `core::ErrorCode::InvalidArgument`.
    /// @note Spec `tracing/config-api`, requirement "Tracing invariants are
    ///       centralized without behavior drift".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text naming the background CPU set, tracer limit, rate budget,
    ///         and poll interval.
    /// @note Spec `tracing/tracer-provider`, requirement "Provider serialization
    ///       surfaces"; project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic helper mirroring
///        `TracerProviderConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Project mandate 9 (`to_string`); cold path only.
[[nodiscard]] std::string to_string(const TracerProviderConfig& config);

/// @brief Immutable validated tracer-provider configuration.
///
/// Constructible only through `make_validated_tracer_provider_config()`; the
/// raw `TracerProviderConfig` remains an untrusted construction DTO. Every
/// field is stored privately and exposed through read-only accessors; the
/// provider initialized from this value uses the accessors without re-running
/// config invariants.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedTracerProviderConfig {
public:
    ValidatedTracerProviderConfig(const ValidatedTracerProviderConfig&) = default;
    ValidatedTracerProviderConfig& operator=(const ValidatedTracerProviderConfig&) = default;
    ValidatedTracerProviderConfig(ValidatedTracerProviderConfig&&) noexcept = default;
    ValidatedTracerProviderConfig& operator=(ValidatedTracerProviderConfig&&) noexcept = default;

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
    ///         `TracerProviderConfig::to_string()`.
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

    friend core::Result<ValidatedTracerProviderConfig>
    make_validated_tracer_provider_config(const TracerProviderConfig&, std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTracerProviderConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTracerProviderConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw provider config into an immutable value.
///
/// Applies the shared provider pool/rate/poll/placement rules in their
/// canonical order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving `"max_tracers"`,
///        `"max_spans_per_window"`, `"window_ns"`, `"worker_poll_interval_us"`
///        or `"background_cpus"` on failure.
/// @return The immutable validated config, or `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedTracerProviderConfig>
make_validated_tracer_provider_config(const TracerProviderConfig& config,
                                      std::string_view* failure_field = nullptr) noexcept;

/// @brief Serialize the configuration as JSON (cold path).
///
/// @param j Destination JSON value, overwritten with every configuration field.
/// @param config Configuration to serialize.
/// @note Spec `tracing/tracer-provider`, requirement "Provider serialization
///       surfaces"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const TracerProviderConfig& config);

/// @brief Parse the configuration from JSON without throwing.
///
/// Uses the safe accessor pattern: missing or wrongly typed fields keep their
/// prior value, and a malformed document leaves the parsed values unchanged
/// under `JSON_NOEXCEPTION=1`.
///
/// @param j JSON object to read.
/// @param out Destination configuration, updated field by field.
/// @note Spec `tracing/record-format`, requirement "TracerProviderConfig
///       deserialization uses safe nlohmann accessors"; project mandate 10.
void from_json(const nlohmann::json& j, TracerProviderConfig& out) noexcept;

} // namespace nexigen::tracing

/// @brief `std::formatter` for `TracerProviderConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::TracerProviderConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::TracerProviderConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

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
