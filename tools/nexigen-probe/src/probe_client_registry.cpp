// nexigen::tools::probe — lock-free client session statistics registry.
#include "nexigen/tools/probe/probe_client_registry.hpp"

#include <cstring>

namespace nexigen::tools::probe {

ProbeClientRegistry::ProbeClientRegistry() noexcept {
    for (auto& slot : slots_) {
        slot.state.store(probe_client_slot_free, std::memory_order_relaxed);
        slot.flags.store(0, std::memory_order_relaxed);
    }
}

int ProbeClientRegistry::register_session(const char* client_id, std::uint32_t pid,
                                          std::uint32_t uid, std::uint32_t gid,
                                          std::uint64_t connected_since_ns,
                                          std::uint16_t queue_capacity) noexcept {
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        std::uint8_t expected = probe_client_slot_free;
        if (!slot.state.compare_exchange_strong(expected, probe_client_slot_initializing,
                                                std::memory_order_acq_rel)) {
            continue;
        }
        for (std::size_t c = 0; c < sizeof(slot.client_id); ++c)
            slot.client_id[c] = '\0';
        if (client_id != nullptr) {
            for (std::size_t c = 0; c < sizeof(slot.client_id) - 1 && client_id[c] != '\0'; ++c) {
                slot.client_id[c] = client_id[c];
            }
        }
        slot.peer_pid = pid;
        slot.peer_uid = uid;
        slot.peer_gid = gid;
        slot.flags.store(probe_client_flag_connected, std::memory_order_relaxed);
        slot.source_mask.store(0, std::memory_order_relaxed);
        slot.queue_depth.store(0, std::memory_order_relaxed);
        slot.queue_capacity.store(queue_capacity, std::memory_order_relaxed);
        slot.connected_since_ns.store(connected_since_ns, std::memory_order_relaxed);
        slot.last_activity_ns.store(connected_since_ns, std::memory_order_relaxed);
        slot.last_send_ns.store(0, std::memory_order_relaxed);
        slot.batches_enqueued.store(0, std::memory_order_relaxed);
        slot.batches_sent.store(0, std::memory_order_relaxed);
        slot.batches_dropped.store(0, std::memory_order_relaxed);
        slot.bytes_enqueued.store(0, std::memory_order_relaxed);
        slot.bytes_sent.store(0, std::memory_order_relaxed);
        slot.bytes_dropped.store(0, std::memory_order_relaxed);
        slot.gaps_sent.store(0, std::memory_order_relaxed);
        slot.resyncs.store(0, std::memory_order_relaxed);
        slot.state.store(probe_client_slot_active, std::memory_order_release);
        connected_.fetch_add(1U, std::memory_order_relaxed);
        return static_cast<int>(i);
    }
    return -1;
}

void ProbeClientRegistry::unregister_session(int index) noexcept {
    if (index < 0 || static_cast<std::size_t>(index) >= slots_.size()) return;
    auto& slot = slots_[static_cast<std::size_t>(index)];
    const std::uint8_t previous =
        slot.state.exchange(probe_client_slot_free, std::memory_order_acq_rel);
    if (previous == probe_client_slot_free) return;
    slot.flags.store(0, std::memory_order_relaxed);
    connected_.fetch_sub(1U, std::memory_order_relaxed);
}

ProbeClientSlot* ProbeClientRegistry::slot(int index) noexcept {
    if (index < 0 || static_cast<std::size_t>(index) >= slots_.size()) return nullptr;
    return &slots_[static_cast<std::size_t>(index)];
}

void ProbeClientRegistry::set_source_mask(int index, std::uint16_t mask) noexcept {
    auto* entry = slot(index);
    if (entry != nullptr) entry->source_mask.store(mask, std::memory_order_relaxed);
}

void ProbeClientRegistry::set_flag(int index, std::uint32_t flag, bool enabled) noexcept {
    auto* entry = slot(index);
    if (entry == nullptr) return;
    if (enabled) {
        entry->flags.fetch_or(flag, std::memory_order_relaxed);
    } else {
        entry->flags.fetch_and(~flag, std::memory_order_relaxed);
    }
}

void ProbeClientRegistry::set_queue_depth(int index, std::uint16_t depth) noexcept {
    auto* entry = slot(index);
    if (entry != nullptr) entry->queue_depth.store(depth, std::memory_order_relaxed);
}

