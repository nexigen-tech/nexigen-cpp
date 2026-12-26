// nexigen::tracing — TraceDaemon construction-time configuration (change
// add-trace-daemon; spec tracing/trace-daemon "Trace daemon configuration";
// design D7/D8).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::tracing {

/// @brief Construction-time configuration of the central trace daemon.
///
/// A plain value type validated once at startup: the span and recovery service
/// names, the recovery event name, subscriber depth, drain interval, ring
/// capacity, dump directory and retention, the recovery trigger flag, the
/// readiness application name, and the background thread specification. Invalid
/// values are rejected before any port, thread, or directory is created.
///
/// @note Spec `tracing/trace-daemon`, requirement "Trace daemon
///       configuration".
struct TraceDaemonConfig {
    std::string service_name{com::run_scoped_service(
        "Tracing", "Nexigen/Tracing/nexigen")};                  ///< span subscription (≤ 255 B)
    std::string recovery_service_name{"Nexigen/SM/Recovery"};    ///< PHM→SM notification (≤ 255 B)
    std::string recovery_event_name{"Nexigen/SM/RecoveryEvent"}; ///< notification wake (≤ 255 B)
    std::uint64_t subscriber_max_buffer_depth{4096};             ///< span queue depth (0 = default)
    std::uint32_t drain_interval_ms{20};                         ///< WaitSet interval, 5..1000
    std::uint64_t ring_capacity_records{65536};                  ///< flight-recorder slots, > 0
    std::string dump_directory{"/var/log/nexigen/traces"};       ///< absolute snapshot root
    std::uint32_t max_dump_files{8};                             ///< retained snapshots, > 0
    bool trigger_on_recovery{true};                              ///< dump on PHM notification
    std::string app_name{"TRCD"};                                ///< readiness channel (≤ 63 B)
    std::string time_base_segment_name{
        "/nexigen-timebase"};                       ///< published time-base segment (≤ 255 B)
    nexigen::runtime::ThreadSpec bg_cpu_affinity{}; ///< empty = inherited placement

    /// @brief Validate every field before the daemon creates any resource.
    ///
    /// Rejects an empty or oversized service/recovery/event name (`> 255`
    /// bytes), an empty or oversized application name (`> 63` bytes), a drain
    /// interval outside `[5, 1000]` ms, a zero ring capacity, a relative or
    /// empty dump directory, and a zero dump-file limit. The background thread
    /// specification is intentionally not rejected here; it is applied
    /// best-effort at startup as before.
    ///
    /// @return Success when all fields are in range, otherwise
    ///         `core::ErrorCode::InvalidArgument`.
    /// @note Spec `tracing/trace-daemon`, requirement "Trace daemon
    ///       configuration"; validation runs before any port exists.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text naming both services, the recovery event, interval, ring
    ///         capacity, dump directory, retention, trigger flag, application
    ///         name, and background thread specification.
    /// @note Spec `tracing/trace-daemon`, requirement "Trace daemon
    ///       configuration diagnostics"; project mandate 9 (`to_string`).
    [[nodiscard]] std::string to_string() const {
        std::string out = "TraceDaemonConfig(service=" + service_name;
        out += ", recovery=" + recovery_service_name;
        out += ", recovery_event=" + recovery_event_name;
        out += ", interval_ms=" + std::to_string(drain_interval_ms);
        out += ", ring_records=" + std::to_string(ring_capacity_records);
        out += ", dump_dir=" + dump_directory;
        out += ", max_dumps=" + std::to_string(max_dump_files);
        out += ", trigger=" + std::string(trigger_on_recovery ? "true" : "false");
        out += ", app=" + app_name;
        out += ", time_base=" + time_base_segment_name;
        out += ", bg=" + bg_cpu_affinity.to_string() + ")";
        return out;
    }
};

/// @brief Free diagnostic helper mirroring `TraceDaemonConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Spec `tracing/trace-daemon`, requirement "Trace daemon configuration
///       diagnostics"; project mandate 9 (`to_string`).
[[nodiscard]] inline std::string to_string(const TraceDaemonConfig& config) {
    return config.to_string();
}

