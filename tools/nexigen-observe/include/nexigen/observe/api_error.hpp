// nexigen::observe — bounded API error shape.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::observe {

/// @brief Error response `{status, code, message}` without paths or stacks.
struct ApiError {
    int status{500};              ///< HTTP status code.
    std::string code{"internal"}; ///< Stable error code.
    std::string message{};        ///< Bounded human message (<= 256 bytes).

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
    /// @brief Bound `message` to 256 bytes preserving UTF-8 boundaries.
    void bound_message() noexcept;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const ApiError& error) {
    return error.to_string();
}

/// @brief Serialize an API error.
void to_json(nlohmann::json& j, const ApiError& error);
/// @brief Parse an API error without throwing.
void from_json(const nlohmann::json& j, ApiError& out) noexcept;

} // namespace nexigen::observe

template <> struct std::formatter<nexigen::observe::ApiError> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::observe::ApiError& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
