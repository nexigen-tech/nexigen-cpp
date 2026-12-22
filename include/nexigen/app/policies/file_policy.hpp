/// @file
/// @brief Declaration surface for the COM-free JSONL file telemetry policy.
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

/// @brief TelemetryCore policy that writes all telemetry to JSONL files.
///
/// The logger reads `logging.sinks.file` (`log_root_directory` and
/// `max_file_size_bytes`); metric and trace sinks use the `sinks.file`
/// configurations from their settings, with `app_name` stamped on every
/// record. The application name comes from the infrastructure, not from the
/// logging JSON. A missing file sink is rejected with `InvalidArgument`.
///
/// @note Declarations only; hook definitions live in
///       `nexigen/app/detail/policies_impl.hpp`.
struct FilePolicy {
    using Logger =
        logging::FileLogger<128, 128, 32, metrics::Meter>; ///< Rotating JSONL file logger.
    using MetricsSink = metrics::JsonFileMetricSink;       ///< JSONL metric-batch sink.
    using TraceSink = tracing::JsonFileTraceSink;          ///< JSONL span sink.

    /// @brief Construct and initialize the rotating file logger.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Logging settings, including the log root directory.
    /// @param identity Run identity supplying `app_name` for every record.
    /// @param background_cpus Application background pool applied to the writer.
    /// @return Success, or a capacity/configuration/initialization failure.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status
    emplace_logger(std::optional<Logger>& out, const logging::Settings& settings,
                   const TelemetryIdentity& identity,
                   const nexigen::runtime::CpuSet& background_cpus = {}) noexcept;

    /// @brief Construct the JSONL metric sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Metrics settings whose `sink.path` must be non-empty.
    /// @param identity Run identity supplying `app_name` for every record.
    /// @return Success, or `InvalidArgument` when the sink path is empty.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_metrics_sink(std::optional<MetricsSink>& out,
                                             const metrics::Settings& settings,
                                             const TelemetryIdentity& identity) noexcept;

    /// @brief Construct the JSONL trace sink.
    ///
    /// Defined in `nexigen/app/detail/policies_impl.hpp`.
    ///
    /// @param out Optional storage filled on success.
    /// @param settings Tracing settings whose `sink.path` must be non-empty.
    /// @param identity Run identity supplying `app_name` for every record.
    /// @return Success, or `InvalidArgument` when the sink path is empty.
    ///
    /// @note Spec `app/policies`, requirement "Stateless infrastructure policy".
    static core::Status emplace_trace_sink(std::optional<TraceSink>& out,
                                           const tracing::Settings& settings,
                                           const TelemetryIdentity& identity) noexcept;

    /// @brief Render the stateless policy for cold-path diagnostics.
    /// @return The literal `FilePolicy()`.
    [[nodiscard]] std::string to_string() const { return "FilePolicy()"; }
};

/// @brief Free diagnostic helper mirroring `FilePolicy::to_string`.
[[nodiscard]] inline std::string to_string(const FilePolicy& policy) {
    return policy.to_string();
}

/// @brief Serialize the policy identity for cold-path diagnostics.
///
/// @param j Output JSON object receiving `{"type":"FilePolicy"}`.
/// @param policy Stateless policy; carries no fields.
void to_json(nlohmann::json& j, const FilePolicy&);

/// @brief Stateless policy: JSON input carries no state to restore.
///
/// @param j Input JSON; ignored.
/// @param policy Policy left unchanged.
void from_json(const nlohmann::json&, FilePolicy&) noexcept;

} // namespace nexigen::app::policies

/// @brief `std::formatter` for the file policy.
template <>
struct std::formatter<nexigen::app::policies::FilePolicy> : std::formatter<std::string_view> {
    /// @brief Format the policy through `to_string`.
    ///
    /// @tparam Ctx Format context type.
    /// @param policy Policy to render.
    /// @param ctx Format context receiving the text.
    /// @return Iterator past the last emitted character.
    template <class Ctx>
    auto format(const nexigen::app::policies::FilePolicy& policy, Ctx& ctx) const {
        const std::string text = policy.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
