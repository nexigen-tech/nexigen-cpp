// nexigen::contracts — compiled JSON definitions for the payload vocabulary.
//
// Declared in the public headers with <nlohmann/json_fwd.hpp> (ADR 0034); the
// definitions live here so a consumer that does not serialise never compiles
// the parser. The enum helpers come from core/enum_traits.hpp; the headers
// themselves stay on core/enum_engine.hpp.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

#include <nexigen/contracts/application_phase.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/contracts/recovery_outcome.hpp>
#include <nexigen/contracts/recovery_reason.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/contracts/transition_result.hpp>

namespace nexigen::contracts {

void to_json(nlohmann::json& j, const ApplicationPhase phase) {
    core::mandate::enum_to_json(j, phase);
}

void from_json(const nlohmann::json& j, ApplicationPhase& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, AppState value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, AppState& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const RecoveryAction value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecoveryAction& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const RecoveryOutcome value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecoveryOutcome& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const RecoveryReason value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, RecoveryReason& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, StateResult value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, StateResult& value) noexcept {
    core::mandate::enum_from_json(j, value);
}

void to_json(nlohmann::json& j, const TransitionResult value) {
    core::mandate::enum_to_json(j, value);
}

void from_json(const nlohmann::json& j, TransitionResult& out) noexcept {
    core::mandate::enum_from_json(j, out);
}

void to_json(nlohmann::json& j, const RecoveryAck& value) {
    j = nlohmann::json{{"request_id", value.request_id},
                       {"outcome", nexigen::contracts::to_string(value.outcome)},
                       {"reason", nexigen::contracts::to_string(value.reason)}};
}

void from_json(const nlohmann::json& j, RecoveryAck& value) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string outcome;
    if (!core::json_field::read_string(j, "outcome", outcome)) {
        return;
    }
    RecoveryOutcome parsed_outcome = value.outcome;
    if (!from_string(outcome, parsed_outcome)) {
        return;
    }
    std::string reason;
    if (!core::json_field::read_string(j, "reason", reason)) {
        return;
    }
    RecoveryReason parsed_reason = value.reason;
    if (!from_string(reason, parsed_reason)) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "request_id", value.request_id));
    value.outcome = parsed_outcome;
    value.reason = parsed_reason;
}

void to_json(nlohmann::json& j, const RecoveryRequest& request) {
    j = nlohmann::json{{"action", nexigen::contracts::to_string(request.action)},
                       {"request_id", request.request_id},
                       {"pid", request.pid},
                       {"name", request.name},
                       {"function_group", request.function_group}};
}

void from_json(const nlohmann::json& j, RecoveryRequest& request) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string action;
    if (!core::json_field::read_string(j, "action", action)) {
        return;
    }
    RecoveryAction parsed_action = request.action;
    if (!from_string(action, parsed_action)) {
        return;
    }
    std::string name;
    if (!core::json_field::read_string(j, "name", name)) {
        return;
    }
    std::string function_group;
    if (!core::json_field::read_string(j, "function_group", function_group)) {
        return;
    }
    request.action = parsed_action;
    static_cast<void>(core::json_field::read_unsigned(j, "request_id", request.request_id));
    static_cast<void>(core::json_field::read_unsigned(j, "pid", request.pid));
    std::snprintf(request.name, sizeof(request.name), "%s", name.c_str());
    std::snprintf(request.function_group, sizeof(request.function_group), "%s",
                  function_group.c_str());
}

void to_json(nlohmann::json& j, const RecoveryResponse& value) {
    j = nlohmann::json{{"request_id", value.request_id},
                       {"outcome", nexigen::contracts::to_string(value.outcome)},
                       {"reason", nexigen::contracts::to_string(value.reason)}};
}

void from_json(const nlohmann::json& j, RecoveryResponse& value) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string outcome;
    if (!core::json_field::read_string(j, "outcome", outcome)) {
        return;
    }
    RecoveryOutcome parsed_outcome = value.outcome;
    if (!from_string(outcome, parsed_outcome)) {
        return;
    }
    std::string reason;
    if (!core::json_field::read_string(j, "reason", reason)) {
        return;
    }
    RecoveryReason parsed_reason = value.reason;
    if (!from_string(reason, parsed_reason)) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "request_id", value.request_id));
    value.outcome = parsed_outcome;
    value.reason = parsed_reason;
}

void to_json(nlohmann::json& j, const InitialRootStateTransitionResultResponse& response) {
    j = nlohmann::json{{"result", nexigen::contracts::to_string(response.result)}};
}

void from_json(const nlohmann::json& j,
               InitialRootStateTransitionResultResponse& response) noexcept {
    std::string result;
    if (!core::json_field::read_string(j, "result", result)) {
        return;
    }
    StateResult parsed = response.result;
    if (from_string(result, parsed)) {
        response.result = parsed;
    }
}

} // namespace nexigen::contracts
