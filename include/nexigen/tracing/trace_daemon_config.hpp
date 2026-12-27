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

/// @brief Immutable validated trace-daemon configuration.
///
/// Constructible through the nested `Builder` or validated `from_json` (the
/// former raw `TraceDaemonConfig` DTO is removed, ADR 0120). Every field is
/// stored privately and exposed through read-only accessors; the daemon
/// initialized from this value uses the accessors without re-running config
/// invariants.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedTraceDaemonConfig {
public:
    /// @brief Fluent staged construction of an immutable daemon configuration.
    class Builder {
    public:
        Builder() = default;

        Builder& set_service_name(std::string value) noexcept;
        Builder& set_recovery_service_name(std::string value) noexcept;
        Builder& set_recovery_event_name(std::string value) noexcept;
        Builder& set_subscriber_max_buffer_depth(std::uint64_t value) noexcept;
        Builder& set_drain_interval_ms(std::uint32_t value) noexcept;
        Builder& set_ring_capacity_records(std::uint64_t value) noexcept;
        Builder& set_dump_directory(std::string value) noexcept;
        Builder& set_max_dump_files(std::uint32_t value) noexcept;
        Builder& set_trigger_on_recovery(bool value) noexcept;
        Builder& set_app_name(std::string value) noexcept;
        Builder& set_time_base_segment_name(std::string value) noexcept;
        Builder& set_bg_cpu_affinity(nexigen::runtime::ThreadSpec value) noexcept;
        [[nodiscard]] core::Result<ValidatedTraceDaemonConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        std::string service_name_{com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")};
        std::string recovery_service_name_{"Nexigen/SM/Recovery"};
        std::string recovery_event_name_{"Nexigen/SM/RecoveryEvent"};
        std::uint64_t subscriber_max_buffer_depth_{4096};
        std::uint32_t drain_interval_ms_{20};
        std::uint64_t ring_capacity_records_{65536};
        std::string dump_directory_{"/var/log/nexigen/traces"};
        std::uint32_t max_dump_files_{8};
        bool trigger_on_recovery_{true};
        std::string app_name_{"TRCD"};
        std::string time_base_segment_name_{"/nexigen-timebase"};
        nexigen::runtime::ThreadSpec bg_cpu_affinity_{};

        friend class ValidatedTraceDaemonConfig;
    };

    ValidatedTraceDaemonConfig(const ValidatedTraceDaemonConfig&) = default;
    ValidatedTraceDaemonConfig& operator=(const ValidatedTraceDaemonConfig&) = default;
    ValidatedTraceDaemonConfig(ValidatedTraceDaemonConfig&&) noexcept = default;
    ValidatedTraceDaemonConfig& operator=(ValidatedTraceDaemonConfig&&) noexcept = default;

    /// @brief Parse and validate a daemon configuration from JSON (cold path).
    [[nodiscard]] static core::Result<ValidatedTraceDaemonConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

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
    ///         the historical daemon config.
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

    friend class Builder;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedTraceDaemonConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedTraceDaemonConfig& config) {
    return config.to_string();
}

/// @brief Serialize the validated configuration as JSON (cold path).
void to_json(nlohmann::json& j, const ValidatedTraceDaemonConfig& config);

} // namespace nexigen::tracing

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
