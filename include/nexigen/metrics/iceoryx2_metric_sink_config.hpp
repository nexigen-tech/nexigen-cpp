// nexigen::metrics — Iceoryx2MetricSink construction-time configuration
// (change add-metrics-daemon; spec metrics/iceoryx2-metric-sink "Iceoryx2
// metric sink configuration").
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

namespace nexigen::metrics {

/// @brief Client-side sink configuration for `Iceoryx2MetricSink`.
///
/// Carries the publishing application's 16-byte identifier, the iceoryx2 service
/// to publish to, and the subscriber buffer depth the daemon needs to receive
/// one publish burst without discards. It is bound at sink construction, so the
/// sink itself is not deserializable; this plain value type is.
///
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric sink
///       configuration".
struct Iceoryx2MetricSinkConfig {
    core::AppId app_id{core::AppId::from_literal("NEXG")}; ///< Code copied into `MetricFrame`.
    std::string service_name{com::run_scoped_service("Metrics", "Nexigen/Metrics/nexigen")};
    ///< Pub-sub service derived from `NEXIGEN_RUN_ID` (`Nexigen/<run>/Metrics`) or
    ///  the unscoped recorder default `Nexigen/Metrics/nexigen` (≤ 511 B).
    std::uint64_t subscriber_max_buffer_size{256}; ///< Burst depth (0 = service default 2).

    /// @brief Validate the configuration against the active run scope.
    ///
    /// Rejects an empty or over-budget service name and, when
    /// `NEXIGEN_RUN_ID` is present, a malformed run id or a service name
    /// outside `Nexigen/<run_id>/...` with `InvalidArgument`.
    ///
    /// @return Empty status when valid, or `InvalidArgument`.
    /// @note Cold path only.
    [[nodiscard]] core::Status validate() const noexcept {
        if (service_name.empty() || service_name.size() > com::kServiceNameMaxBytes) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!com::run_scope_detail::env_scope_accepts_service(service_name)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (app_id.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return {};
    }

    /// @brief Render the configuration as a cold-path diagnostic string.
    ///
    /// @return Text naming the app id, service, and buffer depth.
    /// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric
    ///       sink configuration"; diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const {
        return "Iceoryx2MetricSinkConfig(app=" + app_id.to_string() + ", service=" + service_name +
               ", buffer=" + std::to_string(subscriber_max_buffer_size) + ")";
    }
};

/// @brief Free diagnostic helper mirroring
///        `Iceoryx2MetricSinkConfig::to_string()`.
///
/// @param config Configuration to render.
/// @return The same text the member returns.
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric sink
///       configuration"; diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const Iceoryx2MetricSinkConfig& config) {
    return config.to_string();
}

/// @brief Write the sink configuration as JSON (cold path).
///
/// @param j Output JSON object with the app id, service name, and buffer depth.
/// @param config Configuration to serialize.
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric sink
///       configuration"; JSON only (project mandate 10).
void to_json(nlohmann::json& j, const Iceoryx2MetricSinkConfig& config);
/// @brief Parse a sink configuration from JSON without throwing.
///
/// Values are assembled into a default-constructed configuration first, so
/// fields that are missing or wrongly typed keep their defaults; the assembled
/// value then replaces `out`.
///
/// @param j JSON object to read.
/// @param out Destination, replaced by the assembled configuration.
/// @note Spec `metrics/iceoryx2-metric-sink`, requirement "Iceoryx2 metric sink
///       configuration".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, Iceoryx2MetricSinkConfig& out) noexcept;

} // namespace nexigen::metrics

/// @brief `std::formatter` for `Iceoryx2MetricSinkConfig`.
///
/// @note Project mandate 11; formatting is cold path only.
template <>
struct std::formatter<nexigen::metrics::Iceoryx2MetricSinkConfig>
    : std::formatter<std::string_view> {
    /// @brief Format the configuration through its `to_string()` text.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param config Configuration to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::Iceoryx2MetricSinkConfig& config, Ctx& ctx) const {
        const std::string text = config.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
