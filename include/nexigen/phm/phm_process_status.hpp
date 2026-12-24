// nexigen::phm — one process row of the PHM status snapshot (change
// platform-status-snapshots; spec phm/status-snapshot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/phm/fault_kind.hpp>
#include <nexigen/phm/health_state.hpp>
#include <nexigen/phm/supervision_status.hpp>

namespace nexigen::phm {

/// @brief Capacity of the bounded process-name buffer.
inline constexpr std::size_t kPhmStatusNameBytes = 32U;
/// @brief Pinned size of one `PhmProcessStatus` row.
inline constexpr std::size_t kPhmProcessStatusSize = 96U;
/// @brief Row flag bit: a fault timestamp/kind is present.
inline constexpr std::uint8_t kPhmProcessFlagHasFault = 0x01U;
/// @brief Row flag bit: a recovery timestamp/action is present.
inline constexpr std::uint8_t kPhmProcessFlagHasRecovery = 0x02U;

/// @brief One supervised process row of the PHM status snapshot.
///
/// Fixed-size and trivially copyable; carries supervision, health, claim,
/// suspension, checkpoint freshness, fault/recovery and watchdog metadata.
///
/// @note Spec `phm/status-snapshot`, requirement "PHM status snapshot
///       vocabulary and bounds".
struct alignas(8) PhmProcessStatus {
    char name[kPhmStatusNameBytes]{};                     ///< NUL-padded process name.
    SupervisionStatus supervision{SupervisionStatus::Ok}; ///< Aggregated supervision status.
    HealthState health{HealthState::Ok};                  ///< Last reported health state.
    std::uint8_t health_reported{0};                      ///< 1 when a health report arrived.
    std::uint8_t claim_required{0};                       ///< 1 when manifest requires a claim.
    std::uint8_t claim_verified{0};                       ///< 1 while claim is verified.
    std::uint8_t suspended{0};                     ///< 1 while EM reports terminating/terminated.
    std::uint8_t has_checkpoint{0};                ///< 1 after an accepted checkpoint.
    std::uint8_t flags{0};                         ///< Bit 0 fault; bit 1 recovery.
    std::uint32_t last_checkpoint_id{0};           ///< Last accepted checkpoint id.
    std::uint32_t reserved0{0};                    ///< Reserved; zero.
    std::uint64_t checkpoints_accepted_total{0};   ///< Cumulative accepted count.
    std::uint64_t last_checkpoint_mono_ns{0};      ///< Last accepted checkpoint time.
    std::uint64_t last_fault_mono_ns{0};           ///< Last fault time.
    std::uint64_t last_recovery_mono_ns{0};        ///< Last recovery time.
    FaultKind last_fault{FaultKind::AliveFailure}; ///< Last fault kind.
    nexigen::contracts::RecoveryAction last_recovery{
        nexigen::contracts::RecoveryAction::RestartProcess}; ///< Last recovery action.
    std::uint8_t reserved1[6]{};                             ///< Reserved; zero.
    std::uint64_t last_watchdog_mono_ns{0};                  ///< Last watchdog observation.

    /// @brief Bounded view of the process name.
    /// @return Text up to the first NUL or capacity.
    [[nodiscard]] std::string_view name_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(name) && name[n] != '\0') {
            ++n;
        }
        return std::string_view(name, n);
    }

    /// @brief Copy a process name into the fixed buffer (truncating).
    /// @param text Name to store.
    void set_name(std::string_view text) noexcept {
        std::memset(name, 0, sizeof(name));
        const std::size_t n = text.size() < sizeof(name) ? text.size() : sizeof(name);
        if (n > 0U) {
            std::memcpy(name, text.data(), n);
        }
    }

    /// @brief Whether the fault flag is set.
    /// @return `true` when bit 0 is set.
    [[nodiscard]] bool has_fault() const noexcept {
        return (flags & kPhmProcessFlagHasFault) != 0U;
    }

    /// @brief Whether the recovery flag is set.
    /// @return `true` when bit 1 is set.
    [[nodiscard]] bool has_recovery() const noexcept {
        return (flags & kPhmProcessFlagHasRecovery) != 0U;
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming process, supervision, health, claim, freshness and watchdog.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<PhmProcessStatus>,
              "PhmProcessStatus must be trivially copyable");
static_assert(core::concepts::Message<PhmProcessStatus>, "PhmProcessStatus must satisfy Message");
static_assert(sizeof(PhmProcessStatus) == kPhmProcessStatusSize, "PhmProcessStatus size is pinned");
static_assert(alignof(PhmProcessStatus) == 8U, "PhmProcessStatus must be 8-byte aligned");
static_assert(offsetof(PhmProcessStatus, name) == 0U);
static_assert(offsetof(PhmProcessStatus, supervision) == 32U);
static_assert(offsetof(PhmProcessStatus, health) == 33U);
static_assert(offsetof(PhmProcessStatus, health_reported) == 34U);
static_assert(offsetof(PhmProcessStatus, claim_required) == 35U);
static_assert(offsetof(PhmProcessStatus, claim_verified) == 36U);
static_assert(offsetof(PhmProcessStatus, suspended) == 37U);
static_assert(offsetof(PhmProcessStatus, has_checkpoint) == 38U);
static_assert(offsetof(PhmProcessStatus, flags) == 39U);
static_assert(offsetof(PhmProcessStatus, last_checkpoint_id) == 40U);
static_assert(offsetof(PhmProcessStatus, checkpoints_accepted_total) == 48U);
static_assert(offsetof(PhmProcessStatus, last_checkpoint_mono_ns) == 56U);
static_assert(offsetof(PhmProcessStatus, last_fault_mono_ns) == 64U);
static_assert(offsetof(PhmProcessStatus, last_recovery_mono_ns) == 72U);
static_assert(offsetof(PhmProcessStatus, last_fault) == 80U);
static_assert(offsetof(PhmProcessStatus, last_recovery) == 81U);
static_assert(offsetof(PhmProcessStatus, last_watchdog_mono_ns) == 88U);

/// @brief Free helper mirroring `PhmProcessStatus::to_string`.
/// @param process Row to render.
/// @return Same text as `process.to_string()`.
[[nodiscard]] inline std::string to_string(const PhmProcessStatus& process) {
    return process.to_string();
}

/// @brief Serialize one process row to diagnostic JSON.
/// @param j Destination JSON value.
/// @param process Row to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const PhmProcessStatus& process);

/// @brief Parse one process row from JSON without throwing.
/// @param j Source JSON value; hostile input leaves `process` unchanged.
/// @param process Destination row.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, PhmProcessStatus& process) noexcept;

} // namespace nexigen::phm

/// @brief `std::formatter` for `PhmProcessStatus` (mandate 11).
template <>
struct std::formatter<nexigen::phm::PhmProcessStatus> : std::formatter<std::string_view> {
    /// @brief Format the row through its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::phm::PhmProcessStatus& process, Ctx& ctx) const {
        const std::string text = process.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
