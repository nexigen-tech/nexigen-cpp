// Layout and representation golden test for the payloads moved by
// `layering-contracts` (task 3.2; design D3).
//
// The values below were recorded against the pre-move types in
// `nexigen::exec`, `nexigen::phm` and `nexigen::sm`. Moving a payload into
// `nexigen::contracts` must not change its size, alignment, member offsets,
// `to_string()`, `std::formatter` or `nlohmann::json` form. The frozen mangled
// name pins the iceoryx2 type identity (`__cxx__abi__<typeid(T).name()>`, see
// design.md Risks) so an accidental later move of a payload is caught.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>

#include <nlohmann/json.hpp>

#include <nexigen/core/concepts/message_concept.hpp>
#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/contracts/recovery_outcome.hpp>
#include <nexigen/contracts/recovery_reason.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/recovery_notification.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__);   \
        }                                                                                          \
    } while (false)

template <class T> void check_layout(std::size_t size, std::size_t alignment, const char* name) {
    NX_CHECK(sizeof(T) == size);
    NX_CHECK(alignof(T) == alignment);
    // The iceoryx2 payload identity is the mangled C++ name; in a COM build
    // this test inherits -frtti from nexigen_options (ADR 0048), so the pin
    // can call `typeid` without a local source override or linking transport.
#if defined(NEXIGEN_CONTRACTS_COM)
    NX_CHECK(std::string_view(typeid(T).name()) == name);
#else
    static_cast<void>(name);
#endif
}

template <class E> void check_enum(E value, std::string_view text) {
    static_assert(std::is_enum_v<E>);
    const std::string expected(text);
    NX_CHECK(to_string(value) == text);
    const std::string dumped = nlohmann::json(value).dump();
    NX_CHECK(dumped == "\"" + expected + "\"");
    E parsed{};
    from_json(nlohmann::json(expected), parsed);
    NX_CHECK(parsed == value);
}

template <class T> void check_message() {
    static_assert(nexigen::core::concepts::Message<T>);
}

} // namespace

