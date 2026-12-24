// nexigen::recorder — bounded live tail status (change platform-status-snapshots;
// spec recorder/session-tail).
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

namespace nexigen::recorder {

/// @brief Capacity of the bounded session-id buffer.
inline constexpr std::size_t kSessionTailSessionIdBytes = 64U;
/// @brief Pinned size of `SessionTailStatus`.
inline constexpr std::size_t kSessionTailStatusSize = 128U;
/// @brief Status flag: the session closed cleanly.
inline constexpr std::uint32_t kSessionTailFlagClosed = 0x01U;
/// @brief Status flag: corrupt data was encountered.
inline constexpr std::uint32_t kSessionTailFlagCorrupt = 0x02U;
/// @brief Status flag: session directory/segment is unavailable.
inline constexpr std::uint32_t kSessionTailFlagUnavailable = 0x04U;
/// @brief Status flag: the active segment reached its end.
inline constexpr std::uint32_t kSessionTailFlagEndReached = 0x08U;

/// @brief Status/diagnostic snapshot of one `SessionTail`.
///
/// @note Spec `recorder/session-tail`, requirement "Session tail types and
///       bounds".
struct alignas(64) SessionTailStatus {
    char session_id[kSessionTailSessionIdBytes]{}; ///< NUL-padded session id.
    std::uint32_t current_segment_seq{0};          ///< Active segment sequence.
    std::uint32_t flags{0};                        ///< Closed/corrupt/unavailable/end flags.
    std::uint64_t records_emitted{0};              ///< Records emitted so far.
    std::uint64_t gaps_emitted{0};                 ///< Gaps emitted so far.
    std::uint64_t bytes_read{0};                   ///< Bytes read from segment files.
    std::uint64_t last_commit_mono_ns{0};          ///< Last consumed record commit time.
    std::uint64_t pending_tail_bytes{0};           ///< Buffered incomplete tail bytes.
    std::uint64_t polls{0};                        ///< Completed poll calls.
    std::uint64_t reserved{0};                     ///< Reserved; zero.

    /// @brief Bounded view of the session id.
    /// @return Text up to the first NUL or capacity.
    [[nodiscard]] std::string_view session_id_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(session_id) && session_id[n] != '\0') {
            ++n;
        }
        return std::string_view(session_id, n);
    }

    /// @brief Copy the session id into the fixed buffer (truncating).
    /// @param text Session id to store.
    void set_session_id(std::string_view text) noexcept {
        std::memset(session_id, 0, sizeof(session_id));
        const std::size_t n = text.size() < sizeof(session_id) ? text.size() : sizeof(session_id);
        if (n > 0U) {
            std::memcpy(session_id, text.data(), n);
        }
    }

    /// @brief Whether the closed flag is set.
    [[nodiscard]] bool closed() const noexcept { return (flags & kSessionTailFlagClosed) != 0U; }
    /// @brief Whether the corrupt flag is set.
    [[nodiscard]] bool corrupt() const noexcept { return (flags & kSessionTailFlagCorrupt) != 0U; }
    /// @brief Whether the unavailable flag is set.
    [[nodiscard]] bool unavailable() const noexcept {
        return (flags & kSessionTailFlagUnavailable) != 0U;
    }
    /// @brief Whether the end-reached flag is set.
    [[nodiscard]] bool end_reached() const noexcept {
        return (flags & kSessionTailFlagEndReached) != 0U;
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming session, segment, flags and counters.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SessionTailStatus>,
              "SessionTailStatus must be trivially copyable");
static_assert(core::concepts::Message<SessionTailStatus>, "SessionTailStatus must satisfy Message");
static_assert(sizeof(SessionTailStatus) == kSessionTailStatusSize,
              "SessionTailStatus size is pinned");
static_assert(alignof(SessionTailStatus) == 64U, "SessionTailStatus must be cache-line aligned");
static_assert(offsetof(SessionTailStatus, session_id) == 0U);
static_assert(offsetof(SessionTailStatus, current_segment_seq) == 64U);
static_assert(offsetof(SessionTailStatus, flags) == 68U);
static_assert(offsetof(SessionTailStatus, records_emitted) == 72U);
static_assert(offsetof(SessionTailStatus, gaps_emitted) == 80U);
static_assert(offsetof(SessionTailStatus, bytes_read) == 88U);
static_assert(offsetof(SessionTailStatus, last_commit_mono_ns) == 96U);
static_assert(offsetof(SessionTailStatus, pending_tail_bytes) == 104U);
static_assert(offsetof(SessionTailStatus, polls) == 112U);
static_assert(offsetof(SessionTailStatus, reserved) == 120U);

/// @brief Free helper mirroring `SessionTailStatus::to_string`.
[[nodiscard]] inline std::string to_string(const SessionTailStatus& status) {
    return status.to_string();
}

/// @brief Serialize a tail status to diagnostic JSON.
/// @param j Destination JSON value.
/// @param status Status to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SessionTailStatus& status);

/// @brief Parse a tail status from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `status` unchanged.
/// @param status Destination status.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SessionTailStatus& status) noexcept;

} // namespace nexigen::recorder

/// @brief `std::formatter` for `SessionTailStatus` (mandate 11).
template <>
struct std::formatter<nexigen::recorder::SessionTailStatus> : std::formatter<std::string_view> {
    /// @brief Format the status through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::recorder::SessionTailStatus& status, Ctx& ctx) const {
        const std::string text = status.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
