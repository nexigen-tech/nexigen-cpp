// Source-compatibility test for the forwarding shims left at the pre-move
// `exec` paths (spec contracts/shared-contracts, "Old include paths and names
// keep compiling through shims"). This is the only repository file besides the
// packaging consumer that may include a marked shim.
#include <type_traits>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/state_result.hpp>
#include <nexigen/exec/app_state.hpp>
#include <nexigen/exec/root_state_query.hpp>
#include <nexigen/exec/state_ack.hpp>
#include <nexigen/exec/state_command.hpp>
#include <nexigen/exec/state_result.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/contracts/recovery_action.hpp>
#include <nexigen/contracts/recovery_outcome.hpp>
#include <nexigen/contracts/recovery_reason.hpp>
#include <nexigen/contracts/recovery_request.hpp>
#include <nexigen/contracts/recovery_response.hpp>
#include <nexigen/phm/recovery_ack.hpp>
#include <nexigen/phm/recovery_action.hpp>
#include <nexigen/phm/recovery_outcome.hpp>
#include <nexigen/phm/recovery_reason.hpp>
#include <nexigen/phm/recovery_request.hpp>
#include <nexigen/phm/recovery_response.hpp>
#include <nexigen/contracts/group_state_payload.hpp>
#include <nexigen/contracts/recovery_notification.hpp>
#include <nexigen/contracts/transition_result.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>
#include <nexigen/sm/group_state_payload.hpp>
#include <nexigen/sm/recovery_notification.hpp>
#include <nexigen/sm/transition_result.hpp>
#include <nexigen/sm/trigger_request.hpp>
#include <nexigen/sm/trigger_response.hpp>

#if defined(NEXIGEN_CONTRACTS_COM)
#include <nexigen/contracts/application_state.hpp>
#include <nexigen/exec/application_state.hpp>
static_assert(std::is_same_v<nexigen::exec::ApplicationStateReporter,
                             nexigen::contracts::ApplicationStateReporter>);
static_assert(std::is_same_v<decltype(&nexigen::exec::application_state_service),
                             decltype(&nexigen::contracts::application_state_service)>);
#endif

static_assert(std::is_same_v<nexigen::exec::AppState, nexigen::contracts::AppState>);
static_assert(std::is_same_v<nexigen::exec::StateResult, nexigen::contracts::StateResult>);
static_assert(std::is_same_v<nexigen::exec::StateAck, nexigen::contracts::StateAck>);
static_assert(std::is_same_v<nexigen::exec::StateCommand, nexigen::contracts::StateCommand>);
static_assert(std::is_same_v<nexigen::exec::InitialRootStateTransitionResultResponse,
                             nexigen::contracts::InitialRootStateTransitionResultResponse>);

static_assert(std::is_same_v<nexigen::phm::RecoveryReason, nexigen::contracts::RecoveryReason>);
static_assert(std::is_same_v<nexigen::phm::RecoveryAction, nexigen::contracts::RecoveryAction>);
static_assert(std::is_same_v<nexigen::phm::RecoveryOutcome, nexigen::contracts::RecoveryOutcome>);
static_assert(std::is_same_v<nexigen::phm::RecoveryRequest, nexigen::contracts::RecoveryRequest>);
static_assert(std::is_same_v<nexigen::phm::RecoveryResponse, nexigen::contracts::RecoveryResponse>);
static_assert(std::is_same_v<nexigen::phm::RecoveryAck, nexigen::contracts::RecoveryAck>);

static_assert(
    std::is_same_v<nexigen::sm::GroupStatePayload, nexigen::contracts::GroupStatePayload>);
static_assert(
    std::is_same_v<nexigen::sm::RecoveryNotification, nexigen::contracts::RecoveryNotification>);
static_assert(std::is_same_v<nexigen::sm::TriggerRequest, nexigen::contracts::TriggerRequest>);
static_assert(std::is_same_v<nexigen::sm::TriggerResponse, nexigen::contracts::TriggerResponse>);
static_assert(std::is_same_v<nexigen::sm::TransitionResult, nexigen::contracts::TransitionResult>);

int main() {
    return 0;
}
