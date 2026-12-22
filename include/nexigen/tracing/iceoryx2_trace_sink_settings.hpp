// nexigen::tracing — typed iceoryx2 sink settings (spec
// tracing/tracing-settings "Nested typed sink sections are the canonical
// tracing schema").
//
// Cold-path value consumed by the nested `sinks.iceoryx2` settings section.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::tracing {

/// @brief Iceoryx2 trace-sink configuration nested under `tracing.json`
///        `sinks.iceoryx2`.
///
/// An empty `service_name` leaves the run-scoped recorder-compatible default
/// to the telemetry policy. Provider-wide rate limits stay top-level; this
/// value carries no separate rate-limit fields.
///
/// @note Spec `tracing/tracing-settings`, requirement "Nested typed sink
///       sections are the canonical tracing schema".
struct Iceoryx2TraceSinkSettings {
    /// @brief Pub/sub service name; empty selects the policy default.
    std::string service_name{};
    /// @brief Subscriber buffer depth for the trace sink (0 = service default).
    std::uint64_t subscriber_max_buffer_depth{1024};

    /// @brief Render the sink settings for cold-path diagnostics.
    ///
    /// @return Text naming the service and buffer depth.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring
///        `Iceoryx2TraceSinkSettings::to_string`.
///
/// @param settings Sink settings to render.
/// @return Exactly `settings.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const Iceoryx2TraceSinkSettings& settings) {
    return settings.to_string();
}

/// @brief Serialize the iceoryx2 trace sink settings as JSON (cold path).
///
/// @param j Destination JSON value, overwritten with the sink fields.
/// @param settings Settings to serialize.
/// @note Project mandate 10; JSON body in
///       `src/tracing/iceoryx2_trace_sink_settings.cpp`.
void to_json(nlohmann::json& j, const Iceoryx2TraceSinkSettings& settings);

/// @brief Parse iceoryx2 trace sink settings without throwing.
///
/// Absent fields keep their existing value; a malformed known field or a
/// non-object document leaves the destination unchanged.
///
/// @param j Source JSON value.
/// @param settings Destination, replaced only when the document is valid.
/// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, Iceoryx2TraceSinkSettings& settings) noexcept;

} // namespace nexigen::tracing

/// @brief `std::formatter` for `Iceoryx2TraceSinkSettings`.
template <>
struct std::formatter<nexigen::tracing::Iceoryx2TraceSinkSettings>
    : std::formatter<std::string_view> {
    /// @brief Format the sink settings through `to_string()`.
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param settings Settings to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::tracing::Iceoryx2TraceSinkSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
