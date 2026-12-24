// nexigen::contracts — one Function Group row of the SM status snapshot (change
// platform-status-snapshots; spec sm/status-snapshot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/concepts/message_concept.hpp>

namespace nexigen::contracts {

/// @brief Capacity of the bounded group name.
inline constexpr std::size_t kSmStatusNameBytes = 32U;
/// @brief Capacity of the bounded state name.
inline constexpr std::size_t kSmStatusStateBytes = 32U;
/// @brief Pinned size of one `SmGroupStatus`.
inline constexpr std::size_t kSmGroupStatusSize = 72U;

/// @brief One Function Group's current state row.
///
/// @note Spec `sm/status-snapshot`, requirement "SM status snapshot vocabulary
///       and bounds".
struct alignas(8) SmGroupStatus {
    char name[kSmStatusNameBytes]{};      ///< NUL-padded group name.
    char state[kSmStatusStateBytes]{};    ///< NUL-padded state name.
    std::uint64_t last_change_mono_ns{0}; ///< `CLOCK_MONOTONIC_RAW` change timestamp.

    /// @brief Bounded view of the group name.
    /// @return Text up to the first NUL or capacity.
    [[nodiscard]] std::string_view name_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(name) && name[n] != '\0') {
            ++n;
        }
        return std::string_view(name, n);
    }

    /// @brief Copy the group name into the fixed buffer (truncating).
    /// @param text Name to store.
    void set_name(std::string_view text) noexcept {
        std::memset(name, 0, sizeof(name));
        const std::size_t n = text.size() < sizeof(name) ? text.size() : sizeof(name);
        if (n > 0U) {
            std::memcpy(name, text.data(), n);
        }
    }

    /// @brief Bounded view of the state name.
    /// @return Text up to the first NUL or capacity.
    [[nodiscard]] std::string_view state_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(state) && state[n] != '\0') {
            ++n;
        }
        return std::string_view(state, n);
    }

    /// @brief Copy the state name into the fixed buffer (truncating).
    /// @param text State to store.
    void set_state(std::string_view text) noexcept {
        std::memset(state, 0, sizeof(state));
        const std::size_t n = text.size() < sizeof(state) ? text.size() : sizeof(state);
        if (n > 0U) {
            std::memcpy(state, text.data(), n);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming group, state and change timestamp.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SmGroupStatus>,
              "SmGroupStatus must be trivially copyable");
static_assert(core::concepts::Message<SmGroupStatus>, "SmGroupStatus must satisfy Message");
static_assert(sizeof(SmGroupStatus) == kSmGroupStatusSize, "SmGroupStatus size is pinned");
static_assert(alignof(SmGroupStatus) == 8U, "SmGroupStatus must be 8-byte aligned");
static_assert(offsetof(SmGroupStatus, name) == 0U);
static_assert(offsetof(SmGroupStatus, state) == 32U);
static_assert(offsetof(SmGroupStatus, last_change_mono_ns) == 64U);

/// @brief Free helper mirroring `SmGroupStatus::to_string`.
/// @param group Group row to render.
/// @return Same text as `group.to_string()`.
[[nodiscard]] inline std::string to_string(const SmGroupStatus& group) {
    return group.to_string();
}

/// @brief Serialize one group row to diagnostic JSON.
/// @param j Destination JSON value.
/// @param group Row to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SmGroupStatus& group);

/// @brief Parse one group row from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `group` unchanged.
/// @param group Destination row.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SmGroupStatus& group) noexcept;

} // namespace nexigen::contracts

/// @brief `std::formatter` for `SmGroupStatus` (mandate 11).
template <>
struct std::formatter<nexigen::contracts::SmGroupStatus> : std::formatter<std::string_view> {
    /// @brief Format the row through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::contracts::SmGroupStatus& group, Ctx& ctx) const {
        const std::string text = group.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
