/// @file
/// @brief Declaration surface for the COM-gated Iceoryx2 telemetry policy.
///
/// The policy type, its nested component aliases, hook declarations and
/// diagnostics are available here without including the concrete Iceoryx2
/// logger/sinks, settings trees or the JSON parser. Consumers that call the
/// hooks or serialize the policy include the installed
/// `nexigen/app/detail/iceoryx2_policy_impl.hpp` support header.
#pragma once

// This header requires a COM-enabled build: link nexigen::com,
// nexigen::logging_com, nexigen::metrics_com and nexigen::tracing_com.

#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/app/telemetry_identity.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::app::policies {

/// @brief Process-wide node borrowed by the metric and trace sinks.
///
/// `Iceoryx2Logger` owns its own node; the metric and trace sinks take a
/// borrowed node, so the policy keeps one shared node alive for the process.
/// The node is created lazily on the first call and is intentionally never
/// destroyed before process exit: sinks and providers may outlive `main`'s
/// stack objects only up to the `TelemetryCore` destructor, which is earlier.
/// Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
///
/// @return The shared node, or `nullptr` when node creation failed.
[[nodiscard]] com::Node* iceoryx2_shared_node() noexcept;

/// @brief Default node provider: the process-wide shared iceoryx2 node.
///
/// The policy template accepts any provider with a static `get()` returning a
/// borrowed `com::Node*`. The default keeps the production singleton; tests can
/// inject a failing provider to exercise the `SystemError` path.
struct SharedNodeProvider {
    /// @brief Borrow the process-wide shared node.
    /// @return The shared node, or `nullptr` when node creation failed.
    /// @note Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
    [[nodiscard]] static com::Node* get() noexcept;
};

/// @brief TelemetryCore policy that publishes all telemetry to iceoryx2.
///
/// Logs become `LogFrame`s on the configured log service (default
/// `Nexigen/Log/nexigen`, or `Nexigen/<run_id>/Log` under `NEXIGEN_RUN_ID`);
/// metric batches and spans become `MetricFrame`/`SpanFrame`s on the
/// corresponding configured or run-scoped services. The four template
/// characters are the application tag copied into every frame, so a daemon can
/// attribute a record to one executable. Nested `sinks.iceoryx2` settings
/// supply service names, throttle, and buffer depths while `TelemetryIdentity`
/// supplies the runtime application id.
///
/// @tparam A First tag character.
/// @tparam B Second tag character.
/// @tparam C Third tag character.
/// @tparam D Fourth tag character.
/// @tparam NodeProvider Node source with a static `get()`; defaults to the
///         process-wide shared node. A failing provider drives the
///         `SystemError` path in tests.
/// @note Requires `NEXIGEN_ENABLE_COM=ON` and the `*_com` link targets.
/// @note Declarations only; hook and JSON definitions live in
///       `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
template <char A = 'I', char B = 'C', char C = 'E', char D = 'X',
          class NodeProvider = SharedNodeProvider>
struct Iceoryx2Policy {
    using Logger =
        logging::Iceoryx2Logger<128, 128, 32, metrics::Meter>; ///< ICEORYX2 log-frame logger.
    using MetricsSink = metrics::Iceoryx2MetricSink;           ///< ICEORYX2 metric-frame sink.
    using TraceSink = tracing::Iceoryx2TraceSink;              ///< ICEORYX2 span-frame sink.

    /// @brief Four-character fallback tag plus NUL.
    static constexpr char k_tag[5] = {A, B, C, D, '\0'};
    static_assert(core::AppId::literal_is_valid(k_tag),
                  "Iceoryx2Policy tag must be 1..4 permitted AppId characters");

    /// @brief Fallback identifier rendered from the compile-time tag.
    /// @return The four tag characters as a string.
    [[nodiscard]] static std::string app_id() { return std::string(k_tag, 4U); }

    /// @brief Effective identifier: runtime value when set, tag otherwise.
    ///
    /// @param identity Identity supplied by `TelemetryCore`.
    /// @return The runtime id, or the compile-time tag when no id was set.
    [[nodiscard]] static core::AppId effective_id(const TelemetryIdentity& identity) noexcept {
        return identity.app_id.empty() ? core::AppId::from_literal(k_tag) : identity.app_id;
    }

