// nexigen::sm — current-state publication (change add-sm; spec sm/ipc
// "Current state publication"; design D2; run-scoped by
// run-scoped-platform-channels).
//
// Publishes the current Function Group state through the com Field pattern
// (history_size = 1): any process starting later reads the current status from
// shared memory immediately without sending a request. In suite mode the one
// Field lives on `Nexigen/<run_id>/SM/Status`; legacy per-group
// `Nexigen/SM/State/<group>` Fields survive only for standalone mode.
#pragma once

#include <cstddef>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/sm/sm_manifest.hpp>

namespace nexigen::sm {

/// @brief Publishes Function Group current states as a Field.
///
/// In suite mode (non-empty run id or present `NEXIGEN_RUN_ID`) one
/// `com::Field<GroupStatePayload>` is created on the run-scoped
/// `Nexigen/<run_id>/SM/Status` service and no per-group service is opened.
/// Standalone operation without a suite scope keeps one Field per group under
/// `Nexigen/SM/State/<group>`, seeded with the group's first declared state.
/// The publisher is move-only and confined to the arbitration thread.
///
/// @note Spec `sm/ipc`, requirement "Current state publication".
class StatePublication {
public:
    /// @brief Create the status Field(s) on the node.
    ///
    /// @param node Node on which the Field(s) are created.
    /// @param manifest Manifest whose groups and initial states are published.
    /// @param run_id Suite run id; empty derives strict suite mode from
    ///        `NEXIGEN_RUN_ID` when present and otherwise keeps standalone
    ///        per-group publication.
    /// @return The publication by value on success, or the first name/Field
    ///         error (`InvalidArgument` for an invalid suite scope).
    /// @note Spec `sm/ipc`, requirement "Current state publication"
    ///       (`history_size = 1`).
    [[nodiscard]] static com::Result<StatePublication>
    create(com::Node& node, const SmManifest& manifest, std::string_view run_id = {}) noexcept {
        StatePublication publication;
        publication.group_count_ = manifest.function_groups.size();

        std::string effective_run_id(run_id);
        if (effective_run_id.empty()) {
            auto scope = com::run_scope_from_env_if_present();
            if (!scope.has_value()) {
                return std::unexpected(com::Error::InvalidArgument);
            }
            if (scope->has_value()) {
                effective_run_id = std::string((*scope)->run_id_view());
            }
        }

        if (!effective_run_id.empty()) {
            auto scope = com::RunScope::create(effective_run_id);
            if (!scope.has_value()) {
                return std::unexpected(com::Error::InvalidArgument);
            }
            auto service = scope->channel("SM/Status");
            if (!service.has_value()) {
                return std::unexpected(com::Error::InvalidArgument);
            }
            const auto name = com::ServiceName::create(service->c_str());
            if (!name) {
                return std::unexpected(name.error());
            }
            nexigen::contracts::GroupStatePayload initial{};
            if (!manifest.function_groups.empty() &&
                !manifest.function_groups.front().states.empty()) {
                std::snprintf(initial.state, sizeof(initial.state), "%s",
                              manifest.function_groups.front().states.front().c_str());
            }
            auto field =
                com::Field<nexigen::contracts::GroupStatePayload>::create(node, *name, initial);
            if (!field) {
                return std::unexpected(field.error());
            }
            publication.run_scope_ = std::move(scope->prefix);
            publication.status_field_.emplace(std::move(*field));
            return publication;
        }

        for (const FunctionGroup& group : manifest.function_groups) {
            const std::string service_name = "Nexigen/SM/State/" + group.name;
            const auto name = com::ServiceName::create(service_name.c_str());
            if (!name) {
                return std::unexpected(name.error());
            }
            nexigen::contracts::GroupStatePayload initial{};
            if (!group.states.empty()) {
                std::snprintf(initial.state, sizeof(initial.state), "%s",
                              group.states.front().c_str());
            }
            auto field =
                com::Field<nexigen::contracts::GroupStatePayload>::create(node, *name, initial);
            if (!field) {
                return std::unexpected(field.error());
            }
            publication.fields_.push_back(std::move(*field));
        }
        return publication;
    }

