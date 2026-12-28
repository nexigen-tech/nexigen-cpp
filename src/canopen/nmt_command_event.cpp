#include <nlohmann/json.hpp>

#include <nexigen/canopen/nmt_command_event.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::canopen {

std::optional<NmtCommandEvent>
decode_nmt_command(const nexigen::wire::can::CanMessage& message) noexcept {
    if (message.can_id != 0x000U || message.dlc < 2U) {
        return std::nullopt;
    }
    NmtCommandEvent event{};
    event.target = message.data[1];
    switch (message.data[0]) {
        case 1U:
            event.command = NmtCommand::Start;
            event.resulting_state = NmtState::Operational;
            break;
        case 2U:
            event.command = NmtCommand::Stop;
            event.resulting_state = NmtState::Stopped;
            break;
        case 0x80U:
            event.command = NmtCommand::PreOperational;
            event.resulting_state = NmtState::PreOperational;
            break;
        case 0x81U:
            event.command = NmtCommand::ResetNode;
            event.resulting_state = NmtState::Unknown;
            break;
        case 0x82U:
            event.command = NmtCommand::ResetCommunication;
            event.resulting_state = NmtState::Unknown;
            break;
        default:
            event.command = NmtCommand::Unknown;
            event.resulting_state = NmtState::Unknown;
            break;
    }
    return event;
}

void to_json(nlohmann::json& j, const NmtCommandEvent& event) {
    j = nlohmann::json{{"command", event.command},
                       {"target", event.target},
                       {"resulting_state", event.resulting_state}};
}

void from_json(const nlohmann::json& j, NmtCommandEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::mandate::read_enum(j, "command", event.command);
    static_cast<void>(core::json_field::read_unsigned(j, "target", event.target));
    core::mandate::read_enum(j, "resulting_state", event.resulting_state);
}

} // namespace nexigen::canopen
