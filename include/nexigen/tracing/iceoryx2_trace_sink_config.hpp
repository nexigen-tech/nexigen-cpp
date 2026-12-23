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
    [[nodiscard]] core::Status validate() const noexcept {
        // iceoryx2's ServiceName limit is 255 bytes; the sink also creates the
        // companion "<service>Event" notifier, so the service name must leave
        // five bytes for that suffix.
        constexpr std::size_t event_suffix_size = 5U; // "Event"
        constexpr std::size_t max_service_name_size = 255U;
        if (service_name.empty() ||
            service_name.size() > max_service_name_size - event_suffix_size) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (app_id.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!com::run_scope_detail::env_scope_accepts_service(service_name)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    }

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
