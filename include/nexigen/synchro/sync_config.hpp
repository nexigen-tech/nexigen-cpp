// nexigen::synchro — generator configuration
// (change add-synchro-event-sync; spec synchro/generator).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/synchro/past_target_policy.hpp>
#include <nexigen/synchro/start_mode.hpp>

// nexigen::synchro — start policy
// (change add-synchro-event-sync; spec synchro/protocol).

namespace nexigen::synchro {

/// @brief How a generator resolves the instant of its first cycle.
///
/// The policy separates the mode from target alignment and from past-target
/// behaviour so `start_at()` can reuse the same value with a one-shot target.
///
/// @note Spec `synchro/protocol`, requirement "Start policy".
struct StartPolicy {
    StartMode mode{StartMode::NextCycle}; ///< Next boundary or explicit target.
    std::uint64_t target_time_ns{0};      ///< Raw-monotonic target for `AtTarget`.
    bool align_target_to_cycle{true};     ///< Snap a future target to the cycle grid.
    PastTargetPolicy past_target{PastTargetPolicy::Reject}; ///< Past-target behaviour.

    /// @brief Validate the mode and past-target vocabulary.
    /// @return Empty status, or `InvalidArgument` for an out-of-vocabulary value.
    /// @note Spec `synchro/protocol`, requirement "Start policy".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable policy summary.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Serialize a start policy to diagnostic JSON.
/// @param j Destination JSON object.
/// @param policy Policy to serialize.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const StartPolicy& policy);

/// @brief Parse a start policy from JSON, strictly non-throwing.
/// @param j Source JSON object.
/// @param policy Destination, fields updated independently.
/// @note Mandate 10; cold path only.
void from_json(const nlohmann::json& j, StartPolicy& policy) noexcept;

} // namespace nexigen::synchro

// nexigen::synchro — channel configuration shared by generator and consumer
// (change add-synchro-event-sync; spec synchro/protocol).
//
// One value binds the com service, the transport limits, and the logical grid.
// The generator and the consumer must agree on it; each side validates the
// producer's payload against its own copy on the first event.

namespace nexigen::synchro {

/// @brief Service, transport limits, and phase grid of one synchronization channel.
///
/// @note Spec `synchro/protocol`, requirement "Synchronization payload and
///       channel configuration".
struct SyncChannelConfig {
    /// @brief Smallest supported phase period: 1 ms (at most 1000 phases/s).
    static constexpr std::uint64_t min_phase_period_ns = 1'000'000U;

    std::string service_name{};                 ///< com service shared by both endpoints.
    com::ChannelConfig channel{};               ///< Transport limits (consumer/queue/history).
    std::uint64_t cycle_period_ns{100'000'000}; ///< Cycle period Tc, 100 ms by default.
    std::uint32_t phases_per_cycle{10};         ///< Number of phases N inside one cycle.

    /// @brief Phase period `Tc / N`, truncated to whole nanoseconds.
    /// @return Phase duration, or zero for a zero phase count.
    /// @note Spec `synchro/protocol`, requirement "Deterministic phase
    ///       schedule".
    [[nodiscard]] constexpr std::uint64_t phase_period_ns() const noexcept {
        return phases_per_cycle == 0U ? 0U : cycle_period_ns / phases_per_cycle;
    }

    /// @brief Validate the service name, transport limits, and phase grid.
    ///
    /// Rejects an empty service name, a channel failure, a zero cycle period or
    /// phase count, and a phase period below 1 ms.
    ///
    /// @return Empty status, or `InvalidArgument` for an invalid configuration.
    /// @note Spec `synchro/protocol`, requirement "Synchronization payload and
    ///       channel configuration".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable configuration summary.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Serialize a channel configuration to diagnostic JSON.
/// @param j Destination JSON object.
/// @param config Configuration to serialize.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SyncChannelConfig& config);

/// @brief Parse a channel configuration from JSON, strictly non-throwing.
/// @param j Source JSON object.
/// @param config Destination, fields updated independently.
/// @note Mandate 10; cold path only.
void from_json(const nlohmann::json& j, SyncChannelConfig& config) noexcept;

} // namespace nexigen::synchro

namespace nexigen::synchro {

/// @brief Everything a `SyncGenerator` needs to publish on a grid.
///
/// @note Spec `synchro/generator`, requirement "Generator lifecycle and
///       ownership".
struct SyncConfig {
    /// @brief Default final-spin window before a phase deadline (30 us).
    static constexpr std::uint64_t default_spin_threshold_ns = 30'000U;
    /// @brief Canonical event code for synchronization events (`'SYNC'`).
    static constexpr std::uint32_t default_event_code = 0x53594E43U;

    SyncChannelConfig channel{}; ///< Service, transport limits, and phase grid.
    StartPolicy start{};         ///< How the first cycle is resolved.
    std::uint64_t spin_threshold_ns{default_spin_threshold_ns}; ///< Final busy-wait window.
    std::uint32_t event_code{default_event_code};               ///< Header event code.
    nexigen::runtime::ThreadSpec thread{}; ///< Attributes applied to the producer worker.

    /// @brief Validate the channel, start policy, spin window, and thread spec.
    ///
    /// The spin window must stay strictly below the phase period so the coarse
    /// wait always leaves room for a sleep.
    ///
    /// @return Empty status, or `InvalidArgument` for an invalid configuration.
    /// @note Spec `synchro/generator`, requirement "Generator operational
    ///       limits".
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable configuration summary.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Serialize a generator configuration to diagnostic JSON.
/// @param j Destination JSON object.
/// @param config Configuration to serialize.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SyncConfig& config);

/// @brief Parse a generator configuration from JSON, strictly non-throwing.
/// @param j Source JSON object.
/// @param config Destination, fields updated independently.
/// @note Mandate 10; cold path only.
void from_json(const nlohmann::json& j, SyncConfig& config) noexcept;

} // namespace nexigen::synchro
