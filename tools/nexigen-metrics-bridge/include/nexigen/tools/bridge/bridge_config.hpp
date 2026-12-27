// nexigen::tools::bridge — generated bridge configuration and derived
// provider capacities (change nexigen-metrics-bridge; design D2/D4b).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/error_code.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::tools::bridge {

/// @brief Fixed instruments admitted outside the user `max_series` budget.
///
/// One constexpr inventory drives both registration and `MetricProvider`
/// capacities: logger producer counters (six), fixed `bridge.*` observable
/// counters, and the `bridge.phm.health_state` state gauge. Histograms and
/// scalar gauges are not used by the bridge.
struct FixedInstrumentInventory {
    std::uint32_t meters{2};               ///< `host`/`1` and `bridge`/`1`.
    std::uint32_t counters{6};             ///< Six logger producer counters.
    std::uint32_t gauges{0};               ///< No scalar gauge instruments.
    std::uint32_t statistics{0};           ///< No fixed descriptive statistics.
    std::uint32_t observable_counters{19}; ///< Fixed `bridge.*` observable counters.
    std::uint32_t states{1};               ///< Fixed `bridge.phm.health_state` gauge.
};

/// @brief Single constexpr fixed-inventory table `F_kind`.
inline constexpr FixedInstrumentInventory F_kind{};

/// @brief Per-role thread specs parsed from `metrics_bridge.json`.
struct BridgeThreadsConfig {
    runtime::ThreadSpec main{};      ///< Main control thread.
    runtime::ThreadSpec collector{}; ///< Collector/publisher worker.
    runtime::ThreadSpec logger{};    ///< Logger worker.
    runtime::ThreadSpec spool{};     ///< Spool writer.

    /// @brief Validate every role specification.
    /// @return Success, or `InvalidArgument`.
    [[nodiscard]] core::Status validate() const noexcept;
    /// @brief Render every role specification.
    /// @return Cold-path diagnostic text.
    [[nodiscard]] std::string to_string() const;
    /// @brief Compare all role specifications.
    friend bool operator==(const BridgeThreadsConfig&,
                           const BridgeThreadsConfig&) noexcept = default;
};

/// @brief Resolved runtime configuration loaded from `metrics_bridge.json`.
struct BridgeConfig {
    std::uint32_t version{1}; ///< Generated schema version.

    std::string process{};                    ///< Bridge process/app name.
    std::string run_id{};                     ///< Run scope id.
    std::string app_name{};                   ///< Application display name.
    std::string app_id_text{};                ///< Application id text.
    core::AppId app_id{};                     ///< Parsed application id.
    std::string metrics_service{};            ///< Run-scoped metrics service.
    std::string log_service{};                ///< Run-scoped log service.
    std::string em_state_service{};           ///< Run-scoped EM phase channel.
    std::string phm_checkpoint_service{};     ///< Run-scoped PHM checkpoint channel.
    std::string phm_health_service{};         ///< Run-scoped PHM health channel.
    std::string probe_socket{};               ///< Optional L2 probe Unix socket.
    std::string probe_token_file{};           ///< Optional probe token file (redacted).
    std::uint32_t max_series{128};            ///< Shared user series budget.
    std::uint32_t sample_interval_ms{1000};   ///< L1 sample period.
    std::uint32_t publish_interval_ms{5000};  ///< Publish window period.
    bool detail{false};                       ///< Opt-in detail families.
    bool lifetime_stats{false};               ///< Opt-in `.lifetime` summaries.
    std::vector<std::string> base_families{}; ///< Declared base catalog families.
    std::string spool_path{};                 ///< Shared telemetry spool path.
    std::uint64_t spool_max_bytes{16ULL * 1024ULL * 1024ULL}; ///< Spool file budget.
    std::string bridge_meter{"bridge"};                       ///< Self-meter name.
    std::string bridge_meter_version{"1"};                    ///< Self-meter version.
    std::string self_series_prefix{"bridge."};                ///< Self-series name prefix.
    bool logger_counters{true};            ///< Logger producer counters admitted.
    BridgeThreadsConfig threads{};         ///< Resolved effective thread specs.
    runtime::CpuSet background_cpus{};     ///< Resolved background CPU pool.
    runtime::CpuSet cpus{};                ///< Effective process CPU set.
    std::string resource_group{};          ///< Joined resource group name.
    bool allow_rt_priority{false};         ///< RT scheduling opt-in.
    std::uint64_t cpu_quota_us{0};         ///< Mirrored cgroup cpu.max quota.
    std::uint64_t cpu_period_us{0};        ///< Mirrored cgroup cpu.max period.
    std::uint64_t memory_limit_mb{0};      ///< Mirrored RLIMIT_AS budget (0 = unlimited).
    std::uint64_t memory_max_mb{0};        ///< Mirrored memory.max budget (0 = unlimited).
    std::string working_dir{};             ///< Mirrored working directory.
    std::string time_base_segment{};       ///< Resolved published time-base segment.
    std::string telemetry_settings_path{}; ///< Suite telemetry profile directory.

