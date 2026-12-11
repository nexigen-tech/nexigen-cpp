// nexigen::sm — cold-path state-management manifest serialization (change add-sm).
#include <nexigen/core/detail/json_field.hpp>
#include <nexigen/core/thread_management_json.hpp>
#include <nexigen/sm/sm_manifest.hpp>

#include <algorithm>
#include <utility>

namespace nexigen::sm {

std::string AllowedTransition::to_string() const {
    return std::format("AllowedTransition(from={}, to={})", from, to);
}

std::string FunctionGroup::to_string() const {
    return std::format(
        "FunctionGroup(name={}, states={}, transitions={}, transition_max_time_ms={}, "
        "preparation_timeout_ms={})",
        name, states.size(), allowed_transitions.size(), transition_max_time_ms,
        preparation_timeout_ms);
}

std::string RequesterPriority::to_string() const {
    return std::format("RequesterPriority(requester_id={}, priority={})", requester_id, priority);
}

std::string SmManifest::to_string() const {
    std::string out = "SmManifest(function_groups=[";
    for (std::size_t i = 0; i < function_groups.size(); ++i) {
        if (i != 0U) {
            out += ", ";
        }
        out += function_groups[i].name;
    }
    out += "], metrics_flush_interval_ms=" + std::to_string(metrics_flush_interval_ms);
    out += ", bg_thread=" + bg_thread.to_string();
    out += ", audit_thread=" + audit_thread.to_string() + ")";
    return out;
}

namespace {

[[nodiscard]] const FunctionGroup* find_group(const SmManifest& manifest,
                                              std::string_view name) noexcept {
    for (const FunctionGroup& group : manifest.function_groups) {
        if (group.name == name) {
            return &group;
        }
    }
    return nullptr;
}

[[nodiscard]] core::Status validate_state_machines(const SmManifest& manifest) noexcept {
    for (std::size_t m = 0; m < manifest.state_machines.size(); ++m) {
        const LightweightStateMachineConfig& machine = manifest.state_machines[m];
        if (const core::Status valid = machine.validate(); !valid) {
            return valid;
        }
        const FunctionGroup* group = find_group(manifest, machine.function_group);
        if (group == nullptr) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        for (const std::string& state : machine.states) {
            if (std::find(group->states.begin(), group->states.end(), state) ==
                group->states.end()) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
        for (std::size_t earlier = 0; earlier < m; ++earlier) {
            if (manifest.state_machines[earlier].function_group == machine.function_group) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
    }
    return {};
}

} // namespace

core::Status validate(const SmManifest& manifest) noexcept {
    for (const FunctionGroup& group : manifest.function_groups) {
        if (!group.application_group) {
            continue;
        }
        const bool starts_off_like = !group.states.empty() && (group.states.front() == "Off" ||
                                                               group.states.front() == "SafeState");
        bool declares_off = false;
        for (const std::string& state : group.states) {
            if (state == "Off") {
                declares_off = true;
                break;
            }
        }
        if (!starts_off_like || !declares_off) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    return validate_state_machines(manifest);
}

std::int32_t SmManifest::priority_of(std::string_view requester_id) const noexcept {
    for (const RequesterPriority& entry : requester_priorities) {
        if (entry.requester_id == requester_id) {
            return entry.priority;
        }
    }
    return 0;
}

void to_json(nlohmann::json& j, const AllowedTransition& transition) {
    j = nlohmann::json{{"from", transition.from}, {"to", transition.to}};
}

void to_json(nlohmann::json& j, const FunctionGroup& group) {
    auto states = nlohmann::json::array();
    for (const std::string& state : group.states) {
        states.push_back(state);
    }
    auto transitions = nlohmann::json::array();
    for (const AllowedTransition& transition : group.allowed_transitions) {
        nlohmann::json t;
        to_json(t, transition);
        transitions.push_back(std::move(t));
    }
    j = nlohmann::json{{"name", group.name},
                       {"states", std::move(states)},
                       {"allowed_transitions", std::move(transitions)},
                       {"transition_max_time_ms", group.transition_max_time_ms},
                       {"preparation_timeout_ms", group.preparation_timeout_ms},
                       {"application_group", group.application_group}};
}

void to_json(nlohmann::json& j, const RequesterPriority& priority) {
    j = nlohmann::json{{"requester_id", priority.requester_id}, {"priority", priority.priority}};
}

void to_json(nlohmann::json& j, const SmManifest& manifest) {
    auto groups = nlohmann::json::array();
    for (const FunctionGroup& group : manifest.function_groups) {
        nlohmann::json g;
        to_json(g, group);
        groups.push_back(std::move(g));
    }
    auto priorities = nlohmann::json::array();
    for (const RequesterPriority& priority : manifest.requester_priorities) {
        nlohmann::json p;
        to_json(p, priority);
        priorities.push_back(std::move(p));
    }
    auto machines = nlohmann::json::array();
    for (const LightweightStateMachineConfig& machine : manifest.state_machines) {
        nlohmann::json m;
        to_json(m, machine);
        machines.push_back(std::move(m));
    }
    j = nlohmann::json{{"function_groups", std::move(groups)},
                       {"requester_priorities", std::move(priorities)},
                       {"state_machines", std::move(machines)},
                       {"metrics_flush_interval_ms", manifest.metrics_flush_interval_ms},
                       {"startup_timeout_ms", manifest.startup_timeout_ms},
                       {"bg_thread", manifest.bg_thread},
                       {"audit_thread", manifest.audit_thread}};
}

void from_json(const nlohmann::json& j, AllowedTransition& transition) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_string(j, "from", transition.from);
    core::detail::read_string(j, "to", transition.to);
}

void from_json(const nlohmann::json& j, FunctionGroup& group) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_string(j, "name", group.name);
    core::detail::read_unsigned(j, "transition_max_time_ms", group.transition_max_time_ms);
    core::detail::read_unsigned(j, "preparation_timeout_ms", group.preparation_timeout_ms);
    core::detail::read_bool(j, "application_group", group.application_group);
    const auto states = j.find("states");
    if (states != j.end() && states->is_array()) {
        std::vector<std::string> parsed;
        for (const auto& item : *states) {
            if (!item.is_string()) {
                return;
            }
            parsed.push_back(item.get<std::string>());
        }
        group.states = std::move(parsed);
    }
    const auto transitions = j.find("allowed_transitions");
    if (transitions != j.end() && transitions->is_array()) {
        std::vector<AllowedTransition> parsed;
        for (const auto& item : *transitions) {
            AllowedTransition transition;
            from_json(item, transition);
            parsed.push_back(std::move(transition));
        }
        group.allowed_transitions = std::move(parsed);
    }
}

void from_json(const nlohmann::json& j, RequesterPriority& priority) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::detail::read_string(j, "requester_id", priority.requester_id);
    core::detail::read_signed(j, "priority", priority.priority);
}

void from_json(const nlohmann::json& j, SmManifest& manifest) noexcept {
    if (!j.is_object()) {
        return;
    }
    SmManifest parsed = manifest;
    core::detail::read_unsigned(j, "metrics_flush_interval_ms", parsed.metrics_flush_interval_ms);
    core::detail::read_unsigned(j, "startup_timeout_ms", parsed.startup_timeout_ms);
    if (const auto bg = j.find("bg_thread"); bg != j.end()) {
        from_json(*bg, parsed.bg_thread);
    }
    if (const auto audit = j.find("audit_thread"); audit != j.end()) {
        from_json(*audit, parsed.audit_thread);
    }
    const auto groups = j.find("function_groups");
    if (groups != j.end() && groups->is_array()) {
        std::vector<FunctionGroup> parsed_groups;
        for (const auto& item : *groups) {
            FunctionGroup group;
            from_json(item, group);
            parsed_groups.push_back(std::move(group));
        }
        parsed.function_groups = std::move(parsed_groups);
    }
    const auto priorities = j.find("requester_priorities");
    if (priorities != j.end() && priorities->is_array()) {
        std::vector<RequesterPriority> parsed_priorities;
        for (const auto& item : *priorities) {
            RequesterPriority priority;
            from_json(item, priority);
            parsed_priorities.push_back(std::move(priority));
        }
        parsed.requester_priorities = std::move(parsed_priorities);
    }
    const auto machines = j.find("state_machines");
    if (machines != j.end() && machines->is_array()) {
        std::vector<LightweightStateMachineConfig> parsed_machines;
        for (const auto& item : *machines) {
            LightweightStateMachineConfig machine;
            from_json(item, machine);
            parsed_machines.push_back(std::move(machine));
        }
        parsed.state_machines = std::move(parsed_machines);
    }
    manifest = std::move(parsed);
}

} // namespace nexigen::sm
