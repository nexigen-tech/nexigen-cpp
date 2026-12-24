// nexigen::exec — bounded execution-manager suite status snapshot (change
// platform-status-snapshots; spec exec/suite-status-snapshot).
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
#include <nexigen/exec/suite/suite_state.hpp>
#include <nexigen/exec/suite/suite_status_app.hpp>

namespace nexigen::exec {

/// @brief Pinned size of `SuiteStatusSnapshot`.
inline constexpr std::size_t kSuiteStatusSnapshotSize = 32896U;
/// @brief Consumer stale limit since the last snapshot publication.
inline constexpr std::uint64_t kSuiteStatusTtlNs = 3000000000ULL;

/// @brief Bounded EM status snapshot published on `Nexigen/<run_id>/EM/Status`.
///
/// One writer (the EM control thread) builds and sets this immutable value on
/// transitions and a 1 Hz heartbeat. The snapshot is fixed-size and includes
/// the EM identity, run id, pid/start ticks, suite state, heartbeat sequence,
/// monotonic-raw timestamp and at most 256 application rows.
///
/// @note Spec `exec/suite-status-snapshot`, requirement "Suite status snapshot
///       vocabulary and bounds".
struct alignas(64) SuiteStatusSnapshot {
    std::uint16_t version{kSuiteStatusVersion};  ///< Snapshot version.
    std::uint16_t app_count{0};                  ///< Number of valid rows (<= 256).
    std::uint32_t reserved0{0};                  ///< Reserved; zero.
    core::AppId owner{};                         ///< Resolved EM application id.
    char run_id[kSuiteStatusRunIdBytes]{};       ///< NUL-padded suite run id.
    std::uint32_t pid{0};                        ///< EM process id.
    SuiteState suite_state{SuiteState::Unknown}; ///< Aggregate suite state.
    std::uint8_t reserved1[3]{};                 ///< Reserved; zero.
    std::uint64_t start_ticks{0};                ///< EM `/proc/<pid>/stat` starttime.
    std::uint64_t heartbeat_seq{0};              ///< Incremented publication sequence.
    std::uint64_t mono_ns{0};                    ///< `CLOCK_MONOTONIC_RAW` publication time.
    std::uint64_t reserved2{0};                  ///< Reserved; zero.
    SuiteStatusApp apps[kMaxSuiteStatusApps]{};  ///< Bounded application rows.

    /// @brief Bounded view of the run id.
    /// @return Text up to the first NUL or the buffer capacity.
    [[nodiscard]] std::string_view run_id_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(run_id) && run_id[n] != '\0') {
            ++n;
        }
        return std::string_view(run_id, n);
    }

    /// @brief Copy the run id into the fixed buffer (truncating).
    /// @param text Run id to store.
    void set_run_id(std::string_view text) noexcept {
        std::memset(run_id, 0, sizeof(run_id));
        const std::size_t n = text.size() < sizeof(run_id) ? text.size() : sizeof(run_id);
        if (n > 0U) {
            std::memcpy(run_id, text.data(), n);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming owner, run, suite state, heartbeat and applications.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SuiteStatusSnapshot>,
              "SuiteStatusSnapshot must be trivially copyable");
static_assert(core::concepts::Message<SuiteStatusSnapshot>,
              "SuiteStatusSnapshot must satisfy Message");
static_assert(sizeof(SuiteStatusSnapshot) == kSuiteStatusSnapshotSize,
              "SuiteStatusSnapshot size is pinned");
static_assert(alignof(SuiteStatusSnapshot) == 64U,
              "SuiteStatusSnapshot must be cache-line aligned");
static_assert(offsetof(SuiteStatusSnapshot, version) == 0U);
static_assert(offsetof(SuiteStatusSnapshot, app_count) == 2U);
static_assert(offsetof(SuiteStatusSnapshot, reserved0) == 4U);
static_assert(offsetof(SuiteStatusSnapshot, owner) == 8U);
static_assert(offsetof(SuiteStatusSnapshot, run_id) == 24U);
static_assert(offsetof(SuiteStatusSnapshot, pid) == 88U);
static_assert(offsetof(SuiteStatusSnapshot, suite_state) == 92U);
static_assert(offsetof(SuiteStatusSnapshot, start_ticks) == 96U);
static_assert(offsetof(SuiteStatusSnapshot, heartbeat_seq) == 104U);
static_assert(offsetof(SuiteStatusSnapshot, mono_ns) == 112U);
static_assert(offsetof(SuiteStatusSnapshot, reserved2) == 120U);
static_assert(offsetof(SuiteStatusSnapshot, apps) == 128U);

/// @brief Free helper mirroring `SuiteStatusSnapshot::to_string`.
/// @param snapshot Snapshot to render.
/// @return Same text as `snapshot.to_string()`.
[[nodiscard]] inline std::string to_string(const SuiteStatusSnapshot& snapshot) {
    return snapshot.to_string();
}

/// @brief Serialize a snapshot to diagnostic JSON.
/// @param j Destination JSON value.
/// @param snapshot Snapshot to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SuiteStatusSnapshot& snapshot);

/// @brief Parse a snapshot from JSON without throwing.
///
/// Hostile or wrong-typed input, an out-of-range enum name, an overlong run id,
/// or more than 256 entries leaves `snapshot` unchanged.
///
/// @param j Source JSON value.
/// @param snapshot Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SuiteStatusSnapshot& snapshot) noexcept;

/// @brief Whether a snapshot is fresh within the 3 s TTL.
[[nodiscard]] inline bool is_fresh(const SuiteStatusSnapshot& snapshot,
                                   std::uint64_t now_mono_ns) noexcept {
    return now_mono_ns >= snapshot.mono_ns && now_mono_ns - snapshot.mono_ns <= kSuiteStatusTtlNs;
}

} // namespace nexigen::exec

/// @brief `std::formatter` for `SuiteStatusSnapshot` (mandate 11).
template <>
struct std::formatter<nexigen::exec::SuiteStatusSnapshot> : std::formatter<std::string_view> {
    /// @brief Format the snapshot through its diagnostic member.
    /// @tparam Ctx Format context type.
    /// @param snapshot Snapshot to render.
    /// @param ctx Format context.
    /// @return Context output iterator.
    template <class Ctx>
    auto format(const nexigen::exec::SuiteStatusSnapshot& snapshot, Ctx& ctx) const {
        const std::string text = snapshot.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
