// nexigen::contracts — bounded SM status snapshot (change platform-status-snapshots;
// spec sm/status-snapshot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/contracts/sm_group_status.hpp>

namespace nexigen::contracts {

/// @brief Snapshot payload version.
inline constexpr std::uint16_t kSmStatusVersion = 1U;
/// @brief Maximum Function Group rows carried by one snapshot.
inline constexpr std::size_t kSmStatusMaxGroups = 256U;
/// @brief Pinned snapshot size.
inline constexpr std::size_t kSmStatusSnapshotSize = 18496U;
/// @brief Consumer stale limit since the last snapshot publication.
inline constexpr std::uint64_t kSmStatusTtlNs = 3000000000ULL;

/// @brief Bounded State Manager status snapshot published on
///        `Nexigen/<run_id>/SM/Status`.
///
/// One writer (the SM arbitration thread) publishes on transitions and at a
/// 1 Hz heartbeat. Fixed-size, trivially copyable, cache-line aligned.
///
/// @note Spec `sm/status-snapshot`, requirement "SM status snapshot vocabulary
///       and bounds".
struct alignas(64) SmStatusSnapshot {
    std::uint16_t version{kSmStatusVersion};    ///< Snapshot version.
    std::uint16_t group_count{0};               ///< Valid rows (<= 256).
    std::uint32_t reserved0{0};                 ///< Reserved; zero.
    core::AppId owner{};                        ///< SM application identity.
    std::uint64_t heartbeat_seq{0};             ///< Incremented publication sequence.
    std::uint64_t mono_ns{0};                   ///< `CLOCK_MONOTONIC_RAW` publication time.
    std::uint64_t reserved1{0};                 ///< Reserved; zero.
    std::uint64_t reserved2{0};                 ///< Reserved; zero.
    std::uint64_t reserved3{0};                 ///< Reserved; zero.
    SmGroupStatus groups[kSmStatusMaxGroups]{}; ///< Function Group rows.

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming owner, heartbeat, timestamp and every group.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SmStatusSnapshot>,
              "SmStatusSnapshot must be trivially copyable");
static_assert(core::concepts::Message<SmStatusSnapshot>, "SmStatusSnapshot must satisfy Message");
static_assert(sizeof(SmStatusSnapshot) == kSmStatusSnapshotSize, "SmStatusSnapshot size is pinned");
static_assert(alignof(SmStatusSnapshot) == 64U, "SmStatusSnapshot must be cache-line aligned");
static_assert(offsetof(SmStatusSnapshot, version) == 0U);
static_assert(offsetof(SmStatusSnapshot, group_count) == 2U);
static_assert(offsetof(SmStatusSnapshot, reserved0) == 4U);
static_assert(offsetof(SmStatusSnapshot, owner) == 8U);
static_assert(offsetof(SmStatusSnapshot, heartbeat_seq) == 24U);
static_assert(offsetof(SmStatusSnapshot, mono_ns) == 32U);
static_assert(offsetof(SmStatusSnapshot, groups) == 64U);

/// @brief Free helper mirroring `SmStatusSnapshot::to_string`.
/// @param snapshot Snapshot to render.
/// @return Same text as `snapshot.to_string()`.
[[nodiscard]] inline std::string to_string(const SmStatusSnapshot& snapshot) {
    return snapshot.to_string();
}

/// @brief Serialize a snapshot to diagnostic JSON.
/// @param j Destination JSON value.
/// @param snapshot Snapshot to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SmStatusSnapshot& snapshot);

/// @brief Parse a snapshot from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `snapshot` unchanged.
/// @param snapshot Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SmStatusSnapshot& snapshot) noexcept;

/// @brief Whether a snapshot is fresh within the 3 s TTL.
/// @param snapshot Snapshot to check.
/// @param now_mono_ns Current `CLOCK_MONOTONIC_RAW` instant.
/// @return `true` when `now_mono_ns` is not older than `kSmStatusTtlNs`.
[[nodiscard]] inline bool is_fresh(const SmStatusSnapshot& snapshot,
                                   std::uint64_t now_mono_ns) noexcept {
    return now_mono_ns >= snapshot.mono_ns && now_mono_ns - snapshot.mono_ns <= kSmStatusTtlNs;
}

} // namespace nexigen::contracts

/// @brief `std::formatter` for `SmStatusSnapshot` (mandate 11).
template <>
struct std::formatter<nexigen::contracts::SmStatusSnapshot> : std::formatter<std::string_view> {
    /// @brief Format the snapshot through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::contracts::SmStatusSnapshot& snapshot, Ctx& ctx) const {
        const std::string text = snapshot.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
