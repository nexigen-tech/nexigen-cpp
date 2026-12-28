// nexigen::sm — lightweight declarative state machine
// (change p3-lightweight-state-machine).
#include <nexigen/sm/lightweight_state_machine.hpp>

#include <algorithm>
#include <format>
#include <utility>

#include <nexigen/core/json_field.hpp>

namespace nexigen::sm {

namespace {

void read_index_array(const nlohmann::json& object, const char* key,
                      std::vector<std::uint32_t>& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array()) {
        return;
    }
    std::vector<std::uint32_t> parsed;
    for (const auto& item : *it) {
        if (item.is_number_unsigned()) {
            parsed.push_back(item.get<std::uint32_t>());
        }
    }
    out = std::move(parsed);
}

void read_string_array(const nlohmann::json& object, const char* key,
                       std::vector<std::string>& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array()) {
        return;
    }
    std::vector<std::string> parsed;
    for (const auto& item : *it) {
        if (item.is_string()) {
            parsed.push_back(item.get<std::string>());
        }
    }
    out = std::move(parsed);
}

[[nodiscard]] bool states_contain(const std::vector<std::string>& states,
                                  std::string_view name) noexcept {
    return std::find(states.begin(), states.end(), name) != states.end();
}

} // namespace

std::string LsmAction::to_string() const {
    return std::format("LsmAction(type={}, function_group={}, target_state={})",
                       nexigen::sm::to_string(type), function_group, target_state);
}

std::string LsmTransition::to_string() const {
    return std::format("LsmTransition(from={}, to={}, actions={})", from, to, actions.size());
}

std::string LsmErrorRecovery::to_string() const {
    return std::format("LsmErrorRecovery(from={}, fallback_state={}, actions={})", from,
                       fallback_state, actions.size());
}

std::string LsmOnState::to_string() const {
    return std::format("LsmOnState(state={}, actions={})", state, actions.size());
}

std::string LightweightStateMachineConfig::to_string() const {
    std::string triggers;
    for (std::size_t i = 0; i < on_state.size(); ++i) {
        if (i != 0U) {
            triggers += ", ";
        }
        triggers += on_state[i].state + ":[";
        for (std::size_t action = 0; action < on_state[i].actions.size(); ++action) {
            if (action != 0U) {
                triggers += ",";
            }
            triggers += std::to_string(on_state[i].actions[action]);
        }
        triggers += "]";
    }
    return std::format("LightweightStateMachineConfig(name={}, function_group={}, states={}, "
                       "transitions={}, actions={}, recovery={}, on_state=[{}])",
                       name, function_group, states.size(), transitions.size(), actions.size(),
                       error_recovery.size(), triggers);
}

[[nodiscard]] bool valid_action_indices(const std::vector<LsmAction>& actions,
                                        const std::vector<std::uint32_t>& indices) noexcept {
    return std::all_of(indices.begin(), indices.end(),
                       [&actions](std::uint32_t index) { return index < actions.size(); });
}

[[nodiscard]] bool has_duplicate_states(const std::vector<std::string>& states) noexcept {
    for (std::size_t i = 0; i < states.size(); ++i) {
        for (std::size_t j = i + 1; j < states.size(); ++j) {
            if (states[i] == states[j]) {
                return true;
            }
        }
    }
    return false;
}

[[nodiscard]] bool valid_transition(const std::vector<std::string>& states,
                                    const std::vector<LsmAction>& actions,
                                    const LsmTransition& transition) noexcept {
    return states_contain(states, transition.from) && states_contain(states, transition.to) &&
           valid_action_indices(actions, transition.actions);
}

[[nodiscard]] bool valid_recovery(const std::vector<std::string>& states,
                                  const std::vector<LsmAction>& actions,
                                  const LsmErrorRecovery& rule) noexcept {
    return states_contain(states, rule.from) && states_contain(states, rule.fallback_state) &&
           valid_action_indices(actions, rule.actions);
}

[[nodiscard]] bool valid_on_state(const std::vector<std::string>& states,
                                  const std::vector<LsmAction>& actions,
                                  const LsmOnState& entry) noexcept {
    return states_contain(states, entry.state) && valid_action_indices(actions, entry.actions);
}

template <class Item, class Validator>
[[nodiscard]] bool all_valid(const std::vector<Item>& items, const std::vector<std::string>& states,
                             const std::vector<LsmAction>& actions, Validator validator) noexcept {
    return std::all_of(items.begin(), items.end(),
                       [&](const Item& item) { return validator(states, actions, item); });
}

