// nexigen::observe — versioned JSON response envelope.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/observe/time_base_info.hpp>

namespace nexigen::observe {

/// @brief Standard API envelope: `schema_version`, `generated_mono_ns`, `time_base`, payload.
struct ObserveEnvelope {
    std::string schema_version{"observe.v1"};          ///< Fixed schema version.
    std::uint64_t generated_mono_ns{0};                ///< Server monotonic generation timestamp.
    TimeBaseInfo time_base{};                          ///< Time-base metadata.
    nlohmann::json payload = nlohmann::json::object(); ///< Route payload merged at top level.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ObserveEnvelope& value) {
    return value.to_string();
}

/// @brief Serialize the envelope, merging `payload` at the top level.
void to_json(nlohmann::json& j, const ObserveEnvelope& envelope);
/// @brief Parse an envelope without throwing.
void from_json(const nlohmann::json& j, ObserveEnvelope& out) noexcept;
/// @brief Build a full envelope document for `payload`.
[[nodiscard]] nlohmann::json make_envelope_json(std::uint64_t generated_mono_ns,
                                                const TimeBaseInfo& time_base,
                                                nlohmann::json payload);

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::ObserveEnvelope> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::ObserveEnvelope& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
