// nexigen::exec — optional metrics-bridge suite manifest section
// (change nexigen-metrics-bridge; spec exec/app-suite; design D2).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/error_code.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::exec {

/// @brief Default series budget shared by host and lifetime metrics.
inline constexpr std::uint32_t kMetricsBridgeDefaultMaxSeries = 128U;
/// @brief Minimum accepted series budget.
inline constexpr std::uint32_t kMetricsBridgeMinSeries = 1U;
/// @brief Maximum accepted series budget.
inline constexpr std::uint32_t kMetricsBridgeMaxSeries = 1024U;
/// @brief Default L1 collection cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeDefaultSampleIntervalMs = 1000U;
/// @brief Minimum L1 collection cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeMinSampleIntervalMs = 100U;
/// @brief Maximum L1 collection cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeMaxSampleIntervalMs = 2000U;
/// @brief Default publish-window cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeDefaultPublishIntervalMs = 5000U;
/// @brief Minimum publish-window cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeMinPublishIntervalMs = 1000U;
/// @brief Maximum publish-window cadence in milliseconds.
inline constexpr std::uint32_t kMetricsBridgeMaxPublishIntervalMs = 60000U;

/// @brief Per-role `runtime::ThreadSpec` values for the metrics bridge.
///
/// Empty specs inherit the process baseline; the logger and spool roles also
/// fall back to the resolved background CPU pool when their CPU set is empty.
///
/// @note Spec `exec/app-suite`, requirement "Metrics bridge manifest section and
///       generated config".
/// @note Spec `tools/nexigen-metrics-bridge`, requirement "Bridge thread
///       placement and background pool".
struct MetricsBridgeThreadsConfig {
    runtime::ThreadSpec main{};      ///< Main/control thread placement.
    runtime::ThreadSpec collector{}; ///< Collector/publisher worker placement.
    runtime::ThreadSpec logger{};    ///< Iceoryx2 logger worker placement.
    runtime::ThreadSpec spool{};     ///< Telemetry spool writer placement.

    /// @brief Validate each role thread specification.
    ///
    /// Each role must satisfy `ThreadSpec::validate()` (valid scheduler,
    /// priority and apply mode; names were bounded by `set_name`).
    ///
    /// @return Success, or `InvalidArgument` for the first invalid role.
    /// @note Cold path only.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render every role specification for cold-path diagnostics.
    ///
    /// @return Text naming all four role specs.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;

    /// @brief Compare every role specification.
    ///
    /// @param other Threads configuration to compare.
    /// @return `true` when every role spec is equal.
    friend bool operator==(const MetricsBridgeThreadsConfig&,
                           const MetricsBridgeThreadsConfig&) noexcept = default;
};

/// @brief Optional `metrics_bridge` suite manifest section.
///
/// Presence enables the suite-managed unprivileged metrics bridge; absence
/// disables it. The section carries only bridge-specific fields: process
/// placement, background CPU pools and resource limits come from the named
/// RootFG application and its resource group.
///
/// @note Spec `exec/app-suite`, requirement "Metrics bridge manifest section and
///       generated config".
struct MetricsBridgeConfig {
    std::string process{};          ///< RootFG `apps[]` entry to launch as the bridge.
    std::string probe_socket{};     ///< Optional probe Unix socket path; empty disables L2.
    std::string probe_token_file{}; ///< Optional probe token file; redacted in diagnostics.
    std::uint32_t max_series{kMetricsBridgeDefaultMaxSeries}; ///< Shared series budget.
    std::uint32_t sample_interval_ms{kMetricsBridgeDefaultSampleIntervalMs};   ///< L1 period.
    std::uint32_t publish_interval_ms{kMetricsBridgeDefaultPublishIntervalMs}; ///< Publish period.
    bool detail{false};                   ///< Enable opt-in per-CPU/device/sensor detail families.
    bool lifetime_stats{false};           ///< Emit opt-in `.lifetime` cumulative summaries.
    MetricsBridgeThreadsConfig threads{}; ///< Per-role thread placement.

    /// @brief Validate the standalone section values and bounds.
    ///
    /// Checks the process identifier, optional absolute paths, series and
    /// cadence bounds, and all four role `ThreadSpec` values. Manifest-dependent
    /// placement checks (CPU subsets, RT opt-in, quota, dependency isolation)
    /// run in `validate_suite_manifest`.
    ///
    /// @return Success, or `InvalidArgument` for an invalid field.
    /// @note Cold path only.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering with the token path redacted.
    ///
    /// @return Text naming every field; `probe_token_file` is always rendered as
    ///         `<redacted>` when set.
    /// @note Project mandate 9.
    [[nodiscard]] std::string to_string() const;

    /// @brief Compare every configuration field.
    ///
    /// @param other Configuration to compare.
    /// @return `true` when every field is equal.
    friend bool operator==(const MetricsBridgeConfig&,
                           const MetricsBridgeConfig&) noexcept = default;
};

/// @brief Free `to_string` helper mirroring the threads member.
///
/// @param threads Threads configuration to render.
/// @return Same text as `threads.to_string()`.
/// @note Project mandate 9.
[[nodiscard]] inline std::string to_string(const MetricsBridgeThreadsConfig& threads) {
    return threads.to_string();
}

/// @brief Free `to_string` helper mirroring the config member.
///
/// @param config Configuration to render.
/// @return Same text as `config.to_string()`.
/// @note Project mandate 9.
[[nodiscard]] inline std::string to_string(const MetricsBridgeConfig& config) {
    return config.to_string();
}

/// @brief ADL JSON writer for the metrics-bridge section.
///
/// @param j Destination JSON object.
/// @param config Configuration to serialize.
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const MetricsBridgeConfig& config);

/// @brief ADL JSON reader for the metrics-bridge section.
///
/// Strict and non-throwing: an unknown key, wrong-typed field, invalid bound or
/// invalid thread spec rejects the whole document and leaves `config`
/// unchanged.
///
/// @param j Source JSON value; a non-object is rejected.
/// @param config Destination, replaced only on complete success.
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricsBridgeConfig& config) noexcept;

/// @brief ADL JSON writer for the per-role thread specification section.
///
/// @param j Destination JSON object.
/// @param threads Threads configuration to serialize.
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const MetricsBridgeThreadsConfig& threads);

/// @brief ADL JSON reader for the per-role thread specification section.
///
/// Strict and non-throwing; unknown keys or invalid specs reject the whole
/// document and leave `threads` unchanged.
///
/// @param j Source JSON value; a non-object is rejected.
/// @param threads Destination, replaced only on complete success.
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, MetricsBridgeThreadsConfig& threads) noexcept;

} // namespace nexigen::exec

/// @brief `std::formatter` for `MetricsBridgeConfig`.
///
/// @note Project mandate 11; cold path only.
template <>
struct std::formatter<nexigen::exec::MetricsBridgeConfig> : std::formatter<std::string_view> {
    /// @brief Format through the diagnostic member.
    /// @tparam Ctx Format context type.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::exec::MetricsBridgeConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
