// nexigen::phm — bounded PHM status snapshot (change platform-status-snapshots;
// spec phm/status-snapshot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/phm/phm_process_status.hpp>
#include <nexigen/phm/watchdog_state.hpp>

namespace nexigen::phm {

/// @brief Snapshot payload version.
inline constexpr std::uint16_t kPhmStatusVersion = 1U;
/// @brief Maximum process rows carried by one snapshot.
inline constexpr std::size_t kPhmStatusMaxProcesses = 256U;
/// @brief Pinned snapshot size.
inline constexpr std::size_t kPhmStatusSnapshotSize = 24640U;
/// @brief Consumer stale limit since the last snapshot publication.
inline constexpr std::uint64_t kPhmStatusTtlNs = 3000000000ULL;
/// @brief Snapshot flag bit: process rows were truncated beyond the capacity.
inline constexpr std::uint8_t kPhmStatusFlagTruncated = 0x01U;

/// @brief Bounded PHM status snapshot published on `Nexigen/<run_id>/PHM/Status`.
///
/// One monitoring thread owns the value and publishes on transitions and at a
/// 1 Hz heartbeat. Fixed-size, trivially copyable, cache-line aligned.
///
/// @note Spec `phm/status-snapshot`, requirement "PHM status snapshot
///       vocabulary and bounds".
struct alignas(64) PhmStatusSnapshot {
    std::uint16_t version{kPhmStatusVersion};              ///< Snapshot version.
    std::uint16_t process_count{0};                        ///< Valid rows (<= 256).
    WatchdogState watchdog_state{WatchdogState::Disabled}; ///< Watchdog state.
    std::uint8_t flags{0};                                 ///< Bit 0 truncated; rest reserved.
    std::uint16_t reserved0{0};                            ///< Reserved; zero.
    core::AppId owner{};                                   ///< Resolved PHM identity.
    std::uint64_t heartbeat_seq{0};                        ///< Incremented publication sequence.
    std::uint64_t mono_ns{0};               ///< `CLOCK_MONOTONIC_RAW` publication time.
    std::uint64_t watchdog_feeds_total{0};  ///< Cumulative watchdog feeds.
    std::uint64_t last_watchdog_mono_ns{0}; ///< Last watchdog feed/observation time.
    std::uint64_t reserved1{0};             ///< Reserved; zero.
    PhmProcessStatus processes[kPhmStatusMaxProcesses]{}; ///< Process rows.

    /// @brief Whether rows were truncated.
    /// @return `true` when bit 0 is set.
    [[nodiscard]] bool truncated() const noexcept {
        return (flags & kPhmStatusFlagTruncated) != 0U;
    }

    /// @brief Set or clear the truncation flag.
    /// @param value New flag value.
    void set_truncated(bool value) noexcept {
        if (value) {
            flags |= kPhmStatusFlagTruncated;
        } else {
            flags &= static_cast<std::uint8_t>(~kPhmStatusFlagTruncated);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming owner, watchdog, heartbeat and every process row.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<PhmStatusSnapshot>,
              "PhmStatusSnapshot must be trivially copyable");
static_assert(core::concepts::Message<PhmStatusSnapshot>, "PhmStatusSnapshot must satisfy Message");
static_assert(sizeof(PhmStatusSnapshot) == kPhmStatusSnapshotSize,
              "PhmStatusSnapshot size is pinned");
static_assert(alignof(PhmStatusSnapshot) == 64U, "PhmStatusSnapshot must be cache-line aligned");
static_assert(offsetof(PhmStatusSnapshot, version) == 0U);
static_assert(offsetof(PhmStatusSnapshot, process_count) == 2U);
static_assert(offsetof(PhmStatusSnapshot, watchdog_state) == 4U);
static_assert(offsetof(PhmStatusSnapshot, flags) == 5U);
static_assert(offsetof(PhmStatusSnapshot, owner) == 8U);
static_assert(offsetof(PhmStatusSnapshot, heartbeat_seq) == 24U);
static_assert(offsetof(PhmStatusSnapshot, mono_ns) == 32U);
static_assert(offsetof(PhmStatusSnapshot, watchdog_feeds_total) == 40U);
static_assert(offsetof(PhmStatusSnapshot, last_watchdog_mono_ns) == 48U);
static_assert(offsetof(PhmStatusSnapshot, reserved1) == 56U);
static_assert(offsetof(PhmStatusSnapshot, processes) == 64U);

/// @brief Free helper mirroring `PhmStatusSnapshot::to_string`.
/// @param snapshot Snapshot to render.
/// @return Same text as `snapshot.to_string()`.
[[nodiscard]] inline std::string to_string(const PhmStatusSnapshot& snapshot) {
    return snapshot.to_string();
}

/// @brief Serialize a snapshot to diagnostic JSON.
/// @param j Destination JSON value.
/// @param snapshot Snapshot to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const PhmStatusSnapshot& snapshot);

/// @brief Parse a snapshot from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `snapshot` unchanged.
/// @param snapshot Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, PhmStatusSnapshot& snapshot) noexcept;

/// @brief Whether a snapshot is fresh within the 3 s TTL.
[[nodiscard]] inline bool is_fresh(const PhmStatusSnapshot& snapshot,
                                   std::uint64_t now_mono_ns) noexcept {
    return now_mono_ns >= snapshot.mono_ns && now_mono_ns - snapshot.mono_ns <= kPhmStatusTtlNs;
}

} // namespace nexigen::phm

/// @brief `std::formatter` for `PhmStatusSnapshot` (mandate 11).
template <>
struct std::formatter<nexigen::phm::PhmStatusSnapshot> : std::formatter<std::string_view> {
    /// @brief Format the snapshot through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::phm::PhmStatusSnapshot& snapshot, Ctx& ctx) const {
        const std::string text = snapshot.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
