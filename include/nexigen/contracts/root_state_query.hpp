// nexigen::contracts — initial RootFG transition result query payloads
// (change machinefg-as-em-function-group; spec exec/root-function-group).
//
// The request is `std::monostate` (an empty POD). The response is a
// fixed-size trivially copyable POD so the com transport needs no serialization
// and the control host allocates nothing while serving the query.
//
// Header-only (the contracts module owns no translation unit): the
// serialization members are inline here.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/state_result.hpp>
#include <nexigen/core/detail/json_field.hpp>

namespace nexigen::contracts {

/// @brief Response of `GetInitialRootStateTransitionResult`.
struct InitialRootStateTransitionResultResponse {
    StateResult result{StateResult::InvalidArgument}; ///< Recorded terminal result.

    /// @brief Cold-path diagnostic rendering.
    ///
    /// @return `InitialRootStateTransitionResultResponse(result=<name>)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("InitialRootStateTransitionResultResponse(result={})",
                           nexigen::contracts::to_string(result));
    }
};

/// @brief Free diagnostic helper (project mandate 9).
[[nodiscard]] inline std::string
to_string(const InitialRootStateTransitionResultResponse& response) {
    return response.to_string();
}

/// @brief Serialize the response as its result name.
///
/// @param j Destination JSON value.
/// @param response Response to serialize.
/// @note Cold-path JSON only (project mandate 10).
inline void to_json(nlohmann::json& j, const InitialRootStateTransitionResultResponse& response) {
    j = nlohmann::json{{"result", nexigen::contracts::to_string(response.result)}};
}

/// @brief Parse the response without throwing under `JSON_NOEXCEPTION=1`.
///
/// Hostile input leaves the destination unchanged.
///
/// @param j Source JSON value.
/// @param response Target response.
/// @note Cold-path JSON only (project mandate 10).
inline void from_json(const nlohmann::json& j,
                      InitialRootStateTransitionResultResponse& response) noexcept {
    std::string result;
    if (!core::detail::read_string(j, "result", result)) {
        return;
    }
    StateResult parsed = response.result;
    if (from_string(result, parsed)) {
        response.result = parsed;
    }
}

} // namespace nexigen::contracts

/// @brief `std::formatter` for the query response (project mandate 11).
template <>
struct std::formatter<nexigen::contracts::InitialRootStateTransitionResultResponse>
    : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::contracts::InitialRootStateTransitionResultResponse& response,
                Ctx& ctx) const {
        return std::formatter<std::string_view>::format(response.to_string(), ctx);
    }
};
