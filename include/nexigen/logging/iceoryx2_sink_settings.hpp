// nexigen::logging — typed iceoryx2 sink settings (spec
// logging/logging-settings "Nested sink sections separate provider and sink
// settings").
//
// Cold-path value consumed by the nested `sinks.iceoryx2` settings section.
// Identity and fixed service capacities stay outside this value.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/logging/throttle_config.hpp>

namespace nexigen::logging {

/// @brief Iceoryx2 sink configuration nested under `logging.json`
///        `sinks.iceoryx2`.
///
/// An empty `service_name` leaves the run-scoped recorder-compatible default
/// to the telemetry policy. `throttle` configures the logger's window throttle
/// and is independent of provider-level anti-spam options.
///
/// @note Spec `logging/logging-settings`, requirement "Nested sink sections
///       separate provider and sink settings".
struct Iceoryx2SinkSettings {
    /// @brief Pub/sub service name; empty selects the policy default.
    std::string service_name{};
    /// @brief Window throttle policy; disabled by default.
    ThrottleConfig throttle{};

    /// @brief Render the sink settings for cold-path diagnostics.
    ///
    /// @return Text naming the service and the throttle policy.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring `Iceoryx2SinkSettings::to_string`.
///
/// @param settings Sink settings to render.
/// @return Exactly `settings.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const Iceoryx2SinkSettings& settings) {
    return settings.to_string();
}

/// @brief Serialize the iceoryx2 sink settings as a cold-path JSON object.
///
/// @param j Destination JSON value, overwritten with the sink fields.
/// @param settings Settings to serialize.
/// @note Project mandate 10; JSON body in `src/logging/iceoryx2_sink_settings.cpp`.
void to_json(nlohmann::json& j, const Iceoryx2SinkSettings& settings);

/// @brief Parse iceoryx2 sink settings without throwing.
///
/// Absent fields keep their existing value. A non-object document is ignored;
/// a malformed known field leaves the whole destination unchanged.
///
/// @param j Source JSON value.
/// @param settings Destination, replaced only when the document is valid.
/// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, Iceoryx2SinkSettings& settings) noexcept;

} // namespace nexigen::logging

/// @brief `std::formatter` for `Iceoryx2SinkSettings`.
///
/// Formats through `to_string()`, so `std::format("{}", settings)` equals the
/// member diagnostic output.
template <>
struct std::formatter<nexigen::logging::Iceoryx2SinkSettings> : std::formatter<std::string_view> {
    /// @brief Format the sink settings.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param settings Settings to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::logging::Iceoryx2SinkSettings& settings, Ctx& ctx) const {
        const std::string text = settings.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
