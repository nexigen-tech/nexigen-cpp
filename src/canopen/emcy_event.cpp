#include <nlohmann/json.hpp>

#include <nexigen/canopen/emcy_event.hpp>

#include <algorithm>

#include <nexigen/core/json_field.hpp>

namespace nexigen::canopen {

std::optional<EmcyEvent> decode_emcy(const nexigen::wire::can::CanMessage& message) noexcept {
    if (message.can_id <= 0x080U || message.can_id > 0x0FFU || message.dlc < 3U) {
        return std::nullopt;
    }
    EmcyEvent event{};
    event.node_id = static_cast<std::uint8_t>(message.can_id - 0x080U);
    event.error_code = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(message.data[0]) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(message.data[1]) << 8U));
    event.error_register = message.data[2];
    const std::size_t extra = std::min<std::size_t>(message.dlc - 3U, event.producer_data.size());
    for (std::size_t index = 0U; index < extra; ++index) {
        event.producer_data[index] = message.data[3U + index];
    }
    event.producer_size = static_cast<std::uint8_t>(extra);
    return event;
}

void to_json(nlohmann::json& j, const EmcyEvent& event) {
    j = nlohmann::json{{"node_id", event.node_id},
                       {"error_code", event.error_code},
                       {"error_register", event.error_register},
                       {"producer_data", event.producer_data},
                       {"producer_size", event.producer_size}};
}

void from_json(const nlohmann::json& j, EmcyEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "node_id", event.node_id));
    static_cast<void>(core::json_field::read_unsigned(j, "error_code", event.error_code));
    static_cast<void>(core::json_field::read_unsigned(j, "error_register", event.error_register));
    const auto data = j.find("producer_data");
    if (data != j.end() && data->is_array()) {
        std::size_t index = 0U;
        for (const auto& value : *data) {
            if (index >= event.producer_data.size()) {
                break;
            }
            if (value.is_number_unsigned()) {
                event.producer_data[index++] = static_cast<std::uint8_t>(value.get<unsigned>());
            }
        }
    }
    static_cast<void>(core::json_field::read_unsigned(j, "producer_size", event.producer_size));
    if (event.producer_size > event.producer_data.size()) {
        event.producer_size = static_cast<std::uint8_t>(event.producer_data.size());
    }
}

} // namespace nexigen::canopen
