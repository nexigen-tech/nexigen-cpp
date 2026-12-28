#include <nlohmann/json.hpp>

#include <nexigen/canopen/heartbeat_event.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::canopen {

std::optional<HeartbeatEvent>
decode_heartbeat(const nexigen::wire::can::CanMessage& message) noexcept {
    if (message.can_id < 0x701U || message.can_id > 0x77FU || message.dlc < 1U) {
        return std::nullopt;
    }
    HeartbeatEvent event{};
    event.node_id = static_cast<std::uint8_t>(message.can_id - 0x700U);
    event.state = nmt_state_from_byte(message.data[0]);
    event.boot_up = event.state == NmtState::BootUp;
    return event;
}

void to_json(nlohmann::json& j, const HeartbeatEvent& event) {
    j = nlohmann::json{
        {"node_id", event.node_id}, {"state", event.state}, {"boot_up", event.boot_up}};
}

void from_json(const nlohmann::json& j, HeartbeatEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "node_id", event.node_id));
    core::mandate::read_enum(j, "state", event.state);
    static_cast<void>(core::json_field::read_bool(j, "boot_up", event.boot_up));
}

} // namespace nexigen::canopen