void ProbeClientRegistry::mark_activity(int index, std::uint64_t t_mono_ns) noexcept {
    auto* entry = slot(index);
    if (entry != nullptr) entry->last_activity_ns.store(t_mono_ns, std::memory_order_relaxed);
}

void ProbeClientRegistry::record_sent(int index, std::uint64_t bytes, bool batch,
                                      std::uint64_t t_mono_ns) noexcept {
    auto* entry = slot(index);
    if (entry == nullptr) return;
    entry->bytes_sent.fetch_add(bytes, std::memory_order_relaxed);
    if (batch) entry->batches_sent.fetch_add(1U, std::memory_order_relaxed);
    entry->last_send_ns.store(t_mono_ns, std::memory_order_relaxed);
}

void ProbeClientRegistry::record_enqueued(int index, std::uint64_t bytes, bool batch) noexcept {
    auto* entry = slot(index);
    if (entry == nullptr) return;
    entry->bytes_enqueued.fetch_add(bytes, std::memory_order_relaxed);
    if (batch) entry->batches_enqueued.fetch_add(1U, std::memory_order_relaxed);
}

void ProbeClientRegistry::record_dropped(int index, std::uint64_t bytes, bool batch) noexcept {
    auto* entry = slot(index);
    if (entry == nullptr) return;
    entry->bytes_dropped.fetch_add(bytes, std::memory_order_relaxed);
    if (batch) entry->batches_dropped.fetch_add(1U, std::memory_order_relaxed);
}

void ProbeClientRegistry::record_gap(int index) noexcept {
    auto* entry = slot(index);
    if (entry != nullptr) entry->gaps_sent.fetch_add(1U, std::memory_order_relaxed);
}

void ProbeClientRegistry::record_resync(int index) noexcept {
    auto* entry = slot(index);
    if (entry != nullptr) entry->resyncs.fetch_add(1U, std::memory_order_relaxed);
}

void ProbeClientRegistry::snapshot(int self_index, protocol::ProbeClientList& out) const noexcept {
    out = protocol::ProbeClientList{};
    out.schema_version = 1;
    out.self_index = 0xFFFFU;
    out.connected_total = connected_total();
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        const auto& slot = slots_[i];
        if (slot.state.load(std::memory_order_acquire) != probe_client_slot_active) continue;
        if (out.count >= 16U) break;
        if (static_cast<int>(i) == self_index) {
            out.self_index = out.count;
        }
        auto& entry = out.clients[out.count];
        std::memcpy(entry.client_id, slot.client_id, sizeof(entry.client_id));
        entry.peer_pid = slot.peer_pid;
        entry.peer_uid = slot.peer_uid;
        entry.peer_gid = slot.peer_gid;
        entry.flags = slot.flags.load(std::memory_order_relaxed);
        if (static_cast<int>(i) == self_index) {
            entry.flags |= probe_client_flag_self_query;
        }
        entry.source_mask = slot.source_mask.load(std::memory_order_relaxed);
        entry.queue_depth = slot.queue_depth.load(std::memory_order_relaxed);
        entry.queue_capacity = slot.queue_capacity.load(std::memory_order_relaxed);
        entry.connected_since_ns = slot.connected_since_ns.load(std::memory_order_relaxed);
        entry.last_activity_ns = slot.last_activity_ns.load(std::memory_order_relaxed);
        entry.last_send_ns = slot.last_send_ns.load(std::memory_order_relaxed);
        entry.batches_enqueued = slot.batches_enqueued.load(std::memory_order_relaxed);
        entry.batches_sent = slot.batches_sent.load(std::memory_order_relaxed);
        entry.batches_dropped = slot.batches_dropped.load(std::memory_order_relaxed);
        entry.bytes_enqueued = slot.bytes_enqueued.load(std::memory_order_relaxed);
        entry.bytes_sent = slot.bytes_sent.load(std::memory_order_relaxed);
        entry.bytes_dropped = slot.bytes_dropped.load(std::memory_order_relaxed);
        entry.gaps_sent = slot.gaps_sent.load(std::memory_order_relaxed);
        entry.resyncs = slot.resyncs.load(std::memory_order_relaxed);
        ++out.count;
    }
}

} // namespace nexigen::tools::probe
