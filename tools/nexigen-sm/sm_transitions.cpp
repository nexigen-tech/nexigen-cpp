// nexigen::tools::sm — trigger arbitration, transition drive and recovery actuation.
#include "sm_state.hpp"

namespace nexigen::tools::sm {

void record_request_metrics(nexigen::sm::SmMetrics& metrics,
                            nexigen::contracts::TransitionResult result) noexcept {
    metrics.transition_requests_total.fetch_add(1, std::memory_order_relaxed);
    if (result != nexigen::contracts::TransitionResult::Success) {
        metrics.transition_failures_total.fetch_add(1, std::memory_order_relaxed);
    }
    if (result == nexigen::contracts::TransitionResult::RejectedByPriority ||
        result == nexigen::contracts::TransitionResult::RejectedByUpdate) {
        metrics.rejected_requests_total.fetch_add(1, std::memory_order_relaxed);
    }
}

nexigen::contracts::TransitionResult
arbitrate_transition(nexigen::sm::StateManager& manager,
                     const nexigen::contracts::TriggerRequest& request, std::size_t index,
                     bool known, nexigen::sm::UpdateCoordinator* update,
                     nexigen::sm::LsmRuntime* lsm) {
    nexigen::contracts::TransitionResult result =
        nexigen::contracts::TransitionResult::InvalidGraph;
    if (known) {
        if (update != nullptr && update->locked(index)) {
            result = nexigen::contracts::TransitionResult::RejectedByUpdate;
        } else if (lsm != nullptr && lsm->handles(index)) {
            result = lsm->request(index, request.target_state, request.requester_id);
        } else {
            result = manager.request_transition(index, request.target_state, request.requester_id);
        }
    }
    return result;
}

/// Serve one TriggerIn request: arbitrate, journal, publish, prepare.
void serve_one_request(TriggerServer& server, nexigen::sm::StateManager& manager,
                       nexigen::sm::StatePublication& publication,
                       nexigen::sm::TransitionPreparation* preparation,
                       nexigen::sm::UpdateCoordinator* update, nexigen::sm::LsmRuntime* lsm,
                       nexigen::sm::TransitionAudit& audit, nexigen::sm::SmMetrics& metrics,
                       std::vector<PendingTransition>& pending, std::uint64_t request_id,
                       Clock::time_point now) {
    auto received = server.receive();
    if (!received.has_value()) {
        return;
    }
    auto& optional_message = *received;
    if (!optional_message.has_value()) {
        return;
    }
    auto& message = *optional_message;
    const nexigen::contracts::TriggerRequest& request = message.payload();
    const Clock::time_point started = Clock::now();
    const std::size_t index = manager.find_group_index(request.function_group);
    const bool known = index != static_cast<std::size_t>(-1);
    const std::string_view old_state = known ? manager.state(index) : std::string_view{};
    const nexigen::contracts::TransitionResult result =
        arbitrate_transition(manager, request, index, known, update, lsm);
    metrics.arbitration_latency_us.store(
        static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - started).count()),
        std::memory_order_relaxed);
    record_request_metrics(metrics, result);

    nexigen::sm::TransitionRecord record;
    record.timestamp_ns = static_cast<std::uint64_t>(now.time_since_epoch().count());
    std::snprintf(record.function_group, sizeof(record.function_group), "%s",
                  request.function_group);
    copy_c_string(record.old_state, old_state);
    std::snprintf(record.new_state, sizeof(record.new_state), "%s", request.target_state);
    std::snprintf(record.requester_id, sizeof(record.requester_id), "%s", request.requester_id);
    record.result = result;
    audit.record(record);

    (void)message.send_copy(nexigen::contracts::TriggerResponse{result});
    if (result == nexigen::contracts::TransitionResult::Success) {
        (void)publication.publish(index, manager.state(index));
        if (preparation != nullptr) {
            (void)preparation->notify(manager.state(index));
        }
        if (lsm == nullptr || !lsm->handles(index)) {
            const auto timeout = std::chrono::milliseconds(manager.preparation_timeout_ms(index));
            PendingTransition pending_transition;
            pending_transition.group_index = index;
            copy_c_string(pending_transition.target_state, manager.state(index));
            std::snprintf(pending_transition.requester_id, sizeof(pending_transition.requester_id),
                          "%s", request.requester_id);
            pending_transition.request_id = request_id;
            pending_transition.deadline = now + timeout;
            pending.push_back(pending_transition);
        }
    }
}

/// Journal one final `drive_pending` outcome: the EM rejected/timed out the
/// handoff or the watchdog forced `SafeState`/`Off`.
void journal_final_outcome(nexigen::sm::StateManager& manager, nexigen::sm::TransitionAudit& audit,
                           nexigen::sm::SmMetrics& metrics, const PendingTransition& pending,
                           nexigen::contracts::TransitionResult result,
                           Clock::time_point now) noexcept {
    const std::size_t index = pending.group_index;
    nexigen::sm::TransitionRecord record;
    record.timestamp_ns = static_cast<std::uint64_t>(now.time_since_epoch().count());
    copy_c_string(record.function_group, manager.group_name(index));
    const std::string_view before = manager.state(index);
    copy_c_string(record.old_state, before);
    std::string_view after = before;
    if (manager.has_state(index, "SafeState")) {
        after = "SafeState";
    } else if (manager.has_state(index, "Off")) {
        after = "Off";
    }
    copy_c_string(record.new_state, after);
    copy_c_string(record.requester_id, std::string_view(pending.requester_id));
    record.result = result;
    if (after != before) {
        manager.force_state(index, after);
    }
    audit.record(record);
    metrics.transition_failures_total.fetch_add(1, std::memory_order_relaxed);
}

