// nexigen::chrono — time-base daemon configuration (change
// add-time-base-service; spec chrono/time-base "Daemon configuration").
//
// Cold-path data only: the daemon reads it once at start, before it publishes
// anything. It names the suite segment, the publication cadence, the estimator
// window, and every hardware domain the deployment declares. A deployment with
// no declared hardware domain is valid and yields a host-only base.
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

#include <nexigen/chrono/device_access_mode.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_sync_policy.hpp>

namespace nexigen::chrono {

/// @brief One declared hardware timer domain.
///
/// `uuid` is the device identity the firmware reports (a stable UUID, not a PCI
/// address, which changes across enumeration). `access` names the backend the
/// daemon uses: a PTP clock path such as `/dev/ptp2` or a vendor register
/// device. `nominal_hz` is advisory and used only for diagnostics and estimator
/// sanity bounds; zero means unknown.
///
/// @note Spec `chrono/time-base`, requirement "Daemon configuration".
struct HardwareDomainConfig {
    std::string name{};          ///< Logical domain name (diagnostics and history).
    std::string uuid{};          ///< Stable firmware identity.
    std::string access{};        ///< Backend access path (PTP clock or register device).
    std::uint64_t nominal_hz{0}; ///< Advisory counter frequency; zero = unknown.
    DeviceAccessMode mode{DeviceAccessMode::RegisterPair}; ///< Pair acquisition mode.
    /// Use an in-process simulated device instead of a hardware node (tests,
    /// CI, and lab bring-up of a declared domain).
    bool simulate{false};

    /// @brief Render this declaration as a diagnostic string.
    ///
    /// @return Text naming the domain, UUID, access path and nominal rate.
    /// @note Project mandate 9; allocates, cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free-helper mirror of `HardwareDomainConfig::to_string`.
///
/// @param domain Declaration to render.
/// @return The same text as the member.
/// @note Project mandate 9.
[[nodiscard]] std::string to_string(const HardwareDomainConfig& domain);

/// @brief Serialize one declared domain as JSON (cold path only).
///
/// @param j Destination JSON value.
/// @param domain Declaration to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const HardwareDomainConfig& domain);

/// @brief Parse one declared domain from JSON, strictly non-throwing.
///
/// @param j Source JSON value.
/// @param out Destination declaration, updated in place.
/// @note Project mandate 10.
void from_json(const nlohmann::json& j, HardwareDomainConfig& out) noexcept;

/// @brief Immutable validated time-base daemon configuration.
///
/// Constructible through the nested `Builder`, validated `from_json` or
/// `load_validated_time_base_daemon_config()` (the former raw
/// `TimeBaseDaemonConfig` DTO is removed, ADR 0120). Every field is stored
/// privately and exposed through read-only accessors; the daemon initialized
/// from this value uses the accessors without re-running config invariants.
///
/// @note Spec `chrono/config-api`, requirement "Chrono construction configs
///       become immutable validated values".
class ValidatedTimeBaseDaemonConfig {
public:
    /// @brief Fluent staged construction of an immutable daemon configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_segment_name(std::string value) noexcept;
        Builder& set_publish_interval(std::chrono::nanoseconds value) noexcept;
        Builder& set_max_residual_ns(std::uint64_t value) noexcept;
        Builder& set_publish_tsc(bool value) noexcept;
        Builder& set_sync_mode(SyncMode value) noexcept;
        Builder& set_time_sync(TimeSyncPolicy value) noexcept;
        Builder& set_holdover_window(std::chrono::nanoseconds value) noexcept;
        Builder& set_record_session_path(std::string value) noexcept;
        Builder& set_history_path(std::string value) noexcept;
        Builder& set_telemetry_spool_path(std::string value) noexcept;
        Builder& set_telemetry_spool_max_bytes(std::uint64_t value) noexcept;
        Builder& set_domains(std::vector<HardwareDomainConfig> value) noexcept;
        Builder& set_main_thread(nexigen::runtime::ThreadSpec value) noexcept;
        Builder& set_bg_thread(nexigen::runtime::ThreadSpec value) noexcept;
        Builder& set_lock_memory(bool value) noexcept;
        [[nodiscard]] core::Result<ValidatedTimeBaseDaemonConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string segment_name_{"/nexigen-timebase"};
        std::chrono::nanoseconds publish_interval_{std::chrono::milliseconds{100}};
        std::uint64_t max_residual_ns_{50000};
        bool publish_tsc_{true};
        SyncMode sync_mode_{SyncMode::Standalone};
        TimeSyncPolicy time_sync_{};
        std::chrono::nanoseconds holdover_window_{std::chrono::seconds{10}};
        std::string record_session_path_{};
        std::string history_path_{"chrono.jsonl"};
        std::string telemetry_spool_path_{};
        std::uint64_t telemetry_spool_max_bytes_{16ULL * 1024ULL * 1024ULL};
        std::vector<HardwareDomainConfig> domains_{};
        nexigen::runtime::ThreadSpec main_thread_{};
        nexigen::runtime::ThreadSpec bg_thread_{};
        bool lock_memory_{true};

        friend class ValidatedTimeBaseDaemonConfig;
    };

