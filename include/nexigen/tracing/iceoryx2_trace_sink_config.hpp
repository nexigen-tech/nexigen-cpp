// nexigen::tracing — construction-time configuration for Iceoryx2TraceSink
// (change add-iceoryx2-trace-sink; spec tracing/iceoryx2-trace-sink "Sink
// configuration and diagnostics"; design D7).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::tracing {

/// @brief Construction-time configuration of `Iceoryx2TraceSink`.
///
/// A plain value type validated once at startup: the service name, the
/// publisher's 1–16 byte application code, and the subscriber buffer depth. An
/// invalid value is rejected before the publisher or any service port is
/// created, so a bad configuration never leaves half-open transport state.
///
/// @note Spec `tracing/iceoryx2-trace-sink`, requirement "Sink configuration
///       and diagnostics".
struct Iceoryx2TraceSinkConfig {
    std::string service_name{com::run_scoped_service("Tracing", "Nexigen/Tracing/nexigen")};
    ///< subscription: `Nexigen/<run_id>/Tracing` when `NEXIGEN_RUN_ID` is set,
    ///  otherwise the unscoped recorder default `Nexigen/Tracing/nexigen`
    ///  (≤ 250 B + `"Event"`).
    core::AppId app_id{core::AppId::from_literal("TRCE")}; ///< canonical application code
    std::uint64_t subscriber_max_buffer_depth{1024};       ///< 0 = service default (2)

    /// @brief Validate the configuration before any transport port exists.
    ///
    /// Rejects an empty service name or one too long for its companion
    /// `<service>Event` notifier (`> 250` bytes), an empty application code,
    /// and, when `NEXIGEN_RUN_ID` is present, a malformed run id or an
    /// explicit service outside `Nexigen/<run_id>/...`.
    ///
    /// @return Success when all fields are in range, otherwise
    ///         `core::ErrorCode::InvalidArgument`.
    /// @note Spec `tracing/iceoryx2-trace-sink`, requirement "Sink configuration
    ///       and diagnostics".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text naming the service, application code, and subscriber depth.
    /// @note Project mandate 9 (`to_string`); diagnostic only.
    [[nodiscard]] std::string to_string() const {
        std::string out = "Iceoryx2TraceSinkConfig(service=" + service_name;
        out += ", app=" + app_id.to_string();
        out += ", subscriber_max_buffer_depth=" + std::to_string(subscriber_max_buffer_depth) + ")";
        return out;
    }
};

/// @brief Free diagnostic helper mirroring
///        `Iceoryx2TraceSinkConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Project mandate 9 (`to_string`); cold path only.
[[nodiscard]] inline std::string to_string(const Iceoryx2TraceSinkConfig& config) {
    return config.to_string();
}

/// @brief Immutable validated Iceoryx2 trace-sink configuration.
///
/// Constructible only through `make_validated_iceoryx2_trace_sink_config()`;
/// the raw `Iceoryx2TraceSinkConfig` remains an untrusted construction DTO.
/// Every field is stored privately and exposed through read-only accessors;
/// the sink initialized from this value skips config revalidation.
///
/// @note Spec `tracing/config-api`, requirement "Tracing construction configs
///       become immutable validated values".
class ValidatedIceoryx2TraceSinkConfig {
public:
    ValidatedIceoryx2TraceSinkConfig(const ValidatedIceoryx2TraceSinkConfig&) = default;
    ValidatedIceoryx2TraceSinkConfig& operator=(const ValidatedIceoryx2TraceSinkConfig&) = default;
    ValidatedIceoryx2TraceSinkConfig(ValidatedIceoryx2TraceSinkConfig&&) noexcept = default;
    ValidatedIceoryx2TraceSinkConfig&
    operator=(ValidatedIceoryx2TraceSinkConfig&&) noexcept = default;

    /// @brief Validated pub-sub service name.
    [[nodiscard]] const std::string& service_name() const noexcept { return service_name_; }
    /// @brief Validated 16-byte application identifier.
    [[nodiscard]] const core::AppId& app_id() const noexcept { return app_id_; }
    /// @brief Validated subscriber buffer depth (`0` = service default).
    [[nodiscard]] std::uint64_t subscriber_max_buffer_depth() const noexcept {
        return subscriber_max_buffer_depth_;
    }

    /// @brief Cold-path diagnostic rendering of every validated field.
    ///
    /// @return The same field order and spelling as
    ///         `Iceoryx2TraceSinkConfig::to_string()`.
    /// @note Project mandate 9; the body lives in
    ///       `iceoryx2_trace_sink_config.cpp`.
    [[nodiscard]] std::string to_string() const;

private:
    ValidatedIceoryx2TraceSinkConfig() noexcept = default;

    std::string service_name_;
    core::AppId app_id_{};
    std::uint64_t subscriber_max_buffer_depth_{1024};

    friend core::Result<ValidatedIceoryx2TraceSinkConfig>
    make_validated_iceoryx2_trace_sink_config(const Iceoryx2TraceSinkConfig&,
                                              std::string_view*) noexcept;
};

/// @brief Free diagnostic helper mirroring
///        `ValidatedIceoryx2TraceSinkConfig::to_string()`.
///
/// @param config Validated configuration to render.
/// @return The same text the member returns.
[[nodiscard]] inline std::string to_string(const ValidatedIceoryx2TraceSinkConfig& config) {
    return config.to_string();
}

/// @brief Validate a raw sink config into an immutable value.
///
/// Applies the shared service-name/run-scope/app-id rules in their canonical
/// order. Failure leaves no partially validated value.
///
/// @param config Raw construction DTO to validate.
/// @param failure_field Optional sink receiving `"service_name"` or `"app_id"`
///        on failure.
/// @return The immutable validated config, or `ErrorCode::InvalidArgument`.
/// @note Cold path only.
[[nodiscard]] core::Result<ValidatedIceoryx2TraceSinkConfig>
make_validated_iceoryx2_trace_sink_config(const Iceoryx2TraceSinkConfig& config,
                                          std::string_view* failure_field = nullptr) noexcept;

/// @brief Serialize the configuration as JSON (cold path).
///
/// @param j Destination JSON value, overwritten with the configuration fields.
/// @param config Configuration to serialize.
/// @note Spec `tracing/iceoryx2-trace-sink`, requirement "Sink configuration
///       and diagnostics"; project mandate 10 (JSON).
void to_json(nlohmann::json& j, const Iceoryx2TraceSinkConfig& config);

/// @brief Parse the configuration from JSON without throwing.
///
/// Safe under `JSON_NOEXCEPTION=1`: missing or wrongly typed fields keep their
/// prior value and a hostile document never aborts.
///
/// @param j JSON object to read.
/// @param out Destination configuration, updated field by field.
/// @note Spec `tracing/iceoryx2-trace-sink`, requirement "Sink configuration
///       and diagnostics"; project mandate 10 (JSON).
void from_json(const nlohmann::json& j, Iceoryx2TraceSinkConfig& out) noexcept;

} // namespace nexigen::tracing

/// @brief `std::formatter` for `Iceoryx2TraceSinkConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::Iceoryx2TraceSinkConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::Iceoryx2TraceSinkConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `ValidatedIceoryx2TraceSinkConfig`.
///
/// @note Project mandate 11 (`std::formatter`); formatting is cold path only.
template <>
struct std::formatter<nexigen::tracing::ValidatedIceoryx2TraceSinkConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the validated configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::ValidatedIceoryx2TraceSinkConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
