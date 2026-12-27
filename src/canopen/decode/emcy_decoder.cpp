#include <nexigen/canopen/decode/canopen_decoder.hpp>

#include <cstdio>

#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/emcy_event.hpp>

namespace nexigen::canopen::decode {

bool decode_emcy(const nexigen::wire::can::CanMessage& message, CoDecoded& out) noexcept {
    const auto event = canopen::decode_emcy(message);
    if (!event.has_value()) {
        return false;
    }

    out.service = CoService::Emcy;
    out.status = CoDecodeStatus::Ok;
    out.error = true;
    out.node_id = event->node_id;
    out.index = event->error_code;
    out.subindex = event->error_register;

    CoSignal signal{};
    signal.name = "error_code";
    signal.kind = EdsDataKind::Unsigned;
    signal.bits = 16U;
    signal.valid = true;
    signal.raw = static_cast<std::uint64_t>(event->error_code);
    std::snprintf(signal.text.data(), signal.text.size(), "0x%04x", event->error_code);
    static_cast<void>(out.add_signal(signal));

    signal = {};
    signal.name = "error_register";
    signal.kind = EdsDataKind::Unsigned;
    signal.bits = 8U;
    signal.valid = true;
    signal.raw = event->error_register;
    std::snprintf(signal.text.data(), signal.text.size(), "0x%02x", event->error_register);
    static_cast<void>(out.add_signal(signal));

    if (event->producer_size > 0U) {
        signal = {};
        signal.name = "manufacturer_data";
        signal.kind = EdsDataKind::String;
        signal.bits = static_cast<std::uint8_t>(event->producer_size * 8U);
        signal.valid = true;
        std::size_t written = 0U;
        for (std::uint8_t index = 0U;
             index < event->producer_size && written + 3U < signal.text.size(); ++index) {
            const int count =
                std::snprintf(signal.text.data() + written, signal.text.size() - written,
                              index == 0U ? "%02x" : " %02x", event->producer_data[index]);
            if (count > 0) {
                written += static_cast<std::size_t>(count);
            }
        }
        static_cast<void>(out.add_signal(signal));
    }

    char text[128]{};
    const std::string_view name = canopen::emcy_code_name(event->error_code);
    std::snprintf(text, sizeof(text), "EMCY node %u: 0x%04x %.*s (register 0x%02x)", event->node_id,
                  event->error_code, static_cast<int>(name.size()), name.data(),
                  event->error_register);
    out.set_text(text);
    return true;
}

} // namespace nexigen::canopen::decode
