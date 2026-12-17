/// @file
/// @brief Declaration surface for the COM-free null telemetry policy.
///
/// The policy type, its nested component aliases, hook declarations and
/// diagnostics are available here without including the concrete sinks or
/// settings headers. Consumers that call the hooks include the installed
/// `nexigen/app/detail/policies_impl.hpp` support header.
#pragma once

#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::app::policies {

/// @brief TelemetryCore policy with no observable output.
///
/// Useful for benchmarks, unit tests and shadow runs: the call shape stays
/// identical, but every logger/metric/trace record is discarded.
///
/// @note Declarations only; hook definitions live in
///       `nexigen/app/detail/policies_impl.hpp`.
struct NullPolicy {
    using Logger = logging::NullLogger;          ///< Logger that discards every record.
    using MetricsSink = metrics::NullMetricSink; ///< Sink that discards every batch.
    using TraceSink = tracing::NullTraceSink;    ///< Sink that discards every span.

    /// @brief Construct the no-op logger.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    ///        The settings and identity parameters are intentionally unnamed:
    ///        the null logger ignores both.
    /// @return Success.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_logger(std::optional<Logger>& out, const logging::Settings&,
                                       const TelemetryIdentity&,
                                       const nexigen::runtime::CpuSet& = {}) noexcept;

    /// @brief Construct the no-op metric sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled with the sink.
    ///        The settings and identity parameters are intentionally unnamed:
    ///        the null sink ignores both.
    /// @return Success.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const TelemetryIdentity&) noexcept;

    /// @brief Construct the no-op trace sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled with the sink.
    ///        The settings and identity parameters are intentionally unnamed:
    ///        the null sink ignores both.
    /// @return Success.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const TelemetryIdentity&) noexcept;

    /// @brief Render the stateless policy for cold-path diagnostics.
    /// @return The literal `NullPolicy()`.
    [[nodiscard]] std::string to_string() const { return "NullPolicy()"; }
};

/// @brief Free diagnostic helper mirroring `NullPolicy::to_string`.
[[nodiscard]] inline std::string to_string(const NullPolicy& policy) {
    return policy.to_string();
}

/// @brief Serialize the policy identity for cold-path diagnostics.
///
/// @param j Output JSON object receiving `{"type":"NullPolicy"}`.
/// @param policy Stateless policy; carries no fields.
void to_json(nlohmann::json& j, const NullPolicy&);

/// @brief Stateless policy: JSON input carries no state to restore.
///
/// @param j Input JSON; ignored.
/// @param policy Policy left unchanged.
void from_json(const nlohmann::json&, NullPolicy&) noexcept;

} // namespace nexigen::app::policies

/// @brief `std::formatter` for the null policy.
template <>
struct std::formatter<nexigen::app::policies::NullPolicy> : std::formatter<std::string_view> {
    /// @brief Format the policy through `to_string`.
    ///
    /// @tparam Ctx Format context type.
    /// @param policy Policy to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last emitted character.
    template <class Ctx>
    auto format(const nexigen::app::policies::NullPolicy& policy, Ctx& ctx) const {
        const std::string text = policy.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
