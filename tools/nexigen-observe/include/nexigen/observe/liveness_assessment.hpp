// nexigen::observe — source-separated liveness assessment.
#pragma once

#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/observe/liveness_state.hpp>
#include <nexigen/observe/observe_degradation.hpp>

namespace nexigen::observe {

/// @brief Liveness sources kept separate alongside the derived state.
struct LivenessAssessment {
    std::string subject{};                        ///< Application or daemon name.
    LivenessState state{LivenessState::Unknown};  ///< Derived liveness.
    std::string derived_reason{};                 ///< Short explanation of precedence outcome.
    std::string em_state{};                       ///< EM lifecycle/state text.
    bool em_present{false};                       ///< EM snapshot observed.
    bool em_fresh{false};                         ///< EM snapshot within TTL.
    bool em_terminal{false};                      ///< EM reports exited/stopped/failed.
    bool proc_present{false};                     ///< Matching `/proc` identity present.
    bool proc_readable{false};                    ///< `/proc` could be inspected.
    std::uint32_t pid{0};                         ///< Published pid.
    std::uint64_t start_ticks{0};                 ///< Published process start ticks.
    std::string phm_state{};                      ///< `ok`, `not_supervised`, `unavailable`, ...
    bool phm_present{false};                      ///< PHM snapshot fresh/observed.
    bool phm_fresh{false};                        ///< PHM snapshot within TTL.
    bool phm_supervised{false};                   ///< Process is in PHM supervision.
    std::string supervision{};                    ///< SupervisionStatus name or `not_supervised`.
    std::string health{};                         ///< HealthState name or `unavailable`.
    bool health_reported{false};                  ///< Health was reported by the process.
    bool claim_required{false};                   ///< Claim required by manifest.
    bool claim_verified{false};                   ///< Claim verified flag.
    std::uint64_t checkpoint_rejections_total{0}; ///< Rejected checkpoint count.
    bool has_checkpoint{false};                   ///< Accepted checkpoint exists.
    bool suspended{false};                        ///< Suspended flag (suppresses hang implication).
    std::uint64_t checkpoints_accepted_total{0};  ///< Accepted checkpoint count.
    std::uint32_t last_checkpoint_id{0};          ///< Last accepted id.
    std::uint64_t last_checkpoint_mono_ns{0};     ///< Last checkpoint `MONOTONIC_RAW`.
    std::optional<std::uint64_t> last_checkpoint_age_ms{}; ///< Age when active.
    std::string application_phase{"unknown"};       ///< Phase from EM only, `unknown` otherwise.
    std::vector<ObserveDegradation> degradations{}; ///< Infrastructure/daemon causes.

    /// @brief Cold-path diagnostic rendering.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free diagnostic mirror of the member helper.
[[nodiscard]] inline std::string to_string(const LivenessAssessment& value) {
    return value.to_string();
}

/// @brief Serialize a liveness assessment.
void to_json(nlohmann::json& j, const LivenessAssessment& value);
/// @brief Parse a liveness assessment without throwing.
void from_json(const nlohmann::json& j, LivenessAssessment& out) noexcept;

/// @brief Derive liveness from separate source fields and current monotonic time.
[[nodiscard]] LivenessAssessment derive_liveness(LivenessAssessment sources,
                                                 std::uint64_t now_mono_ns) noexcept;

} // namespace nexigen::observe

template <>
struct std::formatter<nexigen::observe::LivenessAssessment> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::observe::LivenessAssessment& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