    ValidatedTimeBaseDaemonConfig(const ValidatedTimeBaseDaemonConfig&) = default;
    ValidatedTimeBaseDaemonConfig& operator=(const ValidatedTimeBaseDaemonConfig&) = default;
    ValidatedTimeBaseDaemonConfig(ValidatedTimeBaseDaemonConfig&&) noexcept = default;
    ValidatedTimeBaseDaemonConfig& operator=(ValidatedTimeBaseDaemonConfig&&) noexcept = default;

    /// @brief Parse and validate a daemon configuration from JSON (cold path).
    ///
    /// Preserves the registered dialect and returns `InvalidArgument`
    /// atomically on malformed or semantically invalid input.
    [[nodiscard]] static core::Result<ValidatedTimeBaseDaemonConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Validated POSIX shared-memory segment name.
    [[nodiscard]] const std::string& segment_name() const noexcept { return segment_name_; }
    /// @brief Validated publication cadence.
    [[nodiscard]] std::chrono::nanoseconds publish_interval() const noexcept {
        return publish_interval_;
    }
    /// @brief Validated residual bound marking a device domain `Holdover`.
    [[nodiscard]] std::uint64_t max_residual_ns() const noexcept { return max_residual_ns_; }
    /// @brief Validated host-TSC publication flag.
    [[nodiscard]] bool publish_tsc() const noexcept { return publish_tsc_; }
    /// @brief Validated synchronization mode policy.
    [[nodiscard]] SyncMode sync_mode() const noexcept { return sync_mode_; }
    /// @brief Validated time-sync monitor thresholds.
    [[nodiscard]] const TimeSyncPolicy& time_sync() const noexcept { return time_sync_; }
    /// @brief Validated holdover window.
    [[nodiscard]] std::chrono::nanoseconds holdover_window() const noexcept {
        return holdover_window_;
    }
    /// @brief Validated deprecated recorder session root.
    [[nodiscard]] const std::string& record_session_path() const noexcept {
        return record_session_path_;
    }
    /// @brief Validated history file path.
    [[nodiscard]] const std::string& history_path() const noexcept { return history_path_; }
    /// @brief Validated telemetry spool path.
    [[nodiscard]] const std::string& telemetry_spool_path() const noexcept {
        return telemetry_spool_path_;
    }
    /// @brief Validated telemetry spool byte budget.
    [[nodiscard]] std::uint64_t telemetry_spool_max_bytes() const noexcept {
        return telemetry_spool_max_bytes_;
    }
    /// @brief Validated declared hardware domains.
    [[nodiscard]] const std::vector<HardwareDomainConfig>& domains() const noexcept {
        return domains_;
    }
    /// @brief Validated main-loop thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& main_thread() const noexcept {
        return main_thread_;
    }
    /// @brief Validated background worker thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& bg_thread() const noexcept {
        return bg_thread_;
    }
    /// @brief Validated memory-lock request.
    [[nodiscard]] bool lock_memory() const noexcept { return lock_memory_; }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         the historical daemon config.
    /// @note Project mandate 9; the body lives in
    ///       `time_base_daemon_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedTimeBaseDaemonConfig() noexcept = default;

    std::string segment_name_{"/nexigen-timebase"};
    std::chrono::nanoseconds publish_interval_{std::chrono::milliseconds{100}};
    std::uint64_t max_residual_ns_{50000};
    bool publish_tsc_{true};
    SyncMode sync_mode_{SyncMode::Standalone};
    TimeSyncPolicy time_sync_{};
    std::chrono::nanoseconds holdover_window_{std::chrono::seconds{10}};
    std::string record_session_path_{};
    std::string history_path_{"chrono.jsonl"};
    std::string telemetry_spool_path_{};
    std::uint64_t telemetry_spool_max_bytes_{16ULL * 1024ULL * 1024ULL};
    std::vector<HardwareDomainConfig> domains_{};
    nexigen::runtime::ThreadSpec main_thread_{};
    nexigen::runtime::ThreadSpec bg_thread_{};
    bool lock_memory_{true};

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTimeBaseDaemonConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTimeBaseDaemonConfig& config) {
    return config.to_string();
}

/// @brief Serialize the complete validated configuration as JSON (cold path only).
///
/// @param j Destination JSON value.
/// @param config Configuration to serialize.
/// @note Project mandate 10.
void to_json(nlohmann::json& j, const ValidatedTimeBaseDaemonConfig& config);

/// @brief Read, validate and return an immutable daemon configuration.
///
/// Applies the same missing/malformed/invalid distinctions as
/// `load_time_base_daemon_config()` and returns the immutable validated value
/// on success. Failure returns the loader's error code and no partial value.
///
/// @param path Explicit configuration file path.
/// @return The validated configuration, `NotFound`, `InvalidArgument` or
///         `SystemError`.
/// @note Cold path only; never called from a publish loop.
[[nodiscard]] core::Result<ValidatedTimeBaseDaemonConfig>
load_validated_time_base_daemon_config(std::string_view path) noexcept;

} // namespace nexigen::chrono

/// @brief `std::formatter` for `ValidatedTimeBaseDaemonConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::chrono::ValidatedTimeBaseDaemonConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::chrono::ValidatedTimeBaseDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