    /// @brief Construct and initialize the ICEORYX2 log-frame logger.
    ///
    /// Runs the compile-time capacity check before touching the node, then maps
    /// the common settings through the validated logger settings factory/builder
    /// while preserving the policy's application id. Defined in
    /// `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Logging settings supplying level, worker and poll cadence.
    /// @param identity Run identity whose `app_id` is written into every frame.
    /// @param background_cpus Application background pool applied to the writer.
    /// @return `InvalidArgument` for excess capacities or a mapping failure
    ///         before any node is created, otherwise Success or the logger
    ///         initialization failure.
    ///
    /// @note Spec `app/policies`, requirement "Logger policies check compile-time
    ///       capacities".
    static core::Status
    emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                   const TelemetryIdentity& identity,
                   const nexigen::runtime::CpuSet& background_cpus = {}) noexcept;

    /// @brief Construct and start the ICEORYX2 metric-frame sink.
    ///
    /// Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
    ///
    /// @param settings Metrics settings supplying `sinks.iceoryx2` service name
    ///        and subscriber buffer depth.
    /// @param identity Run identity whose `app_id` is written into every frame.
    /// @return Success, `SystemError` when the node provider fails, or the sink
    ///         startup failure.
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings&,
                                             const TelemetryIdentity& identity) noexcept;

    /// @brief Construct the ICEORYX2 span-frame sink.
    ///
    /// Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Tracing settings supplying `sinks.iceoryx2` service name
    ///        and subscriber buffer depth.
    /// @param identity Run identity whose `app_id` is written into every frame.
    /// @return Success, or `SystemError` when the node provider fails.
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out, const tracing::Settings&,
                                           const TelemetryIdentity& identity) noexcept;

    /// @brief Render the policy and its application tag for diagnostics.
    /// @return Text of the form `Iceoryx2Policy(app_id=WAIT)`.
    [[nodiscard]] std::string to_string() const {
        return "Iceoryx2Policy(app_id=" + std::string(k_tag, 4U) + ")";
    }
};

/// @brief Free diagnostic helper mirroring `Iceoryx2Policy::to_string`.
///
/// @tparam A First tag character.
/// @tparam B Second tag character.
/// @tparam C Third tag character.
/// @tparam D Fourth tag character.
/// @tparam NodeProvider Node source with a static `get()`.
/// @param policy Policy to render.
/// @return The same text as `policy.to_string()`.
template <char A, char B, char C, char D, class NodeProvider>
[[nodiscard]] inline std::string to_string(const Iceoryx2Policy<A, B, C, D, NodeProvider>& policy) {
    return policy.to_string();
}

/// @brief Serialize the policy identity and application tag.
///
/// Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
///
/// @tparam A First tag character.
/// @tparam B Second tag character.
/// @tparam C Third tag character.
/// @tparam D Fourth tag character.
/// @tparam NodeProvider Node source with a static `get()`.
/// @param j Output JSON object receiving the type and four-character app id.
/// @param policy Stateless policy; the tag comes from the type.
template <char A, char B, char C, char D, class NodeProvider>
void to_json(nlohmann::json& j, const Iceoryx2Policy<A, B, C, D, NodeProvider>&);

/// @brief Stateless policy: JSON input carries no state to restore.
///
/// Defined in `nexigen/app/detail/iceoryx2_policy_impl.hpp`.
///
/// @tparam A First tag character.
/// @tparam B Second tag character.
/// @tparam C Third tag character.
/// @tparam D Fourth tag character.
/// @tparam NodeProvider Node source with a static `get()`.
/// @param j Input JSON; ignored.
/// @param policy Policy left unchanged.
template <char A, char B, char C, char D, class NodeProvider>
void from_json(const nlohmann::json&, Iceoryx2Policy<A, B, C, D, NodeProvider>&) noexcept;

} // namespace nexigen::app::policies

/// @brief `std::formatter` for the iceoryx2 policy.
template <char A, char B, char C, char D, class NodeProvider>
struct std::formatter<nexigen::app::policies::Iceoryx2Policy<A, B, C, D, NodeProvider>>
    : std::formatter<std::string_view> {
    /// @brief Format the policy through `to_string`.
    ///
    /// @tparam Ctx Format context type.
    /// @param policy Policy to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last emitted character.
    template <class Ctx>
    auto format(const nexigen::app::policies::Iceoryx2Policy<A, B, C, D, NodeProvider>& policy,
                Ctx& ctx) const {
        const std::string text = policy.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
