// nexigen::contracts — application lifecycle phase event payload (change
// platform-status-snapshots; spec app/application-phase).
//
// Fixed-size, trivially copyable event published by `Application` on the
// run-scoped `Nexigen/<run_id>/EM/State/<app>` channel. The EM consumes it only
// for reported phase/snapshot updates; it never changes EM-owned process
// lifecycle or restart policy.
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
#include <nexigen/core/app_id.hpp>
#include <nexigen/core/concepts/message_concept.hpp>

namespace nexigen::contracts {

/// @brief Version of `ApplicationLifecycleEvent` (no on-wire header, diagnostic).
inline constexpr std::uint16_t kApplicationLifecycleEventVersion = 1U;
/// @brief Capacity of the bounded application name.
inline constexpr std::size_t kApplicationLifecycleNameBytes = 32U;
/// @brief Capacity of the bounded failure/status detail.
inline constexpr std::size_t kApplicationLifecycleDetailBytes = 64U;

/// @brief One application phase report.
///
/// Carries the bounded application name, authoritative id, pid, phase,
/// monotonic sequence, `CLOCK_MONOTONIC_RAW` timestamp and bounded detail. It
/// is trivially copyable and fits an event-channel sample.
///
/// @note Spec `app/application-phase`, requirement "Application lifecycle
///       event payload".
struct alignas(64) ApplicationLifecycleEvent {
    char app[kApplicationLifecycleNameBytes]{};        ///< NUL-padded application name.
    core::AppId app_id{};                              ///< Canonical application identity.
    std::uint32_t pid{0};                              ///< Reporting process id.
    ApplicationPhase phase{ApplicationPhase::Created}; ///< Reported phase.
    std::uint8_t reserved0[3]{};                       ///< Reserved; zero.
    std::uint64_t sequence{0};                         ///< Per-application monotonic sequence.
    std::uint64_t mono_ns{0};                          ///< `CLOCK_MONOTONIC_RAW` timestamp.
    char detail[kApplicationLifecycleDetailBytes]{};   ///< NUL-padded bounded detail.
    std::uint8_t reserved1[56]{};                      ///< Reserved; zero.

    /// @brief Bounded view of the application name.
    /// @return View up to the first NUL or the buffer capacity.
    [[nodiscard]] std::string_view app_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(app) && app[n] != '\0') {
            ++n;
        }
        return std::string_view(app, n);
    }

    /// @brief Copy an application name into the fixed buffer (truncating).
    /// @param text Name to store; zero-fills the tail.
    void set_app(std::string_view text) noexcept {
        std::memset(app, 0, sizeof(app));
        const std::size_t n = text.size() < sizeof(app) ? text.size() : sizeof(app);
        if (n > 0U) {
            std::memcpy(app, text.data(), n);
        }
    }

    /// @brief Bounded view of the detail text.
    /// @return View up to the first NUL or the buffer capacity.
    [[nodiscard]] std::string_view detail_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(detail) && detail[n] != '\0') {
            ++n;
        }
        return std::string_view(detail, n);
    }

    /// @brief Copy detail text into the fixed buffer (truncating).
    /// @param text Detail to store; zero-fills the tail.
    void set_detail(std::string_view text) noexcept {
        std::memset(detail, 0, sizeof(detail));
        const std::size_t n = text.size() < sizeof(detail) ? text.size() : sizeof(detail);
        if (n > 0U) {
            std::memcpy(detail, text.data(), n);
        }
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming the application, id, phase, sequence, timestamp and detail.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

static_assert(std::is_trivially_copyable_v<ApplicationLifecycleEvent>,
              "ApplicationLifecycleEvent must be trivially copyable");
static_assert(core::concepts::Message<ApplicationLifecycleEvent>,
              "ApplicationLifecycleEvent must satisfy Message");
static_assert(sizeof(ApplicationLifecycleEvent) == 192U,
              "ApplicationLifecycleEvent layout is pinned");
static_assert(alignof(ApplicationLifecycleEvent) == 64U,
              "ApplicationLifecycleEvent must be cache-line aligned");
static_assert(offsetof(ApplicationLifecycleEvent, app) == 0U);
static_assert(offsetof(ApplicationLifecycleEvent, app_id) == 32U);
static_assert(offsetof(ApplicationLifecycleEvent, pid) == 48U);
static_assert(offsetof(ApplicationLifecycleEvent, phase) == 52U);
static_assert(offsetof(ApplicationLifecycleEvent, sequence) == 56U);
static_assert(offsetof(ApplicationLifecycleEvent, mono_ns) == 64U);
static_assert(offsetof(ApplicationLifecycleEvent, detail) == 72U);

/// @brief Free helper mirroring the member diagnostic.
/// @param event Event to render.
/// @return Same text as `event.to_string()`.
[[nodiscard]] inline std::string to_string(const ApplicationLifecycleEvent& event) {
    return event.to_string();
}

/// @brief Serialize an event to diagnostic JSON.
/// @param j Destination JSON value.
/// @param event Event to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const ApplicationLifecycleEvent& event);

/// @brief Parse an event from JSON without throwing.
///
/// Wrong-typed fields, overlong strings, or unknown phase names leave `event`
/// unchanged. Missing fields keep their previous value.
///
/// @param j Source JSON value.
/// @param event Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, ApplicationLifecycleEvent& event) noexcept;

} // namespace nexigen::contracts

/// @brief `std::formatter` for `ApplicationLifecycleEvent` (mandate 11).
template <>
struct std::formatter<nexigen::contracts::ApplicationLifecycleEvent>
    : std::formatter<std::string_view> {
    /// @brief Format the event via its diagnostic member.
    /// @tparam Ctx Format context type.
    /// @param event Event to render.
    /// @param ctx Format context.
    /// @return Context output iterator.
    template <class Ctx>
    auto format(const nexigen::contracts::ApplicationLifecycleEvent& event, Ctx& ctx) const {
        const std::string text = event.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