core::Status LightweightStateMachineConfig::validate() const noexcept {
    if (name.empty() || function_group.empty() || states.empty() ||
        !states_contain(states, initial_state) || has_duplicate_states(states)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!all_valid(transitions, states, actions, valid_transition)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!all_valid(error_recovery, states, actions, valid_recovery)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!all_valid(on_state, states, actions, valid_on_state)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

LightweightStateMachine::LightweightStateMachine(LightweightStateMachineConfig config,
                                                 LsmActionSink& sink) noexcept
    : config_(std::move(config)), sink_(&sink), current_(config_.initial_state) {}

core::Result<LightweightStateMachine>
LightweightStateMachine::create(LightweightStateMachineConfig config,
                                LsmActionSink& sink) noexcept {
    if (const core::Status valid = config.validate(); !valid) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return LightweightStateMachine(std::move(config), sink);
}

core::Status LightweightStateMachine::run_actions(const std::vector<std::uint32_t>& indices,
                                                  std::string_view requester_id) {
    for (const std::uint32_t index : indices) {
        const LsmAction& action = config_.actions[index];
        switch (action.type) {
            case LsmActionType::None: break;
            case LsmActionType::RequestFunctionGroupState:
                if (const core::Status status = sink_->request_state(
                        action.function_group, action.target_state, requester_id);
                    !status) {
                    return status;
                }
                break;
            case LsmActionType::PublishState:
                if (const core::Status status =
                        sink_->publish_state(action.function_group, action.target_state);
                    !status) {
                    return status;
                }
                break;
        }
    }
    return {};
}

void LightweightStateMachine::recover(std::string_view failed_target,
                                      std::string_view requester_id) {
    for (const LsmErrorRecovery& rule : config_.error_recovery) {
        if (rule.from == failed_target) {
            static_cast<void>(run_actions(rule.actions, requester_id));
            current_ = rule.fallback_state;
            return;
        }
    }
    for (const LsmErrorRecovery& rule : config_.error_recovery) {
        if (rule.from == current_) {
            static_cast<void>(run_actions(rule.actions, requester_id));
            current_ = rule.fallback_state;
            return;
        }
    }
}

bool LightweightStateMachine::reset_to(std::string_view state) noexcept {
    if (!states_contain(config_.states, state)) {
        return false;
    }
    current_ = std::string(state);
    return true;
}

core::Status LightweightStateMachine::run_on_state(std::string_view target,
                                                   std::string_view requester_id) {
    for (const LsmOnState& entry : config_.on_state) {
        if (entry.state != target) {
            continue;
        }
        if (const core::Status actions = run_actions(entry.actions, requester_id); !actions) {
            return actions;
        }
    }
    return {};
}

core::Result<nexigen::contracts::TransitionResult>
LightweightStateMachine::request(std::string_view target, std::string_view requester_id) {
    const auto transition =
        std::find_if(config_.transitions.begin(), config_.transitions.end(),
                     [&](const LsmTransition& candidate) {
                         return candidate.from == current_ && candidate.to == target;
                     });
    if (transition == config_.transitions.end()) {
        return nexigen::contracts::TransitionResult::InvalidGraph;
    }
    if (const core::Status actions = run_actions(transition->actions, requester_id); !actions) {
        recover(target, requester_id);
        return std::unexpected(actions.error());
    }
    // In an LSM runtime the sink confirms the target state with the EM here;
    // terminal failure or timeout skips adoption and every post-state trigger.
    if (const core::Status confirmed =
            sink_->confirm_transition(config_.function_group, target, requester_id);
        !confirmed) {
        recover(target, requester_id);
        return std::unexpected(confirmed.error());
    }
    current_ = std::string(target);
    // Post-state triggers run only after the target state was adopted and the
    // transition's action list (including any EM confirmation) succeeded.
    if (const core::Status triggers = run_on_state(target, requester_id); !triggers) {
        return std::unexpected(triggers.error());
    }
    return nexigen::contracts::TransitionResult::Success;
}

std::string LightweightStateMachine::to_string() const {
    return std::format("LightweightStateMachine(name={}, current={}, states={})", config_.name,
                       current_, config_.states.size());
}

void to_json(nlohmann::json& j, const LsmAction& value) {
    j = nlohmann::json{{"type", nexigen::sm::to_string(value.type)},
                       {"function_group", value.function_group},
                       {"target_state", value.target_state}};
}

void from_json(const nlohmann::json& j, LsmAction& value) noexcept {
    std::string type;
    if (core::json_field::read_string(j, "type", type)) {
        LsmActionType parsed = value.type;
        if (from_string(type, parsed)) {
            value.type = parsed;
        }
    }
    static_cast<void>(core::json_field::read_string(j, "function_group", value.function_group));
    static_cast<void>(core::json_field::read_string(j, "target_state", value.target_state));
}

void to_json(nlohmann::json& j, const LsmTransition& value) {
    j = nlohmann::json{{"from", value.from}, {"to", value.to}, {"actions", value.actions}};
}

void from_json(const nlohmann::json& j, LsmTransition& value) noexcept {
    static_cast<void>(core::json_field::read_string(j, "from", value.from));
    static_cast<void>(core::json_field::read_string(j, "to", value.to));
    read_index_array(j, "actions", value.actions);
}

void to_json(nlohmann::json& j, const LsmErrorRecovery& value) {
    j = nlohmann::json{
        {"from", value.from}, {"fallback_state", value.fallback_state}, {"actions", value.actions}};
}

void from_json(const nlohmann::json& j, LsmErrorRecovery& value) noexcept {
    static_cast<void>(core::json_field::read_string(j, "from", value.from));
    static_cast<void>(core::json_field::read_string(j, "fallback_state", value.fallback_state));
    read_index_array(j, "actions", value.actions);
}

void to_json(nlohmann::json& j, const LsmOnState& value) {
    j = nlohmann::json{{"state", value.state}, {"actions", value.actions}};
}

void from_json(const nlohmann::json& j, LsmOnState& value) noexcept {
    if (!j.is_object()) {
        return;
    }
    const auto state = j.find("state");
    const auto actions = j.find("actions");
    if (state == j.end() || !state->is_string() || actions == j.end() || !actions->is_array()) {
        return;
    }
    std::vector<std::uint32_t> indices;
    for (const auto& item : *actions) {
        if (!item.is_number_unsigned()) {
            return;
        }
        indices.push_back(item.get<std::uint32_t>());
    }
    value.state = state->get<std::string>();
    value.actions = std::move(indices);
}

void to_json(nlohmann::json& j, const LightweightStateMachineConfig& value) {
    nlohmann::json actions = nlohmann::json::array();
    for (const LsmAction& action : value.actions) {
        nlohmann::json entry;
        to_json(entry, action);
        actions.push_back(std::move(entry));
    }
    nlohmann::json transitions = nlohmann::json::array();
    for (const LsmTransition& transition : value.transitions) {
        nlohmann::json entry;
        to_json(entry, transition);
        transitions.push_back(std::move(entry));
    }
    nlohmann::json recovery = nlohmann::json::array();
    for (const LsmErrorRecovery& rule : value.error_recovery) {
        nlohmann::json entry;
        to_json(entry, rule);
        recovery.push_back(std::move(entry));
    }
    nlohmann::json on_state = nlohmann::json::array();
    for (const LsmOnState& entry : value.on_state) {
        nlohmann::json item;
        to_json(item, entry);
        on_state.push_back(std::move(item));
    }
    j = nlohmann::json{{"name", value.name},
                       {"function_group", value.function_group},
                       {"states", value.states},
                       {"initial_state", value.initial_state},
                       {"actions", std::move(actions)},
                       {"transitions", std::move(transitions)},
                       {"error_recovery", std::move(recovery)},
                       {"on_state", std::move(on_state)}};
}

void read_actions_field(const nlohmann::json& j, std::vector<LsmAction>& out) {
    const auto it = j.find("actions");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<LsmAction> parsed;
    for (const auto& entry : *it) {
        LsmAction action;
        from_json(entry, action);
        parsed.push_back(std::move(action));
    }
    out = std::move(parsed);
}

void read_transitions_field(const nlohmann::json& j, std::vector<LsmTransition>& out) {
    const auto it = j.find("transitions");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<LsmTransition> parsed;
    for (const auto& entry : *it) {
        LsmTransition transition;
        from_json(entry, transition);
        parsed.push_back(std::move(transition));
    }
    out = std::move(parsed);
}

void read_recovery_field(const nlohmann::json& j, std::vector<LsmErrorRecovery>& out) {
    const auto it = j.find("error_recovery");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<LsmErrorRecovery> parsed;
    for (const auto& entry : *it) {
        LsmErrorRecovery rule;
        from_json(entry, rule);
        parsed.push_back(std::move(rule));
    }
    out = std::move(parsed);
}

[[nodiscard]] bool parse_on_state_entry(const nlohmann::json& entry, LsmOnState& item) noexcept {
    if (!entry.is_object()) {
        return false;
    }
    const auto state = entry.find("state");
    const auto actions = entry.find("actions");
    if (state == entry.end() || !state->is_string() || actions == entry.end() ||
        !actions->is_array()) {
        return false;
    }
    for (const auto& index : *actions) {
        if (!index.is_number_unsigned()) {
            return false;
        }
        item.actions.push_back(index.get<std::uint32_t>());
    }
    item.state = state->get<std::string>();
    return true;
}

void read_on_state_field(const nlohmann::json& j, std::vector<LsmOnState>& out) {
    const auto it = j.find("on_state");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::vector<LsmOnState> parsed;
    for (const auto& entry : *it) {
        LsmOnState item;
        if (!parse_on_state_entry(entry, item)) {
            return;
        }
        parsed.push_back(std::move(item));
    }
    out = std::move(parsed);
}

void from_json(const nlohmann::json& j, LightweightStateMachineConfig& value) noexcept {
    static_cast<void>(core::json_field::read_string(j, "name", value.name));
    static_cast<void>(core::json_field::read_string(j, "function_group", value.function_group));
    read_string_array(j, "states", value.states);
    static_cast<void>(core::json_field::read_string(j, "initial_state", value.initial_state));
    read_actions_field(j, value.actions);
    read_transitions_field(j, value.transitions);
    read_recovery_field(j, value.error_recovery);
    read_on_state_field(j, value.on_state);
}

} // namespace nexigen::sm
