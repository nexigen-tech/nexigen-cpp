// nexigen::sm — declarative state-management manifest (change add-sm;
// spec sm/manifest; design D8).
//
// The JSON configuration the SM reads at startup: Function Groups with their
// states and allowed transitions, transition/preparation timeouts, requester
// priorities, and the metrics flush interval. Parsed once into immutable
// structures; JSON only (nlohmann, mandate 12).
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/sm/lightweight_state_machine.hpp>

namespace nexigen::sm {

/// @brief One allowed transition of a Function Group graph.
///
/// The pair `from` -> `to` is matched state-name-exact; any request whose
/// current/target pair is absent from the list is rejected with
/// `TransitionResult::InvalidGraph`.
///
/// @note Spec `sm/manifest`, requirement "Declarative state-management
///       manifest".
struct AllowedTransition {
    std::string from{}; ///< Source state name.
    std::string to{};   ///< Destination state name.

    /// @brief Render the transition as a diagnostic string.
    ///
    /// @return Text in `from -> to` form; allocates.
    /// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
    /// @note Cold-path diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};

/// @brief One declarative start guard of a Function Group.
///
/// The group may leave an off-like state only when every referenced group is
/// currently in the required state. `RootFG` is a reserved group name and is
/// validated against the canonical root state vocabulary.
///
/// @note Spec `sm/manifest`, requirement "Function Group start guards are
///       declarative".
struct StartRequirement {
    std::string group{}; ///< Referenced Function Group name (or `RootFG`).
    std::string state{}; ///< Required current state name.

    /// @brief Render the guard as a diagnostic string.
    ///
    /// @return Text naming the group and required state.
    /// @note Project mandate 9 (`to_string` on every public value type).
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free `to_string` helper mirroring `StartRequirement::to_string`.
///
/// @param requirement Guard to render.
/// @return Exactly `requirement.to_string()`.
/// @note Project mandate 9; ADL-friendly mirror.
[[nodiscard]] inline std::string to_string(const StartRequirement& requirement) {
    return requirement.to_string();
}

/// @brief One Function Group: states, transition graph, timeouts, and guards.
///
/// The first declared state is the group's initial state. `application_group`
/// marks the groups that shutdown sequencing moves to `Off`.
/// `start_requires` lists declarative prerequisites checked before leaving an
/// off-like state.
///
/// @note Spec `sm/manifest`, requirement "Function Group start guards are
///       declarative".
struct FunctionGroup {
    std::string name{};                                   ///< Unique group name.
    std::vector<std::string> states{};                    ///< Declared states, first is initial.
    std::vector<AllowedTransition> allowed_transitions{}; ///< Permitted graph edges.
    std::uint64_t transition_max_time_ms{1000};           ///< Transition watchdog bound.
    std::uint64_t preparation_timeout_ms{
        500};                     ///< Preparation deadline before the final EM command.
    bool application_group{true}; ///< Moved to Off during shutdown sequencing.
    /// Declarative prerequisites checked before starting the group.
    std::vector<StartRequirement> start_requires{};

    /// @brief Render the group as a diagnostic string.
    ///
    /// @return Text naming the group, states, graph, and start guards; allocates.
    /// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
    /// @note Cold-path diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};

/// @brief One requester-priority entry (higher value = higher priority).
///
/// Arbitration compares the requesting id's priority with the current holder's
/// priority; a request below the holder is rejected with
/// `TransitionResult::RejectedByPriority`.
///
/// @note Spec `sm/state-machine`, requirement "Request arbitration".
struct RequesterPriority {
    std::string requester_id{}; ///< Requester identity carried by the trigger.
    std::int32_t priority{0};   ///< Priority, higher wins.

