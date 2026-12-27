#include <nexigen/canopen/emcy_event.hpp>

namespace nexigen::canopen {

std::string_view emcy_code_name(std::uint16_t code) noexcept {
    struct Entry {
        std::uint16_t code;
        std::string_view name;
    };
    static constexpr Entry names[] = {
        {0x1000U, "Generic error"},
        {0x2310U, "Current control error"},
        {0x2320U, "Current, output stage"},
        {0x3100U, "Mains voltage"},
        {0x3200U, "Internal voltage"},
        {0x3210U, "Internal voltage, 5V"},
        {0x3300U, "Input voltage"},
        {0x4210U, "Device temperature"},
        {0x5000U, "Device hardware"},
        {0x6000U, "Software error"},
        {0x6100U, "Internal software"},
        {0x6200U, "User software"},
        {0x6300U, "Data set"},
        {0x8000U, "Monitoring"},
        {0x8100U, "Communication"},
        {0x8110U, "CAN overrun"},
        {0x8120U, "CAN error passive"},
        {0x8130U, "Life guard/heartbeat"},
        {0x8140U, "Recovered from bus-off"},
        {0x8150U, "CAN ID collision"},
        {0x8200U, "Protocol error"},
        {0x8210U, "PDO not processed"},
        {0x8220U, "PDO length exceeded"},
        {0x9000U, "External error"},
        {0xF000U, "Additional functions"},
    };
    for (const Entry& entry : names) {
        if (entry.code == code) {
            return entry.name;
        }
    }
    return {};
}

} // namespace nexigen::canopen