    /// @brief Move the Field handles to a new owner.
    StatePublication(StatePublication&&) noexcept = default;

    /// @brief Move-assign the Field handles.
    /// @return This publication.
    StatePublication& operator=(StatePublication&&) noexcept = default;

    /// @brief Publish one group's current state.
    ///
    /// In suite mode the single run-scoped status Field is updated. In
    /// standalone mode the group's per-group Field is overwritten so a late
    /// reader observes the new value immediately.
    ///
    /// @param index Group index in manifest order.
    /// @param state New state name.
    /// @return Empty `com::Status` on success, or the Field publish error.
    /// @warning `index` must be below the manifest's group count in standalone
    ///          mode; the accessor performs no bounds check.
    /// @note Spec `sm/ipc`, requirement "Current state publication".
    [[nodiscard]] com::Status publish(std::size_t index, std::string_view state) noexcept {
        nexigen::contracts::GroupStatePayload payload{};
        const std::size_t state_length =
            state.size() < sizeof(payload.state) - 1U ? state.size() : sizeof(payload.state) - 1U;
        state.copy(payload.state, state_length);
        payload.state[state_length] = '\0';
        if (status_field_.has_value()) {
            return status_field_->set(payload);
        }
        return fields_[index].set(payload);
    }

    /// @brief Render the publication as a diagnostic string.
    ///
    /// @return Text naming the number of published groups; allocates.
    /// @note Spec `sm/ipc`, requirement "Current state publication".
    /// @note Cold-path diagnostic only (project mandate 9).
    [[nodiscard]] std::string to_string() const {
        if (!run_scope_.empty()) {
            return std::format("StatePublication(groups={}, service={}/SM/Status)", group_count_,
                               run_scope_);
        }
        return std::format("StatePublication(groups={})", fields_.size());
    }

    /// @brief Suite run prefix used by this publication, or empty standalone.
    /// @return `Nexigen/<run_id>` in suite mode, otherwise empty.
    [[nodiscard]] std::string_view run_scope() const noexcept { return run_scope_; }

private:
    /// @brief Construct an empty publication; `create()` fills the Fields.
    StatePublication() = default;

    std::vector<com::Field<nexigen::contracts::GroupStatePayload>>
        fields_; ///< Standalone per-group Fields.
    std::optional<com::Field<nexigen::contracts::GroupStatePayload>>
        status_field_;           ///< Suite-mode `SM/Status` Field.
    std::size_t group_count_{0}; ///< Manifest Function Group count.
    std::string run_scope_{};    ///< `Nexigen/<run_id>` in suite mode.
};

/// @brief Free diagnostic helper mirroring `StatePublication::to_string`.
///
/// @param publication Publication to render.
/// @return The member `to_string()` output.
/// @note Spec `sm/ipc`, requirement "Current state publication".
/// @note Cold-path diagnostic only (project mandate 9).
[[nodiscard]] inline std::string to_string(const StatePublication& publication) {
    return publication.to_string();
}

} // namespace nexigen::sm

/// @brief `std::formatter` for `StatePublication` (project mandate 11).
///
/// Delegates to `std::formatter<std::string_view>` after rendering the member
/// diagnostic, so `std::format("{}", publication)` equals `to_string()`.
///
/// @note Spec `sm/ipc`, requirement "Current state publication".
template <>
struct std::formatter<nexigen::sm::StatePublication> : std::formatter<std::string_view> {
    /// @brief Format the publication as its diagnostic string.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param publication Publication to render.
    /// @param ctx Output iterator context receiving the text.
    /// @return Iterator past the written characters.
    template <class Ctx>
    auto format(const nexigen::sm::StatePublication& publication, Ctx& ctx) const {
        const std::string text = publication.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
