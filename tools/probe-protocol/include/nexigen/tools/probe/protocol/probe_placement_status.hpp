// nexigen::tools::probe::protocol — ProbePlacementStatus (placement role mask status).
#pragma once

#include <array>
#include <cstdint>
#include <nexigen/core/serialization_mandate.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>

namespace nexigen::tools::probe::protocol {

/// @brief placement role mask status.
struct ProbePlacementStatus {
    std::uint16_t applied_roles_mask = 0; ///< applied_roles_mask.
    std::uint16_t failed_roles_mask = 0;  ///< failed_roles_mask.

    /// @brief Cold-path diagnostic rendering.
    /// @return Key/value diagnostic text.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(ProbePlacementStatus) == 4,
              "ProbePlacementStatus layout size must stay 4 bytes");

/// @brief Free diagnostic mirror of the member to_string.
/// @param value Value to render.
/// @return Same text as value.to_string().
[[nodiscard]] std::string to_string(const ProbePlacementStatus& value);

/// @brief ADL JSON writer.
/// @param j Destination JSON value.
/// @param value Value to serialize.
void to_json(nlohmann::json& j, const ProbePlacementStatus& value);

/// @brief ADL JSON reader, non-throwing and all-or-nothing.
/// @param j Source JSON value.
/// @param value Destination, unchanged on hostile input.
void from_json(const nlohmann::json& j, ProbePlacementStatus& value) noexcept;

} // namespace nexigen::tools::probe::protocol
