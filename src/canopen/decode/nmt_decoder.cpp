#include <nexigen/canopen/decode/canopen_decoder.hpp>

#include <cstdio>
#include <string>

namespace nexigen::canopen::decode {

namespace {

const char* command_label(canopen::NmtCommand command) noexcept {
    switch (command) {
        case canopen::NmtCommand::Start:              return "start";
        case canopen::NmtCommand::Stop:               return "stop";
        case canopen::NmtCommand::PreOperational:     return "pre-operational";
        case canopen::NmtCommand::ResetNode:          return "reset node";
        case canopen::NmtCommand::ResetCommunication: return "reset communication";
        case canopen::NmtCommand::Unknown:
        default:                                      return "unknown";
    }
}

} // namespace

void render_nmt_event(const canopen::NmtCommandEvent& event, CoDecoded& out) {
    out.service = CoService::Nmt;
    out.status = CoDecodeStatus::Ok;
    out.nmt_state = event.resulting_state;
    out.node_id = event.target;
    char text[96]{};
    std::snprintf(text, sizeof(text), "NMT %s -> %s", command_label(event.command),
                  std::string(canopen::to_string(event.resulting_state)).c_str());
    out.set_text(text);
}

void render_heartbeat_event(const canopen::HeartbeatEvent& event, CoDecoded& out) {
    out.service = CoService::Heartbeat;
    out.status = CoDecodeStatus::Ok;
    out.node_id = event.node_id;
    out.nmt_state = event.state;
    char text[64]{};
    std::snprintf(text, sizeof(text), "heartbeat node %u: %s", event.node_id,
                  std::string(canopen::to_string(event.state)).c_str());
    out.set_text(text);
}

bool decode_nmt(const nexigen::wire::can::CanMessage& message, CanOpenRegistry& registry,
                CoDecoded& out) noexcept {
    const auto event = canopen::decode_nmt_command(message);
    if (!event.has_value()) {
        return false;
    }
    if (event->target == 0U) {
        for (std::uint16_t slot = 0; slot < CanOpenRegistry::capacity; ++slot) {
            const NodeBinding* binding = registry.at(slot);
            if (binding != nullptr && binding->channel_id == message.channel_id) {
                registry.set_nmt_state(slot, event->resulting_state);
            }
        }
    } else {
        const NodeBinding* binding = registry.find(message.channel_id, event->target);
        if (binding != nullptr) {
            registry.set_nmt_state(binding->registry_slot, event->resulting_state);
            out.slot = binding->registry_slot;
        }
    }
    render_nmt_event(*event, out);
    return true;
}

bool decode_heartbeat(const nexigen::wire::can::CanMessage& message, CanOpenRegistry& registry,
                      CoDecoded& out, std::uint64_t now_ns) noexcept {
    const auto event = canopen::decode_heartbeat(message);
    if (!event.has_value()) {
        return false;
    }
    const NodeBinding* binding = registry.find(message.channel_id, event->node_id);
    if (binding != nullptr) {
        out.slot = binding->registry_slot;
        registry.observe_heartbeat(binding->registry_slot, event->state, now_ns);
    }
    render_heartbeat_event(*event, out);
    return true;
}

} // namespace nexigen::canopen::decode