/// Drive pending transitions: send the final EM command once the preparation
/// deadline elapsed. SafeState commands ride the emergency channel (REQ_EM_007).
void drive_pending(nexigen::sm::StateManager& manager, EmClient& em_client,
                   EmClient& em_emergency_client, nexigen::sm::TransitionAudit& audit,
                   nexigen::sm::SmMetrics& metrics, std::vector<PendingTransition>& pending,
                   Clock::time_point now) {
    for (std::size_t i = 0; i < pending.size();) {
        if (now < pending[i].deadline) {
            ++i;
            continue;
        }
        const PendingTransition pending_transition = pending[i];
        const std::size_t index = pending_transition.group_index;
        nexigen::contracts::StateCommand command{};
        copy_c_string(command.function_group, manager.group_name(index));
        std::snprintf(command.target_state, sizeof(command.target_state), "%s",
                      pending_transition.target_state);
        std::snprintf(command.requester_id, sizeof(command.requester_id), "%s",
                      pending_transition.requester_id);
        command.request_id = pending_transition.request_id;
        const bool safe_state = std::string_view(pending_transition.target_state) == "SafeState";
        const auto started = Clock::now();
        const auto ack =
            safe_state
                ? em_emergency_client.call(
                      command, std::chrono::milliseconds(manager.transition_max_time_ms(index)))
                : em_client.call(command,
                                 std::chrono::milliseconds(manager.transition_max_time_ms(index)));
        const std::uint64_t elapsed_us = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - started).count());
        if (ack.has_value()) {
            metrics.last_transition_duration_us.store(elapsed_us, std::memory_order_relaxed);
            if (ack->result == nexigen::contracts::StateResult::InProgress) {
                // The EM accepted the request but is still waiting for
                // readiness/completion; retry while the transition is alive.
                pending[i].deadline = Clock::now() + std::chrono::milliseconds(50);
                ++i;
                continue;
            }
            if (ack->result == nexigen::contracts::StateResult::OperationCanceled) {
                // A newer request superseded this one: drop it without a
                // SafeState fallback.
                pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            if (ack->result != nexigen::contracts::StateResult::Success) {
                metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
                journal_final_outcome(manager, audit, metrics, pending_transition,
                                      nexigen::contracts::TransitionResult::ActionFailed, now);
            }
        } else {
            // Transition watchdog (REQ_SM_014): force the stalled group into
            // SafeState or Off instead of staying in an intermediate state.
            metrics.transition_timeouts_total.fetch_add(1, std::memory_order_relaxed);
            journal_final_outcome(manager, audit, metrics, pending_transition,
                                  nexigen::contracts::TransitionResult::Timeout, now);
        }
        pending.erase(pending.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

void install_recovery_actuation(Session& session, nexigen::sm::StateManager& manager) {
    if (!session.recovery) {
        return;
    }
    session.recovery->set_actuation(
        [&session, &manager](std::size_t index, std::uint64_t request_id,
                             std::string_view target_state) -> nexigen::contracts::RecoveryAck {
            using nexigen::contracts::RecoveryAck;
            using nexigen::contracts::RecoveryOutcome;
            using nexigen::contracts::RecoveryReason;
            if (session.publication) {
                static_cast<void>(session.publication->publish(index, target_state));
            }
            if (!session.em_emergency_client) {
                return nexigen::contracts::RecoveryAck{
                    request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                    nexigen::contracts::RecoveryReason::EmUnavailable};
            }
            nexigen::contracts::StateCommand command{};
            copy_c_string(command.function_group, manager.group_name(index));
            std::snprintf(command.target_state, sizeof(command.target_state), "%s",
                          std::string(target_state).c_str());
            std::snprintf(command.requester_id, sizeof(command.requester_id), "%s", "phm-recovery");
            command.request_id = request_id;
            const auto answer = session.em_emergency_client->call(
                command, std::chrono::milliseconds(manager.transition_max_time_ms(index)));
            if (!answer.has_value()) {
                return nexigen::contracts::RecoveryAck{
                    request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                    nexigen::contracts::RecoveryReason::EmRejected};
            }
            switch (answer->result) {
                case nexigen::contracts::StateResult::Success:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::Accepted,
                        nexigen::contracts::RecoveryReason::None};
                case nexigen::contracts::StateResult::InProgress:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::InProgress,
                        nexigen::contracts::RecoveryReason::None};
                default:
                    return nexigen::contracts::RecoveryAck{
                        request_id, nexigen::contracts::RecoveryOutcome::Rejected,
                        nexigen::contracts::RecoveryReason::EmRejected};
            }
        });
}

} // namespace nexigen::tools::sm
