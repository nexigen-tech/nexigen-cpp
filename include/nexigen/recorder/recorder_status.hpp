// nexigen::recorder — fixed POD status snapshot published on the shared
// recorder status service and used by fail-open telemetry spools.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/recorder/recorder_state.hpp>

namespace nexigen::recorder {

/// @brief Wire/storage version of `RecorderStatus`.
inline constexpr std::uint16_t kRecorderStatusVersion = 1U;
/// @brief Capacity of the fixed session-id buffer in `RecorderStatus`.
inline constexpr std::size_t kRecorderSessionIdBytes = 64U;

/// @brief Fixed-layout recorder status snapshot (`core::Message`).
///
/// Carries the recorder state, session id, heartbeat sequence, stream mask,
/// counters and time-base attachment flag. Trivially copyable so it travels
/// through shared memory and JSON without references.
///
/// @note Spec `recorder/telemetry-capture`, requirement "Recorder status
///       vocabulary and serialization".
struct alignas(8) RecorderStatus {
    std::uint16_t version{kRecorderStatusVersion}; ///< Wire/storage version.
    RecorderState state{RecorderState::Starting};  ///< Current state.
    std::uint8_t reserved0{0};                     ///< Padding/reserved.
    std::uint32_t reserved1{0};                    ///< Padding/reserved.
    char session_id[kRecorderSessionIdBytes]{};    ///< NUL-padded session id.
    std::uint64_t heartbeat_seq{0};                ///< Monotonic heartbeat sequence.
    std::uint64_t started_mono_ns{0};              ///< Recorder start time (monotonic ns).
    std::uint64_t stream_mask{0};                  ///< Enabled streams bit mask.
    std::uint64_t records_written{0};              ///< Records written count.
    std::uint64_t duplicates_skipped{0};           ///< Duplicate frames skipped count.
    std::uint64_t gaps_written{0};                 ///< Gap markers written count.
    std::uint64_t io_errors{0};                    ///< I/O error count.
    bool time_base_attached{false};                ///< Time-base attach state.
    std::uint8_t reserved2[7]{};                   ///< Padding to 8-byte alignment.

    /// @brief Session id as a bounded text view.
    [[nodiscard]] std::string_view session_id_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(session_id) && session_id[n] != '\0') {
            ++n;
        }
        return std::string_view(session_id, n);
    }

    /// @brief Copy a session id into the fixed zero-filled buffer.
    void set_session_id(std::string_view id) noexcept {
        std::memset(session_id, 0, sizeof(session_id));
        const std::size_t take = id.size() < sizeof(session_id) ? id.size() : sizeof(session_id);
        if (take > 0U) {
            std::memcpy(session_id, id.data(), take);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(RecorderStatus) == 136U, "RecorderStatus layout is pinned");
static_assert(alignof(RecorderStatus) == 8U, "RecorderStatus must be 8-byte aligned");
static_assert(std::is_trivially_copyable_v<RecorderStatus>,
              "RecorderStatus must remain trivially copyable");

/// @brief Free `to_string` helper mirroring the member.
[[nodiscard]] std::string to_string(const RecorderStatus& status);

/// @brief ADL JSON writer for a recorder status snapshot.
void to_json(nlohmann::json& j, const RecorderStatus& status);

/// @brief Hostile-input-safe JSON reader; `status` is replaced only on a valid object.
void from_json(const nlohmann::json& j, RecorderStatus& status) noexcept;

} // namespace nexigen::recorder

/// @brief `std::formatter` for `RecorderStatus`.
template <>
struct std::formatter<nexigen::recorder::RecorderStatus> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::recorder::RecorderStatus& status, Ctx& ctx) const {
        const std::string text = status.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
