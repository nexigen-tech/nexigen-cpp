// nexigen::tools::probe — lock-free health/status aggregation.
#include "nexigen/tools/probe/probe_health.hpp"

namespace nexigen::tools::probe {

namespace {

std::size_t index_of(protocol::ProbeSourceKind source) noexcept {
    const auto raw = static_cast<std::uint8_t>(source);
    return raw < 5U ? static_cast<std::size_t>(raw) : 0U;
}

std::size_t index_of(ProbeSourceCounter counter) noexcept {
    const auto raw = static_cast<std::uint8_t>(counter);
    return raw < 5U ? static_cast<std::size_t>(raw) : 0U;
}

} // namespace

ProbeHealthRegistry::ProbeHealthRegistry() noexcept {
    for (std::size_t i = 0; i < 5U; ++i) {
        source_states_[i].store(static_cast<std::uint8_t>(protocol::ProbeSourceState::Disabled),
                                std::memory_order_relaxed);
        source_reasons_[i].store(
            static_cast<std::uint8_t>(protocol::ProbeDegradationReason::DisabledByConfig),
            std::memory_order_relaxed);
        for (std::size_t j = 0; j < 5U; ++j) {
            source_counters_[i][j].store(0U, std::memory_order_relaxed);
        }
    }
}

void ProbeHealthRegistry::set_lifecycle(protocol::ProbeLifecycleState state) noexcept {
    lifecycle_.store(static_cast<std::uint8_t>(state), std::memory_order_release);
}

protocol::ProbeLifecycleState ProbeHealthRegistry::lifecycle() const noexcept {
    return static_cast<protocol::ProbeLifecycleState>(lifecycle_.load(std::memory_order_acquire));
}

void ProbeHealthRegistry::set_privileges_dropped(bool dropped) noexcept {
    privileges_dropped_.store(dropped, std::memory_order_release);
}

void ProbeHealthRegistry::set_placement_status(
    const protocol::ProbePlacementStatus& status) noexcept {
    placement_applied_.store(status.applied_roles_mask, std::memory_order_release);
    placement_failed_.store(status.failed_roles_mask, std::memory_order_release);
}

void ProbeHealthRegistry::mark_placement_role(std::uint16_t role_bit, bool applied) noexcept {
    if (applied) {
        placement_applied_.fetch_or(role_bit, std::memory_order_release);
        placement_failed_.fetch_and(static_cast<std::uint16_t>(~role_bit),
                                    std::memory_order_release);
    } else {
        placement_failed_.fetch_or(role_bit, std::memory_order_release);
        placement_applied_.fetch_and(static_cast<std::uint16_t>(~role_bit),
                                     std::memory_order_release);
    }
}

void ProbeHealthRegistry::set_resource_status(
    const protocol::ProbeResourceLimitsStatus& status) noexcept {
    resources_ = status;
}

void ProbeHealthRegistry::set_source_state(protocol::ProbeSourceKind source,
                                           protocol::ProbeSourceState state,
                                           protocol::ProbeDegradationReason reason) noexcept {
    const std::size_t index = index_of(source);
    source_reasons_[index].store(static_cast<std::uint8_t>(reason), std::memory_order_relaxed);
    source_states_[index].store(static_cast<std::uint8_t>(state), std::memory_order_release);
}

void ProbeHealthRegistry::add_source_counter(protocol::ProbeSourceKind source,
                                             ProbeSourceCounter counter,
                                             std::uint64_t delta) noexcept {
    source_counters_[index_of(source)][index_of(counter)].fetch_add(delta,
                                                                    std::memory_order_relaxed);
}

void ProbeHealthRegistry::set_connected_clients(std::uint32_t connected) noexcept {
    connected_clients_.store(connected, std::memory_order_relaxed);
}

void ProbeHealthRegistry::add_client_batches_enqueued(std::uint64_t count) noexcept {
    client_batches_enqueued_.fetch_add(count, std::memory_order_relaxed);
}
void ProbeHealthRegistry::add_client_batches_sent(std::uint64_t count) noexcept {
    client_batches_sent_.fetch_add(count, std::memory_order_relaxed);
}
void ProbeHealthRegistry::add_client_batches_dropped(std::uint64_t count) noexcept {
    client_batches_dropped_.fetch_add(count, std::memory_order_relaxed);
}
void ProbeHealthRegistry::add_client_bytes_sent(std::uint64_t bytes) noexcept {
    client_bytes_sent_.fetch_add(bytes, std::memory_order_relaxed);
}
void ProbeHealthRegistry::add_client_bytes_dropped(std::uint64_t bytes) noexcept {
    client_bytes_dropped_.fetch_add(bytes, std::memory_order_relaxed);
}

protocol::ProbeHealthStatus ProbeHealthRegistry::snapshot() const {
    protocol::ProbeHealthStatus status{};
    status.lifecycle = lifecycle();
    status.privileges_dropped = privileges_dropped_.load(std::memory_order_acquire) ? 1U : 0U;
    status.placement.applied_roles_mask = placement_applied_.load(std::memory_order_acquire);
    status.placement.failed_roles_mask = placement_failed_.load(std::memory_order_acquire);
    status.resources = resources_;
    for (std::size_t i = 0; i < 5U; ++i) {
        auto& source = status.sources[i];
        source.source = static_cast<protocol::ProbeSourceKind>(i);
        source.state = static_cast<protocol::ProbeSourceState>(
            source_states_[i].load(std::memory_order_acquire));
        source.reason = static_cast<protocol::ProbeDegradationReason>(
            source_reasons_[i].load(std::memory_order_relaxed));
        source.samples_total = source_counters_[i][0].load(std::memory_order_relaxed);
        source.drops_total = source_counters_[i][1].load(std::memory_order_relaxed);
        source.gaps_total = source_counters_[i][2].load(std::memory_order_relaxed);
        source.collection_errors_total = source_counters_[i][3].load(std::memory_order_relaxed);
        source.latest_values_dropped_total = source_counters_[i][4].load(std::memory_order_relaxed);
    }
    status.connected_clients = connected_clients_.load(std::memory_order_relaxed);
    status.client_batches_enqueued = client_batches_enqueued_.load(std::memory_order_relaxed);
    status.client_batches_sent = client_batches_sent_.load(std::memory_order_relaxed);
    status.client_batches_dropped = client_batches_dropped_.load(std::memory_order_relaxed);
    status.client_bytes_sent = client_bytes_sent_.load(std::memory_order_relaxed);
    status.client_bytes_dropped = client_bytes_dropped_.load(std::memory_order_relaxed);
    return status;
}

} // namespace nexigen::tools::probe
