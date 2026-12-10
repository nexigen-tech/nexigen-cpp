// nexigen::contracts — StateClient acknowledgement payload (change add-sm;
// spec exec/state-client; design D4).
//
// The EM's acknowledgement of one SetState command. Trivially copyable.
#pragma once

#include <cstdint>
#include <format>
#include <string>

#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/contracts/state_result.hpp>

namespace nexigen::contracts {

/// @brief The EM's acknowledgement of one `SetState` command.
///
/// A trivially copyable payload with no owning members, safe for zero-copy
/// transport. The receiver sets `accepted` after it has executed (or rejected)
/// the switch; the response is written before the command is considered
/// handled.
///
/// @note Spec `exec/state-client`, requirement "StateClient command reception".
/// @note Spec `exec/state-client`, requirement "Function Group execution".
struct StateAck {
    std::uint32_t accepted{0}; ///< 1 = the request was accepted, 0 = rejected.
    StateResult result{StateResult::InvalidArgument}; ///< Transition outcome.

    /// @brief Cold-path diagnostic (mandate 9).
    ///
    /// @return `StateAck(accepted=<0|1>, result=<name>)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("StateAck(accepted={}, result={})", accepted,
                           nexigen::contracts::to_string(result));
    }
};

/// @brief The payload contract: plain bytes, safe for zero-copy transport.
static_assert(core::concepts::Message<StateAck>);

/// @brief Free helper (mandate 9): mirrors the member.
///
/// @param ack Acknowledgement to render.
/// @return The same text as `ack.to_string()`.
[[nodiscard]] inline std::string to_string(const StateAck& ack) {
    return ack.to_string();
}

} // namespace nexigen::contracts

/// @brief The acknowledgement formats as its diagnostic string (mandate 11).
template <> struct std::formatter<nexigen::contracts::StateAck> : std::formatter<std::string_view> {
    /// @brief Format the acknowledgement through its `to_string()` member.
    ///
    /// @tparam Ctx `std::formatter` context type.
    /// @param ack Acknowledgement to format.
    /// @param ctx Format context receiving the text.
    /// @return The context's output iterator.
    template <class Ctx> auto format(const nexigen::contracts::StateAck& ack, Ctx& ctx) const {
        const std::string text = ack.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
