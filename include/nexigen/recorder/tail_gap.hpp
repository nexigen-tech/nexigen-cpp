// nexigen::recorder — explicit tail gap description (change
// platform-status-snapshots; spec recorder/session-tail).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/recorder/recorder_types.hpp>

namespace nexigen::recorder {

/// @brief Pinned size of `TailGap`.
inline constexpr std::size_t kTailGapSize = 40U;

/// @brief One gap reported by `SessionTail` (missing or corrupt span).
///
/// @note Spec `recorder/session-tail`, requirement "Tail validates CRCs and
///       reports gaps explicitly".
struct alignas(8) TailGap {
    std::uint32_t segment_seq{0};         ///< Segment sequence where the gap starts.
    std::uint32_t channel_id{0};          ///< Channel id, or 0 for a segment-wide gap.
    std::uint64_t offset{0};              ///< Byte offset of the gap inside the segment.
    std::uint64_t first_lost_sequence{0}; ///< First lost publisher sequence.
    std::uint64_t lost_count{0};          ///< Number of lost records/sequences.
    GapReason reason{GapReason::Unknown}; ///< Stored or detected gap reason.
    std::uint8_t reserved[6]{};           ///< Reserved; zero.

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming segment, channel, offset, lost range and reason.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<TailGap>, "TailGap must be trivially copyable");
static_assert(sizeof(TailGap) == kTailGapSize, "TailGap size is pinned");
static_assert(alignof(TailGap) == 8U, "TailGap must be 8-byte aligned");
static_assert(offsetof(TailGap, segment_seq) == 0U);
static_assert(offsetof(TailGap, channel_id) == 4U);
static_assert(offsetof(TailGap, offset) == 8U);
static_assert(offsetof(TailGap, first_lost_sequence) == 16U);
static_assert(offsetof(TailGap, lost_count) == 24U);
static_assert(offsetof(TailGap, reason) == 32U);
static_assert(offsetof(TailGap, reserved) == 34U);

/// @brief Free helper mirroring `TailGap::to_string`.
/// @param gap Gap to render.
/// @return Same text as `gap.to_string()`.
[[nodiscard]] inline std::string to_string(const TailGap& gap) {
    return gap.to_string();
}

/// @brief Serialize a tail gap to diagnostic JSON.
/// @param j Destination JSON value.
/// @param gap Gap to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const TailGap& gap);

/// @brief Parse a tail gap from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `gap` unchanged.
/// @param gap Destination gap.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, TailGap& gap) noexcept;

} // namespace nexigen::recorder

/// @brief `std::formatter` for `TailGap` (mandate 11).
template <> struct std::formatter<nexigen::recorder::TailGap> : std::formatter<std::string_view> {
    /// @brief Format the gap through its diagnostic member.
    template <class Ctx> auto format(const nexigen::recorder::TailGap& gap, Ctx& ctx) const {
        const std::string text = gap.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