    /// @brief Render the entry as a diagnostic string.
    ///
    /// @return Text naming the requester and its priority; allocates.
    /// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
    /// @note Cold-path diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;
};

/// @brief The state-management manifest the SM loads at startup.
///
/// Parsed once from JSON into immutable structures and then read only; the
/// arbitration hot path performs no allocation and only linear scans these
/// vectors. Thread specs select placement for infrastructure workers: the
/// audit worker applies `nexigen::runtime::effective_thread_spec(audit_thread, bg_thread)`,
/// so an empty `audit_thread` inherits `bg_thread` and two empty specs keep the
/// inherited attributes.
///
/// @note Spec `sm/manifest`, requirement "Declarative state-management
///       manifest".
/// @note Spec `sm/manifest`, requirement "SM manifest carries background
///       thread specs".
struct SmManifest {
    std::vector<FunctionGroup> function_groups{};          ///< Groups in graph order.
    std::vector<RequesterPriority> requester_priorities{}; ///< Requester priority table.
    std::uint64_t metrics_flush_interval_ms{1000};         ///< Metrics publish period.
    std::uint64_t startup_timeout_ms{5000};                ///< Readiness report budget.
    /// @brief Arbitration-thread placement.
    ///
    /// Defaults to `name=sm-arbitration`, `policy=fifo`, `priority=85`,
    /// `mode=best_effort`. A `required` failure aborts startup before state and
    /// control channels are opened.
    nexigen::runtime::ThreadSpec main_thread = [] {
        nexigen::runtime::ThreadSpec spec{};
        static_cast<void>(spec.set_name("sm-arbitration"));
        static_cast<void>(spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 85));
        return spec;
    }();
    /// @brief Fallback for infrastructure threads (empty preserves inherited placement).
    nexigen::runtime::ThreadSpec bg_thread{};
    /// @brief Transition-audit writer spec; wins over `bg_thread` when it requests any attribute.
    nexigen::runtime::ThreadSpec audit_thread{};
    /// @brief Whether startup attempts `mlockall` (default enabled).
    ///
    /// A failed call logs `event=mlockall_failed` and continues with
    /// `mlock_applied=false`; `false` skips the call entirely.
    bool lock_memory{true};
    /// Optional declarative state machines loaded beside the group graph.
    std::vector<LightweightStateMachineConfig> state_machines{};
    /// @brief Raw-frame telemetry spool path; empty resolves to
    ///        `<instance_dir>/telemetry-spool` at runtime.
    std::string telemetry_spool_path{};
    /// @brief Maximum spool file budget in bytes (default 16 MiB); zero is invalid.
    std::uint64_t telemetry_spool_max_bytes{16ULL * 1024ULL * 1024ULL};

    /// @brief Render the manifest as a diagnostic string.
    ///
    /// @return Text naming the Function Groups and their rules; allocates.
    /// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
    /// @note Cold-path diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const;

