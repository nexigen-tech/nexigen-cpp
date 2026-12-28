// nexigen::sm — cold-path state-management manifest serialization (change
// add-sm).
#include <nexigen/core/json_field.hpp>
#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/contracts/root_function_group.hpp>
#include <nexigen/sm/sm_manifest.hpp>

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

namespace nexigen::sm {

std::string StartRequirement::to_string() const {
    return std::format("StartRequirement(group={}, state={})", group, state);
}

std::string AllowedTransition::to_string() const {
    return std::format("AllowedTransition(from={}, to={})", from, to);
}

std::string FunctionGroup::to_string() const {
    std::string guards;
    for (std::size_t i = 0; i < start_requires.size(); ++i) {
        if (i != 0U) {
            guards += ", ";
        }
        guards += start_requires[i].group + ":" + start_requires[i].state;
    }
    return std::format("FunctionGroup(name={}, states={}, transitions={}, start_requires=[{}], "
                       "transition_max_time_ms={}, preparation_timeout_ms={})",
                       name, states.size(), allowed_transitions.size(), guards,
                       transition_max_time_ms, preparation_timeout_ms);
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
        out += function_groups[i].to_string();
    }
    out += "], metrics_flush_interval_ms=" + std::to_string(metrics_flush_interval_ms);
    out += ", main_thread=" + main_thread.to_string();
    out += ", bg_thread=" + bg_thread.to_string();
    out += ", audit_thread=" + audit_thread.to_string();
    out += ", lock_memory=" + std::string(lock_memory ? "true" : "false");
    out += ", telemetry_spool_path=" + telemetry_spool_path;
    out += ", telemetry_spool_max_bytes=" + std::to_string(telemetry_spool_max_bytes) + ")";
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

[[nodiscard]] bool root_state_known(std::string_view state) noexcept {
    for (const std::string_view candidate : contracts::root_function_group_states()) {
        if (candidate == state) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool has_dependency_cycle(const SmManifest& manifest) noexcept {
    const std::size_t count = manifest.function_groups.size();
    std::vector<std::uint8_t> state(count, 0U); // 0 = new, 1 = visiting, 2 = done
    const auto visit = [&](auto&& self, std::size_t index) -> bool {
        state[index] = 1U;
        for (const StartRequirement& requirement : manifest.function_groups[index].start_requires) {
            if (requirement.group == contracts::k_root_function_group_name) {
                continue;
            }
            for (std::size_t target = 0; target < count; ++target) {
                if (manifest.function_groups[target].name != requirement.group) {
                    continue;
                }
                if (state[target] == 1U) {
                    return true;
                }
                if (state[target] == 0U && self(self, target)) {
                    return true;
                }
                break;
            }
        }
        state[index] = 2U;
        return false;
    };
    for (std::size_t index = 0; index < count; ++index) {
        if (state[index] == 0U && visit(visit, index)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] core::Status validate_start_requirements(const SmManifest& manifest) noexcept {
    for (const FunctionGroup& group : manifest.function_groups) {
        for (const StartRequirement& requirement : group.start_requires) {
            if (requirement.group.empty() || requirement.state.empty()) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
            if (requirement.group == contracts::k_root_function_group_name) {
                if (!root_state_known(requirement.state)) {
                    return std::unexpected(core::ErrorCode::InvalidArgument);
                }
                continue;
            }
            const FunctionGroup* target = find_group(manifest, requirement.group);
            if (target == nullptr || std::find(target->states.begin(), target->states.end(),
                                               requirement.state) == target->states.end()) {
                return std::unexpected(core::ErrorCode::InvalidArgument);
            }
        }
    }
    if (has_dependency_cycle(manifest)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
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

[[nodiscard]] bool parse_spool_fields(const nlohmann::json& j, SmManifest& parsed) noexcept {
    if (const auto spool_path = j.find("telemetry_spool_path"); spool_path != j.end()) {
        if (!spool_path->is_string()) {
            return false;
        }
        parsed.telemetry_spool_path = spool_path->get<std::string>();
    }
    if (const auto spool_bytes = j.find("telemetry_spool_max_bytes"); spool_bytes != j.end()) {
        if (spool_bytes->is_number_unsigned()) {
            parsed.telemetry_spool_max_bytes = spool_bytes->get<std::uint64_t>();
        } else if (spool_bytes->is_number_integer()) {
            const std::int64_t value = spool_bytes->get<std::int64_t>();
            if (value < 0) {
                parsed.telemetry_spool_max_bytes = 0U; // validation rejects negative budgets
            } else {
                parsed.telemetry_spool_max_bytes = static_cast<std::uint64_t>(value);
            }
        } else {
            return false;
        }
    }
    return true;
}

} // namespace

core::Status validate(const SmManifest& manifest) noexcept {
    if (manifest.telemetry_spool_max_bytes == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!manifest.main_thread.validate().has_value() ||
        !manifest.bg_thread.validate().has_value() ||
        !manifest.audit_thread.validate().has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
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
    if (const core::Status guards = validate_start_requirements(manifest); !guards) {
        return guards;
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

void to_json(nlohmann::json& j, const StartRequirement& requirement) {
    j = nlohmann::json{{"group", requirement.group}, {"state", requirement.state}};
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
    auto requires_json = nlohmann::json::array();
    for (const StartRequirement& requirement : group.start_requires) {
        nlohmann::json r;
        to_json(r, requirement);
        requires_json.push_back(std::move(r));
    }
    j = nlohmann::json{{"name", group.name},
                       {"states", std::move(states)},
                       {"allowed_transitions", std::move(transitions)},
                       {"start_requires", std::move(requires_json)},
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
                       {"main_thread", manifest.main_thread},
                       {"bg_thread", manifest.bg_thread},
                       {"audit_thread", manifest.audit_thread},
                       {"lock_memory", manifest.lock_memory},
                       {"telemetry_spool_path", manifest.telemetry_spool_path},
                       {"telemetry_spool_max_bytes", manifest.telemetry_spool_max_bytes}};
}

void from_json(const nlohmann::json& j, StartRequirement& requirement) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string group;
    std::string state;
    if (!core::json_field::read_string(j, "group", group) ||
        !core::json_field::read_string(j, "state", state)) {
        return;
    }
    requirement.group = std::move(group);
    requirement.state = std::move(state);
}

void from_json(const nlohmann::json& j, AllowedTransition& transition) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::json_field::read_string(j, "from", transition.from);
    core::json_field::read_string(j, "to", transition.to);
}

[[nodiscard]] bool parse_group_name(const nlohmann::json& j, FunctionGroup& parsed) {
    const auto name = j.find("name");
    if (name == j.end()) {
        return true;
    }
    if (!name->is_string()) {
        return false;
    }
    parsed.name = name->get<std::string>();
    return true;
}

[[nodiscard]] bool parse_group_timing(const nlohmann::json& j, const char* key,
                                      std::uint64_t& target) {
    const auto value = j.find(key);
    if (value == j.end()) {
        return true;
    }
    if (!value->is_number_unsigned()) {
        return false;
    }
    target = value->get<std::uint64_t>();
    return true;
}

[[nodiscard]] bool parse_group_timings(const nlohmann::json& j, FunctionGroup& parsed) {
    return parse_group_timing(j, "transition_max_time_ms", parsed.transition_max_time_ms) &&
           parse_group_timing(j, "preparation_timeout_ms", parsed.preparation_timeout_ms);
}

[[nodiscard]] bool parse_group_application(const nlohmann::json& j, FunctionGroup& parsed) {
    const auto value = j.find("application_group");
    if (value == j.end()) {
        return true;
    }
    if (!value->is_boolean()) {
        return false;
    }
    parsed.application_group = value->get<bool>();
    return true;
}

[[nodiscard]] bool parse_group_states(const nlohmann::json& j, FunctionGroup& parsed) {
    const auto states = j.find("states");
    if (states == j.end()) {
        return true;
    }
    if (!states->is_array()) {
        return false;
    }
    std::vector<std::string> values;
    for (const auto& item : *states) {
        if (!item.is_string()) {
            return false;
        }
        values.push_back(item.get<std::string>());
    }
    parsed.states = std::move(values);
    return true;
}

[[nodiscard]] bool parse_group_transitions(const nlohmann::json& j, FunctionGroup& parsed) {
    const auto transitions = j.find("allowed_transitions");
    if (transitions == j.end()) {
        return true;
    }
    if (!transitions->is_array()) {
        return false;
    }
    std::vector<AllowedTransition> values;
    for (const auto& item : *transitions) {
        if (!item.is_object()) {
            return false;
        }
        AllowedTransition transition;
        from_json(item, transition);
        values.push_back(std::move(transition));
    }
    parsed.allowed_transitions = std::move(values);
    return true;
}

[[nodiscard]] bool parse_group_requires(const nlohmann::json& j, FunctionGroup& parsed) {
    const auto guards = j.find("start_requires");
    if (guards == j.end()) {
        return true;
    }
    if (!guards->is_array()) {
        return false;
    }
    std::vector<StartRequirement> values;
    for (const auto& item : *guards) {
        if (!item.is_object()) {
            return false;
        }
        const auto group_it = item.find("group");
        const auto state_it = item.find("state");
        if (group_it == item.end() || state_it == item.end() || !group_it->is_string() ||
            !state_it->is_string()) {
            return false;
        }
        values.push_back(
            StartRequirement{group_it->get<std::string>(), state_it->get<std::string>()});
    }
    parsed.start_requires = std::move(values);
    return true;
}

void from_json(const nlohmann::json& j, FunctionGroup& group) noexcept {
    if (!j.is_object()) {
        return;
    }
    FunctionGroup parsed = group;
    if (!parse_group_name(j, parsed) || !parse_group_timings(j, parsed) ||
        !parse_group_application(j, parsed) || !parse_group_states(j, parsed) ||
        !parse_group_transitions(j, parsed) || !parse_group_requires(j, parsed)) {
        return;
    }
    group = std::move(parsed);
}

void from_json(const nlohmann::json& j, RequesterPriority& priority) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::json_field::read_string(j, "requester_id", priority.requester_id);
    core::json_field::read_signed(j, "priority", priority.priority);
}

void from_json(const nlohmann::json& j, SmManifest& manifest) noexcept {
    if (!j.is_object()) {
        return;
    }
    SmManifest parsed = manifest;
    if (!parse_spool_fields(j, parsed)) {
        return;
    }
    core::json_field::read_unsigned(j, "metrics_flush_interval_ms",
                                    parsed.metrics_flush_interval_ms);
    core::json_field::read_unsigned(j, "startup_timeout_ms", parsed.startup_timeout_ms);
    if (const auto main = j.find("main_thread"); main != j.end()) {
        from_json(*main, parsed.main_thread);
    }
    if (const auto bg = j.find("bg_thread"); bg != j.end()) {
        from_json(*bg, parsed.bg_thread);
    }
    if (const auto audit = j.find("audit_thread"); audit != j.end()) {
        from_json(*audit, parsed.audit_thread);
    }
    core::json_field::read_bool(j, "lock_memory", parsed.lock_memory);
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