int main() {
    using nexigen::contracts::AppState;
    using nexigen::contracts::InitialRootStateTransitionResultResponse;
    using nexigen::contracts::StateAck;
    using nexigen::contracts::StateCommand;
    using nexigen::contracts::StateResult;
    using nexigen::contracts::RecoveryAck;
    using nexigen::contracts::RecoveryAction;
    using nexigen::contracts::RecoveryOutcome;
    using nexigen::contracts::RecoveryReason;
    using nexigen::contracts::RecoveryRequest;
    using nexigen::contracts::RecoveryResponse;
    using nexigen::contracts::GroupStatePayload;
    using nexigen::contracts::RecoveryNotification;
    using nexigen::contracts::TransitionResult;
    using nexigen::contracts::TriggerRequest;
    using nexigen::contracts::TriggerResponse;

    // --- layout, alignment and transport type identity ---------------------
    check_layout<AppState>(1, 1, "N7nexigen9contracts8AppStateE");
    check_layout<StateResult>(1, 1, "N7nexigen9contracts11StateResultE");
    check_layout<StateAck>(8, 4, "N7nexigen9contracts8StateAckE");
    check_layout<StateCommand>(104, 8, "N7nexigen9contracts12StateCommandE");
    check_layout<InitialRootStateTransitionResultResponse>(
        1, 1, "N7nexigen9contracts40InitialRootStateTransitionResultResponseE");
    check_layout<RecoveryReason>(1, 1, "N7nexigen9contracts14RecoveryReasonE");
    check_layout<RecoveryAction>(1, 1, "N7nexigen9contracts14RecoveryActionE");
    check_layout<RecoveryOutcome>(1, 1, "N7nexigen9contracts15RecoveryOutcomeE");
    check_layout<RecoveryRequest>(88, 8, "N7nexigen9contracts15RecoveryRequestE");
    check_layout<RecoveryResponse>(16, 8, "N7nexigen9contracts16RecoveryResponseE");
    check_layout<RecoveryAck>(16, 8, "N7nexigen9contracts11RecoveryAckE");
    check_layout<GroupStatePayload>(32, 1, "N7nexigen9contracts17GroupStatePayloadE");
    check_layout<RecoveryNotification>(40, 8, "N7nexigen9contracts20RecoveryNotificationE");
    check_layout<TriggerRequest>(96, 1, "N7nexigen9contracts14TriggerRequestE");
    check_layout<TriggerResponse>(1, 1, "N7nexigen9contracts15TriggerResponseE");
    check_layout<TransitionResult>(1, 1, "N7nexigen9contracts16TransitionResultE");

    NX_CHECK(offsetof(StateAck, accepted) == 0U);
    NX_CHECK(offsetof(StateAck, result) == 4U);
    NX_CHECK(offsetof(StateCommand, function_group) == 0U);
    NX_CHECK(offsetof(StateCommand, target_state) == 32U);
    NX_CHECK(offsetof(StateCommand, requester_id) == 64U);
    NX_CHECK(offsetof(StateCommand, request_id) == 96U);
    NX_CHECK(offsetof(InitialRootStateTransitionResultResponse, result) == 0U);
    NX_CHECK(offsetof(RecoveryRequest, action) == 0U);
    NX_CHECK(offsetof(RecoveryRequest, request_id) == 8U);
    NX_CHECK(offsetof(RecoveryRequest, pid) == 16U);
    NX_CHECK(offsetof(RecoveryRequest, name) == 20U);
    NX_CHECK(offsetof(RecoveryRequest, function_group) == 52U);
    NX_CHECK(offsetof(RecoveryResponse, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryResponse, outcome) == 8U);
    NX_CHECK(offsetof(RecoveryResponse, reason) == 9U);
    NX_CHECK(offsetof(RecoveryAck, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryAck, outcome) == 8U);
    NX_CHECK(offsetof(RecoveryAck, reason) == 9U);
    NX_CHECK(offsetof(GroupStatePayload, state) == 0U);
    NX_CHECK(offsetof(RecoveryNotification, request_id) == 0U);
    NX_CHECK(offsetof(RecoveryNotification, function_group) == 8U);
    NX_CHECK(offsetof(TriggerRequest, function_group) == 0U);
    NX_CHECK(offsetof(TriggerRequest, target_state) == 32U);
    NX_CHECK(offsetof(TriggerRequest, requester_id) == 64U);
    NX_CHECK(offsetof(TriggerResponse, result) == 0U);

    // --- the zero-copy payload contract ------------------------------------
    check_message<StateAck>();
    check_message<StateCommand>();
    check_message<InitialRootStateTransitionResultResponse>();
    check_message<RecoveryRequest>();
    check_message<RecoveryResponse>();
    check_message<RecoveryAck>();
    check_message<GroupStatePayload>();
    check_message<RecoveryNotification>();
    check_message<TriggerRequest>();
    check_message<TriggerResponse>();

    // --- enum vocabulary, JSON and formatter -------------------------------
    check_enum(AppState::Running, "running");
    check_enum(AppState::Restarting, "restarting");
    check_enum(AppState::Exited, "exited");
    check_enum(AppState::Stopped, "stopped");
    check_enum(AppState::Failed, "failed");
    check_enum(AppState::Unknown, "unknown");

    check_enum(StateResult::Success, "success");
    check_enum(StateResult::InProgress, "in_progress");
    check_enum(StateResult::OperationFailed, "operation_failed");
    check_enum(StateResult::OperationCanceled, "operation_canceled");
    check_enum(StateResult::UnexpectedTermination, "unexpected_termination");
    check_enum(StateResult::InvalidTransition, "invalid_transition");
    check_enum(StateResult::InvalidArgument, "invalid_argument");
    check_enum(StateResult::AccessDenied, "access_denied");
    NX_CHECK(std::format("{}", StateResult::InProgress) == "in_progress");

    check_enum(RecoveryReason::None, "None");
    check_enum(RecoveryReason::UnknownProcess, "UnknownProcess");
    check_enum(RecoveryReason::UnknownGroup, "UnknownGroup");
    check_enum(RecoveryReason::NotOperational, "NotOperational");
    check_enum(RecoveryReason::AlreadyRestarting, "AlreadyRestarting");
    check_enum(RecoveryReason::InvalidAction, "InvalidAction");
    check_enum(RecoveryReason::NoSafeState, "NoSafeState");
    check_enum(RecoveryReason::EmUnavailable, "EmUnavailable");
    check_enum(RecoveryReason::EmRejected, "EmRejected");
    check_enum(RecoveryReason::SystemError, "SystemError");

    check_enum(RecoveryAction::RestartProcess, "RestartProcess");
    check_enum(RecoveryAction::SwitchFunctionGroupState, "SwitchFunctionGroupState");
    check_enum(RecoveryAction::TriggerWatchdogReset, "TriggerWatchdogReset");

    check_enum(RecoveryOutcome::Accepted, "Accepted");
    check_enum(RecoveryOutcome::InProgress, "InProgress");
    check_enum(RecoveryOutcome::Rejected, "Rejected");

    check_enum(TransitionResult::Success, "Success");
    check_enum(TransitionResult::RejectedByPriority, "RejectedByPriority");
    check_enum(TransitionResult::RejectedByUpdate, "RejectedByUpdate");
    check_enum(TransitionResult::InvalidGraph, "InvalidGraph");
    check_enum(TransitionResult::Timeout, "Timeout");
    check_enum(TransitionResult::ActionFailed, "ActionFailed");

    // --- payload text, formatter and JSON golden ---------------------------
    const StateAck ack{1, StateResult::InProgress};
    NX_CHECK(ack.to_string() == "StateAck(accepted=1, result=in_progress)");
    NX_CHECK(std::format("{}", ack) == "StateAck(accepted=1, result=in_progress)");

    StateCommand command{};
    std::snprintf(command.function_group, sizeof(command.function_group), "%s", "Drive");
    std::snprintf(command.target_state, sizeof(command.target_state), "%s", "Running");
    std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "sm");
    command.request_id = 42U;
    NX_CHECK(command.to_string() ==
             "StateCommand(function_group=Drive, target_state=Running, requester_id=sm, "
             "request_id=42)");
    NX_CHECK(std::format("{}", command) == command.to_string());

    InitialRootStateTransitionResultResponse root_response{StateResult::Success};
    NX_CHECK(root_response.to_string() ==
             "InitialRootStateTransitionResultResponse(result=success)");
    NX_CHECK(std::format("{}", root_response) == root_response.to_string());
    NX_CHECK(nlohmann::json(root_response).dump() == "{\"result\":\"success\"}");
    {
        InitialRootStateTransitionResultResponse parsed{StateResult::InvalidArgument};
        from_json(nlohmann::json{{"result", "in_progress"}}, parsed);
        NX_CHECK(parsed.result == StateResult::InProgress);
    }

    RecoveryRequest request{};
    request.action = RecoveryAction::SwitchFunctionGroupState;
    request.request_id = 7U;
    request.pid = 1234U;
    std::snprintf(request.name, sizeof(request.name), "%s", "worker");
    std::snprintf(request.function_group, sizeof(request.function_group), "%s", "Drive");
    NX_CHECK(request.to_string() ==
             "RecoveryRequest(request_id=7, action=SwitchFunctionGroupState, pid=1234, "
             "name=worker, function_group=Drive)");
    NX_CHECK(std::format("{}", request) == request.to_string());
    const std::string request_json = nlohmann::json(request).dump();
    NX_CHECK(request_json ==
             "{\"action\":\"SwitchFunctionGroupState\",\"function_group\":\"Drive\","
             "\"name\":\"worker\",\"pid\":1234,\"request_id\":7}");
    {
        RecoveryRequest parsed{};
        from_json(nlohmann::json::parse(request_json), parsed);
        NX_CHECK(parsed.action == RecoveryAction::SwitchFunctionGroupState);
        NX_CHECK(parsed.request_id == 7U);
        NX_CHECK(parsed.pid == 1234U);
        NX_CHECK(std::string(parsed.name) == "worker");
        NX_CHECK(std::string(parsed.function_group) == "Drive");
    }

    const RecoveryResponse response{9U, RecoveryOutcome::Rejected, RecoveryReason::NotOperational};
    NX_CHECK(response.to_string() ==
             "RecoveryResponse(request_id=9, outcome=Rejected, reason=NotOperational)");
    NX_CHECK(std::format("{}", response) == response.to_string());
    NX_CHECK(nlohmann::json(response).dump() ==
             "{\"outcome\":\"Rejected\",\"reason\":\"NotOperational\",\"request_id\":9}");
    {
        RecoveryResponse parsed{};
        from_json(nlohmann::json::parse(nlohmann::json(response).dump()), parsed);
        NX_CHECK(parsed.request_id == 9U);
        NX_CHECK(parsed.outcome == RecoveryOutcome::Rejected);
        NX_CHECK(parsed.reason == RecoveryReason::NotOperational);
    }

    const RecoveryAck recovery_ack{11U, RecoveryOutcome::InProgress, RecoveryReason::None};
    NX_CHECK(recovery_ack.to_string() ==
             "RecoveryAck(request_id=11, outcome=InProgress, reason=None)");
    NX_CHECK(std::format("{}", recovery_ack) == recovery_ack.to_string());
    NX_CHECK(nlohmann::json(recovery_ack).dump() ==
             "{\"outcome\":\"InProgress\",\"reason\":\"None\",\"request_id\":11}");
    {
        RecoveryAck parsed{};
        from_json(nlohmann::json::parse(nlohmann::json(recovery_ack).dump()), parsed);
        NX_CHECK(parsed.request_id == 11U);
        NX_CHECK(parsed.outcome == RecoveryOutcome::InProgress);
        NX_CHECK(parsed.reason == RecoveryReason::None);
    }

    GroupStatePayload group_state{};
    std::snprintf(group_state.state, sizeof(group_state.state), "%s", "SafeState");
    NX_CHECK(group_state.to_string() == "GroupStatePayload(state=SafeState)");

    RecoveryNotification notification{5U};
    std::snprintf(notification.function_group, sizeof(notification.function_group), "%s", "Drive");
    NX_CHECK(notification.to_string() == "RecoveryNotification(request_id=5, "
                                         "function_group=Drive)");
    NX_CHECK(std::format("{}", notification) == notification.to_string());

    TriggerRequest trigger_request{};
    std::snprintf(trigger_request.function_group, sizeof(trigger_request.function_group), "%s",
                  "Drive");
    std::snprintf(trigger_request.target_state, sizeof(trigger_request.target_state), "%s",
                  "Running");
    std::snprintf(trigger_request.requester_id, sizeof(trigger_request.requester_id), "%s", "sm");
    NX_CHECK(trigger_request.to_string() ==
             "TriggerRequest(function_group=Drive, target_state=Running, requester_id=sm)");
    NX_CHECK(std::format("{}", trigger_request) == trigger_request.to_string());

    const TriggerResponse trigger_response{TransitionResult::RejectedByUpdate};
    NX_CHECK(trigger_response.to_string() == "TriggerResponse(result=RejectedByUpdate)");
    NX_CHECK(std::format("{}", trigger_response) == trigger_response.to_string());

    // --- application readiness helper (pure contracts vocabulary) ----------
    NX_CHECK(nexigen::contracts::application_state_service("run-42", "demo") ==
             "Nexigen/run-42/EM/State/demo");
    NX_CHECK(nexigen::contracts::application_state_service("", "demo").empty());
    NX_CHECK(nexigen::contracts::application_state_service("run-42", "").empty());

    // --- hostile JSON leaves each payload unchanged ------------------------
    // Each branch below is an early return in from_json; a malformed input
    // must not partially assign the destination.
    {
        RecoveryRequest hostile_request{};
        hostile_request.action = RecoveryAction::SwitchFunctionGroupState;
        hostile_request.request_id = 7U;
        from_json(nlohmann::json::array(), hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"name", "worker"}, {"function_group", "Drive"}}, hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(
            nlohmann::json{{"action", "Bogus"}, {"name", "worker"}, {"function_group", "Drive"}},
            hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"action", "RestartProcess"}, {"function_group", "Drive"}},
                  hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        from_json(nlohmann::json{{"action", "RestartProcess"}, {"name", "worker"}},
                  hostile_request);
        NX_CHECK(hostile_request.action == RecoveryAction::SwitchFunctionGroupState);
        NX_CHECK(hostile_request.request_id == 7U);
    }
    {
        RecoveryResponse hostile_response{9U, RecoveryOutcome::Rejected,
                                          RecoveryReason::NotOperational};
        from_json(nlohmann::json::array(), hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"reason", "None"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Bogus"}, {"reason", "None"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Rejected"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        from_json(nlohmann::json{{"outcome", "Rejected"}, {"reason", "Bogus"}}, hostile_response);
        NX_CHECK(hostile_response.outcome == RecoveryOutcome::Rejected);
        NX_CHECK(hostile_response.request_id == 9U);
    }
    {
        RecoveryAck hostile_ack{11U, RecoveryOutcome::InProgress, RecoveryReason::None};
        from_json(nlohmann::json::array(), hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"reason", "None"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "Bogus"}, {"reason", "None"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "InProgress"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        from_json(nlohmann::json{{"outcome", "InProgress"}, {"reason", "Bogus"}}, hostile_ack);
        NX_CHECK(hostile_ack.outcome == RecoveryOutcome::InProgress);
        NX_CHECK(hostile_ack.request_id == 11U);
    }
    {
        InitialRootStateTransitionResultResponse hostile_root{StateResult::Success};
        from_json(nlohmann::json{{"result", 5}}, hostile_root);
        NX_CHECK(hostile_root.result == StateResult::Success);
    }

    if (g_failures != 0) {
        std::fprintf(stderr, "payload golden: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("payload golden: %d checks passed\n", g_checks);
    return 0;
}
