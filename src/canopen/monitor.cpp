#include <nexigen/canopen/monitor.hpp>

#include <algorithm>
#include <format>

#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/heartbeat_event.hpp>
#include <nexigen/canopen/nmt_command_event.hpp>

namespace nexigen::canopen {

namespace {

template <class Trackers>
[[nodiscard]] auto tracker_at(Trackers& trackers, std::uint16_t slot) noexcept
    -> decltype(&*trackers[0]) {
    if (slot >= trackers.size()) {
        return nullptr;
    }
    auto& tracker = trackers[slot];
    if (!tracker.has_value()) {
        return nullptr;
    }
    return &*tracker;
}

} // namespace

void Monitor::rebuild(std::span<const CobIdBinding> bindings) {
    std::array<bool, max_bindings> seen{};
    for (const CobIdBinding& binding : bindings) {
        if (binding.slot >= max_bindings) {
            continue;
        }
        seen[binding.slot] = true;
        const bool unchanged = bound_[binding.slot] &&
                               bound_nodes_[binding.slot] == binding.node_id &&
                               bound_dictionaries_[binding.slot] == binding.dictionary &&
                               trackers_[binding.slot].has_value();
        if (unchanged) {
            continue;
        }
        if (binding.dictionary != nullptr) {
            auto& tracker = trackers_[binding.slot].emplace();
            tracker.init(*binding.dictionary, binding.node_id);
        } else {
            trackers_[binding.slot].reset();
        }
        bound_nodes_[binding.slot] = binding.node_id;
        bound_dictionaries_[binding.slot] = binding.dictionary;
        bound_[binding.slot] = true;
    }
    for (std::size_t slot = 0U; slot < max_bindings; ++slot) {
        if (!seen[slot] && bound_[slot]) {
            trackers_[slot].reset();
            bound_[slot] = false;
            bound_nodes_[slot] = 0U;
            bound_dictionaries_[slot] = nullptr;
        }
    }
    router_.rebuild(bindings);
}

void Monitor::apply_route_change(std::uint16_t channel_id, std::uint16_t slot, std::uint8_t node_id,
                                 const PdoConfigWrite& write) noexcept {
    if (write.old_cob != 0U) {
        router_.erase_route(channel_id, static_cast<std::uint16_t>(write.old_cob));
    }
    if (write.disabled) {
        return;
    }
    CobIdRoute route{};
    route.slot = slot;
    route.node_id = node_id;
    route.service = write.transmit ? CoService::Tpdo : CoService::Rpdo;
    route.pdo = write.pdo;
    route.custom = true;
    router_.set_route(channel_id, static_cast<std::uint16_t>(write.new_cob), route);
}

void Monitor::handle_sdo(const nexigen::wire::can::CanMessage& message, const CobIdRoute& route,
                         std::uint64_t now_ns, MonitorFrameResult& result) noexcept {
    SdoEvent event{};
    if (sdo_.feed(message, route.service == CoService::SdoResponse, now_ns, event)) {
        result.sdo = event;
    }
    for (;;) {
        const auto write = sdo_.take_completed();
        if (!write.has_value()) {
            break;
        }
        if (auto* tracker = tracker_at(trackers_, route.slot); tracker != nullptr) {
            const PdoConfigWrite outcome = tracker->apply_write(write->index, write->subindex,
                                                                write->data.data(), write->size);
            if (outcome.changed) {
                result.config_changed = true;
            }
            result.completed_write = MonitorFrameResult::CompletedWrite{
                write->index, write->subindex, static_cast<std::uint16_t>(write->size)};
            if (outcome.cob_changed) {
                apply_route_change(message.channel_id, route.slot, route.node_id, outcome);
            }
        }
    }
}

MonitorFrameResult Monitor::feed(const nexigen::wire::can::CanMessage& message,
                                 std::uint64_t now_ns) noexcept {
    MonitorFrameResult result{};
    const auto route = router_.lookup(message.channel_id, message.can_id, message.extended);
    if (!route.has_value()) {
        return result;
    }
    result.routed = true;
    result.service = route->service;
    result.slot = route->slot;
    result.node_id = route->node_id;
    result.pdo = route->pdo;

    switch (route->service) {
        case CoService::Nmt:         result.nmt = decode_nmt_command(message); break;
        case CoService::Heartbeat:   result.heartbeat = decode_heartbeat(message); break;
        case CoService::Emcy:        result.emcy = decode_emcy(message); break;
        case CoService::SdoRequest:
        case CoService::SdoResponse: handle_sdo(message, *route, now_ns, result); break;
        case CoService::Tpdo:
        case CoService::Rpdo:
        case CoService::Sync:
        case CoService::Time:
        case CoService::Unknown:
        default:                     break;
    }

    if (const auto* tracker = tracker_at(trackers_, result.slot); tracker != nullptr) {
        result.epoch = tracker->current_epoch();
    }
    return result;
}

void Monitor::expire(std::uint64_t now_ns) noexcept {
    sdo_.expire(now_ns);
}

const PdoConfig* Monitor::config(std::uint16_t slot) const noexcept {
    const auto* tracker = tracker_at(trackers_, slot);
    if (tracker == nullptr) {
        return nullptr;
    }
    return &tracker->current();
}

std::size_t Monitor::active_assemblies() const noexcept {
    return sdo_.active_assemblies();
}

std::size_t Monitor::completed_dropped() const noexcept {
    return sdo_.completed_dropped();
}

std::string Monitor::to_string() const {
    std::size_t bound = 0U;
    std::uint8_t max_epoch = 0U;
    for (std::size_t slot = 0U; slot < max_bindings; ++slot) {
        if (!bound_[slot]) {
            continue;
        }
        ++bound;
        const auto& tracker = trackers_[slot];
        if (tracker.has_value()) {
            max_epoch = std::max(max_epoch, tracker->current_epoch());
        }
    }
    return std::format("Monitor(bindings={}, routes={}, assemblies={}, epoch={})", bound,
                       router_.to_string(), active_assemblies(), max_epoch);
}

} // namespace nexigen::canopen
