// nexigen::exec — one application entry of the run-scoped EM status snapshot
// (change platform-status-snapshots; spec exec/suite-status-snapshot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/contracts/application_phase.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/exec/process/process_lifecycle.hpp>

namespace nexigen::exec {

/// @brief Version of the suite status snapshot payload.
inline constexpr std::uint16_t kSuiteStatusVersion = 1U;
/// @brief Maximum application entries carried by one snapshot.
inline constexpr std::size_t kMaxSuiteStatusApps = 256U;
/// @brief Capacity of the bounded display name buffers.
inline constexpr std::size_t kSuiteStatusNameBytes = 32U;
/// @brief Capacity of the run-id buffer in the snapshot.
inline constexpr std::size_t kSuiteStatusRunIdBytes = 64U;
/// @brief Pinned size of one `SuiteStatusApp` entry.
inline constexpr std::size_t kSuiteStatusAppSize = 128U;
/// @brief Entry flag bit: a phase was reported by the application.
inline constexpr std::uint8_t kSuiteStatusFlagPhaseReported = 0x01U;

/// @brief One application row in the EM status snapshot.
///
/// Fixed-size, trivially copyable and cache-line-friendly: bounded names plus
/// identity, pid/start ticks, EM lifecycle/state, reported phase, attempt,
/// restart usage and lifecycle/phase timestamps.
///
/// @note Spec `exec/suite-status-snapshot`, requirement "Suite status snapshot
///       vocabulary and bounds".
struct alignas(8) SuiteStatusApp {
    char app[kSuiteStatusNameBytes]{};      ///< NUL-padded display name.
    char instance[kSuiteStatusNameBytes]{}; ///< NUL-padded instance name.
    core::AppId app_id{};                   ///< Authoritative application identity.
    std::uint32_t pid{0};                   ///< Launched pid (0 when absent).
    std::uint32_t attempt{0};               ///< 1-based attempt number.
    std::uint32_t restarts_used{0};         ///< Restarts consumed.
    ProcessLifecycleState lifecycle{ProcessLifecycleState::Running};           ///< EM lifecycle.
    nexigen::contracts::AppState state{nexigen::contracts::AppState::Unknown}; ///< App state.
    contracts::ApplicationPhase phase{contracts::ApplicationPhase::Created};   ///< Reported phase.
    std::uint8_t flags{0};                ///< Bit 0: phase reported; rest reserved.
    std::uint64_t start_ticks{0};         ///< `/proc/<pid>/stat` starttime.
    std::uint64_t last_change_mono_ns{0}; ///< Last EM lifecycle/state change.
    std::uint64_t last_phase_mono_ns{0};  ///< Last accepted phase timestamp.
    std::uint64_t reserved{0};            ///< Reserved; zero.

    /// @brief Bounded view of the application name.
    /// @return Text up to the first NUL or the buffer capacity.
    [[nodiscard]] std::string_view app_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(app) && app[n] != '\0') {
            ++n;
        }
        return std::string_view(app, n);
    }

    /// @brief Copy the application name into the fixed buffer (truncating).
    /// @param text Name to store.
    void set_app(std::string_view text) noexcept {
        std::memset(app, 0, sizeof(app));
        const std::size_t n = text.size() < sizeof(app) ? text.size() : sizeof(app);
        if (n > 0U) {
            std::memcpy(app, text.data(), n);
        }
    }

    /// @brief Bounded view of the instance name.
    /// @return Text up to the first NUL or the buffer capacity.
    [[nodiscard]] std::string_view instance_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(instance) && instance[n] != '\0') {
            ++n;
        }
        return std::string_view(instance, n);
    }

    /// @brief Copy the instance name into the fixed buffer (truncating).
    /// @param text Instance to store.
    void set_instance(std::string_view text) noexcept {
        std::memset(instance, 0, sizeof(instance));
        const std::size_t n = text.size() < sizeof(instance) ? text.size() : sizeof(instance);
        if (n > 0U) {
            std::memcpy(instance, text.data(), n);
        }
    }

    /// @brief Whether the phase was reported by the application.
    /// @return `true` when bit 0 is set.
    [[nodiscard]] bool phase_reported() const noexcept {
        return (flags & kSuiteStatusFlagPhaseReported) != 0U;
    }

    /// @brief Set or clear the phase-reported flag.
    /// @param value New flag value.
    void set_phase_reported(bool value) noexcept {
        if (value) {
            flags |= kSuiteStatusFlagPhaseReported;
        } else {
            flags &= static_cast<std::uint8_t>(~kSuiteStatusFlagPhaseReported);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming application, id, lifecycle, state, phase and counters.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<SuiteStatusApp>,
              "SuiteStatusApp must be trivially copyable");
static_assert(core::concepts::Message<SuiteStatusApp>, "SuiteStatusApp must satisfy Message");
static_assert(sizeof(SuiteStatusApp) == kSuiteStatusAppSize, "SuiteStatusApp size is pinned");
static_assert(alignof(SuiteStatusApp) == 8U, "SuiteStatusApp must be 8-byte aligned");
static_assert(offsetof(SuiteStatusApp, app) == 0U);
static_assert(offsetof(SuiteStatusApp, instance) == 32U);
static_assert(offsetof(SuiteStatusApp, app_id) == 64U);
static_assert(offsetof(SuiteStatusApp, pid) == 80U);
static_assert(offsetof(SuiteStatusApp, attempt) == 84U);
static_assert(offsetof(SuiteStatusApp, restarts_used) == 88U);
static_assert(offsetof(SuiteStatusApp, lifecycle) == 92U);
static_assert(offsetof(SuiteStatusApp, state) == 93U);
static_assert(offsetof(SuiteStatusApp, phase) == 94U);
static_assert(offsetof(SuiteStatusApp, flags) == 95U);
static_assert(offsetof(SuiteStatusApp, start_ticks) == 96U);
static_assert(offsetof(SuiteStatusApp, last_change_mono_ns) == 104U);
static_assert(offsetof(SuiteStatusApp, last_phase_mono_ns) == 112U);
static_assert(offsetof(SuiteStatusApp, reserved) == 120U);

/// @brief Free helper mirroring `SuiteStatusApp::to_string`.
/// @param app Entry to render.
/// @return Same text as `app.to_string()`.
[[nodiscard]] inline std::string to_string(const SuiteStatusApp& app) {
    return app.to_string();
}

/// @brief Serialize one entry to diagnostic JSON.
/// @param j Destination JSON value.
/// @param app Entry to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SuiteStatusApp& app);

/// @brief Parse one entry from JSON without throwing.
///
/// Hostile or wrong-typed input, an out-of-range enum name or an overlong name
/// leaves `app` unchanged.
///
/// @param j Source JSON value.
/// @param app Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SuiteStatusApp& app) noexcept;

} // namespace nexigen::exec

/// @brief `std::formatter` for `SuiteStatusApp` (mandate 11).
template <>
struct std::formatter<nexigen::exec::SuiteStatusApp> : std::formatter<std::string_view> {
    /// @brief Format the entry through its diagnostic member.
    /// @tparam Ctx Format context type.
    /// @param app Entry to render.
    /// @param ctx Format context.
    /// @return Context output iterator.
    template <class Ctx> auto format(const nexigen::exec::SuiteStatusApp& app, Ctx& ctx) const {
        const std::string text = app.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