/// @brief Immutable validated trace-daemon configuration.
///
/// Constructible only through `make_validated_trace_daemon_config()`; the raw
/// `TraceDaemonConfig` remains an untrusted construction DTO. Every field is
/// stored privately and exposed through read-only accessors; the daemon
/// initialized from this value uses the accessors without re-running config
/// invariants.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedTraceDaemonConfig {
public:
    ValidatedTraceDaemonConfig(const ValidatedTraceDaemonConfig&) = default;
    ValidatedTraceDaemonConfig& operator=(const ValidatedTraceDaemonConfig&) = default;
    ValidatedTraceDaemonConfig(ValidatedTraceDaemonConfig&&) noexcept = default;
    ValidatedTraceDaemonConfig& operator=(ValidatedTraceDaemonConfig&&) noexcept = default;

    /// @brief Validated span subscription service name.
    [[nodiscard]] const std::string& service_name() const noexcept { return service_name_; }
    /// @brief Validated PHM-to-SM recovery service name.
    [[nodiscard]] const std::string& recovery_service_name() const noexcept {
        return recovery_service_name_;
    }
    /// @brief Validated recovery notification event name.
    [[nodiscard]] const std::string& recovery_event_name() const noexcept {
        return recovery_event_name_;
    }
    /// @brief Validated subscriber queue depth (`0` = service default).
    [[nodiscard]] std::uint64_t subscriber_max_buffer_depth() const noexcept {
        return subscriber_max_buffer_depth_;
    }
    /// @brief Validated waitset drain interval in milliseconds.
    [[nodiscard]] std::uint32_t drain_interval_ms() const noexcept { return drain_interval_ms_; }
    /// @brief Validated flight-recorder ring capacity in records.
    [[nodiscard]] std::uint64_t ring_capacity_records() const noexcept {
        return ring_capacity_records_;
    }
    /// @brief Validated absolute snapshot root directory.
    [[nodiscard]] const std::string& dump_directory() const noexcept { return dump_directory_; }
    /// @brief Validated retained snapshot count.
    [[nodiscard]] std::uint32_t max_dump_files() const noexcept { return max_dump_files_; }
    /// @brief Validated recovery-trigger flag.
    [[nodiscard]] bool trigger_on_recovery() const noexcept { return trigger_on_recovery_; }
    /// @brief Validated readiness application name.
    [[nodiscard]] const std::string& app_name() const noexcept { return app_name_; }
    /// @brief Validated absolute time-base shared-memory segment name.
    [[nodiscard]] const std::string& time_base_segment_name() const noexcept {
        return time_base_segment_name_;
    }
    /// @brief Validated background thread specification.
    [[nodiscard]] const nexigen::runtime::ThreadSpec& bg_cpu_affinity() const noexcept {
        return bg_cpu_affinity_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         `TraceDaemonConfig::to_string()`.
    /// @note Project mandate 9; the body lives in `trace_daemon_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedTraceDaemonConfig() noexcept = default;

    std::string service_name_;
    std::string recovery_service_name_;
    std::string recovery_event_name_;
    std::uint64_t subscriber_max_buffer_depth_{4096};
    std::uint32_t drain_interval_ms_{20};
    std::uint64_t ring_capacity_records_{65536};
    std::string dump_directory_;
    std::uint32_t max_dump_files_{8};
    bool trigger_on_recovery_{true};
    std::string app_name_;
    std::string time_base_segment_name_;
    nexigen::runtime::ThreadSpec bg_cpu_affinity_{};

    friend core::Result<ValidatedTraceDaemonConfig>
    make_validated_trace_daemon_config(const TraceDaemonConfig&, std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTraceDaemonConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTraceDaemonConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw daemon config into an immutable value.
///
/// Applies the shared daemon name/interval/ring/directory/dump rules in their
/// canonical order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving the canonical field token on
///        failure (`"service_name"`, `"recovery_service_name"`,
///        `"recovery_event_name"`, `"app_name"`, `"time_base_segment_name"`,
///        `"drain_interval_ms"`, `"ring_capacity_records"`, `"dump_directory"`
///        or `"max_dump_files"`).
/// @return The immutable validated config, or `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedTraceDaemonConfig>
make_validated_trace_daemon_config(const TraceDaemonConfig& config,
                                   std::string_view* failure_field = nullptr) noexcept;

/// @brief Serialize the configuration as JSON (cold path).
///
/// @param j Destination JSON value, overwritten with every configuration field.
/// @param config Configuration to serialize.
/// @note Spec `tracing/trace-daemon`, requirement "Trace daemon configuration
///       diagnostics"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const TraceDaemonConfig& config);

/// @brief Parse the configuration from JSON without throwing.
///
/// Safe under `JSON_NOEXCEPTION=1`: missing or wrongly typed fields keep their
/// prior value and malformed input leaves the parsed values unchanged.
///
/// @param j JSON object to read.
/// @param out Destination configuration, updated field by field.
/// @note Spec `tracing/trace-daemon`, requirement "Trace daemon configuration
///       diagnostics"; project mandate 10 (JSON).
void from_json(const nlohmann::json& j, TraceDaemonConfig& out) noexcept;

} // namespace nexigen::tracing

/// @brief `std::formatter` for `TraceDaemonConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::TraceDaemonConfig> : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::TraceDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `ValidatedTraceDaemonConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::ValidatedTraceDaemonConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::ValidatedTraceDaemonConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