    /// @brief Validate names, run scope, environment, bounds and placement.
    /// @return Success, or `InvalidArgument` naming the first violation.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering with token path redacted.
    /// @return Text naming every resolved field.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper for the threads configuration.
[[nodiscard]] inline std::string to_string(const BridgeThreadsConfig& threads) {
    return threads.to_string();
}

/// @brief Free `to_string` helper for the runtime configuration.
[[nodiscard]] inline std::string to_string(const BridgeConfig& config) {
    return config.to_string();
}

/// @brief Parse one generated bridge configuration document.
/// @param j Source JSON object.
/// @param out Destination, replaced only on complete valid input.
/// @return Success, or `InvalidArgument`.
[[nodiscard]] core::Status parse_bridge_config(const nlohmann::json& j, BridgeConfig& out) noexcept;

/// @brief Load and validate `metrics_bridge.json` from disk.
/// @param path Absolute file path.
/// @param out Destination configuration.
/// @return Success or an error from reading, parsing, or validation.
[[nodiscard]] core::Status load_bridge_config(std::string_view path, BridgeConfig& out);

/// @brief Derive validated provider configuration from `F_kind` and `max_series`.
/// @param config Validated bridge configuration.
/// @return Validated provider configuration with `collect_interval=0`, or
///         `InvalidArgument` when the derived capacities exceed provider limits.
[[nodiscard]] core::Result<metrics::ValidatedMetricProviderConfig>
derive_provider_config(const BridgeConfig& config) noexcept;

/// @brief Validate the provider configuration derived for a bridge config.
///
/// Runs before any metric transport is opened so invalid capacities or a
/// registry-block overflow fail startup before publication.
///
/// @param config Bridge configuration.
/// @return Success, or the provider validation error (`InvalidArgument`).
[[nodiscard]] core::Status validate_provider_config(const BridgeConfig& config) noexcept;

/// @brief Exact registry block bytes allocated by the provider for a config.
/// @param config Bridge configuration.
/// @return Provider registry block estimate in bytes.
[[nodiscard]] std::uint64_t provider_memory_plan_bytes(const BridgeConfig& config) noexcept;

/// @brief Complete startup memory plan (registry block + spool shard buffers).
/// @param config Bridge configuration.
/// @return Estimated startup allocation in bytes.
[[nodiscard]] std::uint64_t startup_memory_plan_bytes(const BridgeConfig& config) noexcept;

/// @brief Validate the startup memory plan against a finite RLIMIT_AS.
/// @param config Bridge configuration.
/// @param rlimit_as_bytes Inherited address-space limit in bytes.
/// @return Success when the plan fits; `InvalidArgument` when it exceeds the limit.
[[nodiscard]] core::Status validate_startup_memory_plan(const BridgeConfig& config,
                                                        std::uint64_t rlimit_as_bytes) noexcept;

/// @brief Determine the first startup precondition failure without opening transports.
///
/// Validates derived provider capacities first, then the full bridge
/// configuration, then the startup memory plan against inherited
/// `RLIMIT_AS`/cgroup limits. The returned detail is the structured
/// `startup_failed` reason; an empty string means all preconditions passed.
///
/// @param config Bridge configuration.
/// @param rlimit_as_bytes Inherited address-space limit in bytes (0 = unlimited).
/// @param cgroup_max_bytes Read-only cgroup memory.max value (0 = unlimited).
/// @return Static failure detail, or an empty string when preconditions pass.
[[nodiscard]] const char* startup_precondition_failure(const BridgeConfig& config,
                                                       std::uint64_t rlimit_as_bytes,
                                                       std::uint64_t cgroup_max_bytes) noexcept;

} // namespace nexigen::tools::bridge

/// @brief `std::formatter` for `BridgeConfig`.
template <>
struct std::formatter<nexigen::tools::bridge::BridgeConfig> : std::formatter<std::string_view> {
    /// @brief Format through `BridgeConfig::to_string()`.
    template <class Ctx>
    auto format(const nexigen::tools::bridge::BridgeConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