    /// @brief Cold-path lookup of one requester's priority.
    ///
    /// @param requester_id Requester identity to look up.
    /// @return Configured priority, or `0` when the id is unknown.
    /// @note Spec `sm/state-machine`, requirement "Request arbitration".
    [[nodiscard]] std::int32_t priority_of(std::string_view requester_id) const noexcept;
};

/// @brief Free diagnostic helper mirroring `SmManifest::to_string`.
///
/// @param manifest Manifest to render.
/// @return The member `to_string()` output.
/// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
/// @note Cold-path diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const SmManifest& manifest) {
    return manifest.to_string();
}

/// @brief Validate the application-group startup and shutdown preconditions.
///
/// Every group marked `application_group` must declare `Off` (shutdown
/// sequencing moves it there) and must start in an off-like state (`Off` or
/// `SafeState`), so no application group is active before `RootFG` reaches
/// `Run`.
///
/// @param manifest Manifest to validate.
/// @return Success, or `InvalidArgument` when an application group violates
///         either precondition, the telemetry spool budget is zero, or any
///         thread specification (`main_thread`, `bg_thread`, `audit_thread`)
///         fails `ThreadSpec::validate()`.
/// @note Spec `sm/state-machine`, requirement "Startup and shutdown
///       sequencing".
[[nodiscard]] core::Status validate(const SmManifest& manifest) noexcept;

/// @brief ADL JSON writer for one start guard.
///
/// @param j Output JSON value replaced with `{group, state}`.
/// @param requirement Guard to serialize.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const StartRequirement& requirement);

/// @brief ADL JSON writer for one graph edge.
///
/// @param j Output JSON value replaced with the edge object.
/// @param transition Edge to serialize.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const AllowedTransition& transition);

/// @brief ADL JSON writer for one Function Group.
///
/// @param j Output JSON value replaced with the group object.
/// @param group Group to serialize.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const FunctionGroup& group);

/// @brief ADL JSON writer for one requester-priority entry.
///
/// @param j Output JSON value replaced with the entry object.
/// @param priority Entry to serialize.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const RequesterPriority& priority);

/// @brief ADL JSON writer for the whole manifest.
///
/// @param j Output JSON value replaced with the manifest object.
/// @param manifest Manifest to serialize.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10).
void to_json(nlohmann::json& j, const SmManifest& manifest);

/// @brief ADL JSON reader for one start guard, non-throwing.
///
/// Malformed input leaves `requirement` unchanged under
/// `JSON_NOEXCEPTION=1`.
///
/// @param j JSON value to read.
/// @param requirement Destination, untouched unless the whole object parses.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, StartRequirement& requirement) noexcept;

/// @brief ADL JSON reader for one graph edge, non-throwing.
///
/// Malformed input leaves `transition` unchanged under `JSON_NOEXCEPTION=1`.
///
/// @param j JSON value to read.
/// @param transition Destination, untouched unless the whole object parses.
/// @note Spec `sm/manifest`, requirement "Manifest serialization" (a hostile
///       input leaves the parsed configuration unchanged).
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, AllowedTransition& transition) noexcept;

/// @brief ADL JSON reader for one Function Group, non-throwing.
///
/// Malformed input leaves `group` unchanged under `JSON_NOEXCEPTION=1`.
///
/// @param j JSON value to read.
/// @param group Destination, untouched unless the whole object parses.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, FunctionGroup& group) noexcept;

/// @brief ADL JSON reader for one priority entry, non-throwing.
///
/// Malformed input leaves `priority` unchanged under `JSON_NOEXCEPTION=1`.
///
/// @param j JSON value to read.
/// @param priority Destination, untouched unless the whole object parses.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, RequesterPriority& priority) noexcept;

/// @brief ADL JSON reader for the whole manifest, non-throwing.
///
/// Malformed input leaves `manifest` unchanged under `JSON_NOEXCEPTION=1`;
/// thread-spec fields participate in the round-trip like every other field.
///
/// @param j JSON value to read.
/// @param manifest Destination, untouched unless the whole object parses.
/// @note Spec `sm/manifest`, requirement "Manifest serialization".
/// @note Spec `sm/manifest`, requirement "SM manifest carries background
///       thread specs" (thread specs round-trip through JSON).
/// @note Cold-path JSON only (project mandate 10); safe under
///       `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SmManifest& manifest) noexcept;

} // namespace nexigen::sm

/// @brief `std::formatter` for `StartRequirement` (project mandate 11).
template <>
struct std::formatter<nexigen::sm::StartRequirement> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::sm::StartRequirement& requirement, Ctx& ctx) const {
        const std::string text = requirement.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `FunctionGroup` (project mandate 11).
template <> struct std::formatter<nexigen::sm::FunctionGroup> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::sm::FunctionGroup& group, Ctx& ctx) const {
        const std::string text = group.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief `std::formatter` for `SmManifest` (project mandate 11).
///
/// Delegates to `std::formatter<std::string_view>` after rendering the member
/// diagnostic, so `std::format("{}", manifest)` equals `to_string()`.
///
/// @note Spec `sm/manifest`, requirement "Manifest diagnostics".
template <> struct std::formatter<nexigen::sm::SmManifest> : std::formatter<std::string_view> {
    /// @brief Format the manifest as its diagnostic string.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param manifest Manifest to render.
    /// @param ctx Output iterator context receiving the text.
    /// @return Iterator past the written characters.
    template <class Ctx> auto format(const nexigen::sm::SmManifest& manifest, Ctx& ctx) const {
        const std::string text = manifest.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
