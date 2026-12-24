// nexigen::sm — single run-scoped status snapshot publication (change
// platform-status-snapshots; spec sm/status-snapshot, sm/lsm-runtime).
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/core/app_id.hpp>
#include <nexigen/sm/sm_manifest.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>

namespace nexigen::sm {

/// @brief Publishes all Function Group states through one status Field.
///
/// The single `com::Field<contracts::SmStatusSnapshot>` lives on
/// `Nexigen/<run_id>/SM/Status` (standalone: `Nexigen/SM/Status`) with its
/// companion field event. Per-group `Nexigen/SM/State/<group>` Fields are not
/// created; every state read goes through the snapshot.
///
/// @note Spec `sm/status-snapshot`, requirement "SM publishes one run-scoped
///       Field and heartbeat".
class StatePublication {
public:
    /// @brief Create the status Field on the node and seed every manifest group.
    ///
    /// @param node Node on which the Field is created.
    /// @param manifest Manifest whose groups and initial states are seeded.
    /// @param run_id Suite run id; empty checks `NEXIGEN_RUN_ID` and otherwise
    ///        uses standalone `Nexigen/SM/Status`.
    /// @param owner Owner application identity stamped into the snapshot.
    /// @return The publication, or the name/Field creation error.
    /// @note Spec `sm/status-snapshot`, scenario "Snapshot field creation
    ///       failure prevents SM readiness".
    [[nodiscard]] static com::Result<StatePublication>
    create(com::Node& node, const SmManifest& manifest, std::string_view run_id = {},
           core::AppId owner = core::AppId::from_literal("SM")) noexcept;

    /// @brief Overload accepting the owner identity as text.
    /// @param node Node on which the Field is created.
    /// @param manifest Manifest whose groups are seeded.
    /// @param run_id Suite run id.
    /// @param owner_id Canonical owner application identity.
    /// @return The publication, or `InvalidArgument`/Field creation error.
    [[nodiscard]] static com::Result<StatePublication> create(com::Node& node,
                                                              const SmManifest& manifest,
                                                              std::string_view run_id,
                                                              std::string_view owner_id) noexcept;

    /// @brief Move the Field handle to a new owner.
    StatePublication(StatePublication&&) noexcept = default;
    /// @brief Move-assign the Field handle.
    /// @return This publication.
    StatePublication& operator=(StatePublication&&) noexcept = default;

    /// @brief Update one group's state and set the snapshot Field immediately.
    /// @param index Group index in manifest order.
    /// @param state New state name (bounded storage may truncate).
    /// @return Empty status on success, or the Field publish/notify error.
    /// @note Spec `sm/status-snapshot`, scenario "State change updates the
    ///       single snapshot immediately".
    [[nodiscard]] com::Status publish(std::size_t index, std::string_view state) noexcept;

    /// @brief Publish a 1 Hz heartbeat snapshot.
    ///
    /// Advances `heartbeat_seq` and `mono_ns` while group states and change
    /// timestamps stay unchanged.
    ///
    /// @param now_mono_ns `CLOCK_MONOTONIC_RAW` instant; 0 samples the clock.
    /// @return Empty status on success, or the Field publish/notify error.
    /// @note Spec `sm/status-snapshot`, scenario "Heartbeat refreshes liveness
    ///       without state changes".
    [[nodiscard]] com::Status heartbeat(std::uint64_t now_mono_ns = 0U) noexcept;

    /// @brief Publish a heartbeat only when the one-second interval elapsed.
    /// @param now_mono_ns `CLOCK_MONOTONIC_RAW` instant.
    /// @return Empty status when skipped or published, or the Field error.
    [[nodiscard]] com::Status maybe_heartbeat(std::uint64_t now_mono_ns) noexcept;

    /// @brief Current private snapshot value.
    [[nodiscard]] const contracts::SmStatusSnapshot& snapshot() const noexcept { return snapshot_; }
    /// @brief Number of seeded manifest groups (bounded to 256).
    [[nodiscard]] std::size_t group_count() const noexcept { return group_count_; }
    /// @brief Service name of the status Field.
    [[nodiscard]] std::string_view service_name() const noexcept { return service_name_; }
    /// @brief Suite run prefix (`Nexigen/<run_id>`), or empty standalone.
    [[nodiscard]] std::string_view run_scope() const noexcept { return run_scope_; }
    /// @brief Cumulative failed Field publications.
    [[nodiscard]] std::uint64_t publish_failures() const noexcept { return publish_failures_; }

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming group count, service and snapshot.
    /// @note Mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const;

private:
    StatePublication() = default;

    friend void to_json(nlohmann::json& j, const StatePublication& publication);
    friend void from_json(const nlohmann::json& j, StatePublication& publication) noexcept;

    std::optional<com::Field<contracts::SmStatusSnapshot>>
        status_field_{};                     ///< Owned snapshot Field.
    contracts::SmStatusSnapshot snapshot_{}; ///< Private single-writer snapshot.
    std::size_t group_count_{0};             ///< Seeded group count.
    std::string run_scope_{};                ///< `Nexigen/<run_id>` or empty.
    std::string service_name_{};             ///< Exact Field service name.
    std::uint64_t last_publish_mono_ns_{0};  ///< Last publish timestamp.
    std::uint64_t publish_failures_{0};      ///< Failed publish attempts.
};

/// @brief Free helper mirroring `StatePublication::to_string`.
[[nodiscard]] inline std::string to_string(const StatePublication& publication) {
    return publication.to_string();
}

/// @brief Serialize the diagnostic status snapshot of a publication.
/// @param j Destination JSON value.
/// @param publication Publication to serialize.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const StatePublication& publication);

/// @brief Parse publication diagnostics without throwing.
/// @param j Source JSON value; hostile input leaves the publication unchanged.
/// @param publication Destination publication.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, StatePublication& publication) noexcept;

} // namespace nexigen::sm

/// @brief `std::formatter` for `StatePublication` (mandate 11).
template <>
struct std::formatter<nexigen::sm::StatePublication> : std::formatter<std::string_view> {
    /// @brief Format the publication via its diagnostic member.
    template <class Ctx>
    auto format(const nexigen::sm::StatePublication& publication, Ctx& ctx) const {
        const std::string text = publication.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
