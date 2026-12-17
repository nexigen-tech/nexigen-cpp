/// @file
/// @brief Declaration surface for the COM-free console telemetry policy.
///
/// The policy type, its nested component aliases, hook declarations and
/// diagnostics are available here without including the concrete logger,
/// metric sink, trace sink or settings headers. Consumers that call the hooks
/// include the installed `nexigen/app/detail/policies_impl.hpp` support header.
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

/// @brief TelemetryCore policy that writes all telemetry to the console.
///
/// Logs go to fd 1/2 by severity, metric batches and spans to their console
/// sinks. Suitable for examples, smoke runs and interactive debugging.
///
/// @note Declarations only; hook definitions live in
///       `nexigen/app/detail/policies_impl.hpp`.
struct ConsolePolicy {
    using Logger =
        logging::ConsoleLogger<128, 128, 32, metrics::Meter>; ///< Severity-routed console logger.
    using MetricsSink = metrics::ConsoleMetricSink;           ///< Console metric-batch sink.
    using TraceSink = tracing::ConsoleTraceSink;              ///< Console span sink.

    /// @brief Construct and initialize the console logger.
    ///
    /// Delegates to `Logger::initialize(settings)`, which runs the compile-time
    /// capacity check before mapping the settings and starting the writer.
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Logging settings applied through the uniform settings
    ///        overload. The identity parameter is intentionally unnamed: console
    ///        frames carry no run identity.
    /// @param background_cpus Application background pool applied to the writer.
    /// @return Success, or `InvalidArgument` for excess capacities/configuration
    ///         before the worker starts, otherwise the initialization failure.
    ///
    /// @note Spec `app/policies`, requirement "Logger policies check compile-time
    ///       capacities".
    static core::Status
    emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                   const TelemetryIdentity& identity,
                   const nexigen::runtime::CpuSet& background_cpus = {}) noexcept;

    /// @brief Construct the stateless console metric sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled with the sink.
    ///        The metrics-settings and identity parameters are intentionally
    ///        unnamed: the console sink has no configurable path or identity.
    /// @return Success.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const TelemetryIdentity& identity) noexcept;

    /// @brief Construct the stateless console trace sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled with the sink.
    ///        The tracing-settings and identity parameters are intentionally
    ///        unnamed: the console sink has no configurable path or identity.
    /// @return Success.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const TelemetryIdentity& identity) noexcept;

    /// @brief Render the stateless policy for cold-path diagnostics.
    /// @return The literal `ConsolePolicy()`.
    [[nodiscard]] std::string to_string() const { return "ConsolePolicy()"; }
};

/// @brief Free diagnostic helper mirroring `ConsolePolicy::to_string`.
[[nodiscard]] inline std::string to_string(const ConsolePolicy& policy) {
    return policy.to_string();
}

/// @brief Serialize the policy identity for cold-path diagnostics.
///
/// @param j Output JSON object receiving `{"type":"ConsolePolicy"}`.
/// @param policy Stateless policy; carries no fields.
void to_json(nlohmann::json& j, const ConsolePolicy&);

/// @brief Stateless policy: JSON input carries no state to restore.
///
/// @param j Input JSON; ignored.
/// @param policy Policy left unchanged.
void from_json(const nlohmann::json&, ConsolePolicy&) noexcept;

} // namespace nexigen::app::policies

/// @brief `std::formatter` for the console policy.
template <>
struct std::formatter<nexigen::app::policies::ConsolePolicy> : std::formatter<std::string_view> {
    /// @brief Format the policy through `to_string`.
    ///
    /// @tparam Ctx Format context type.
    /// @param policy Policy to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last emitted character.
    template <class Ctx>
    auto format(const nexigen::app::policies::ConsolePolicy& policy, Ctx& ctx) const {
        const std::string text = policy.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
