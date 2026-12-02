#include <nexigen/canopen/sdo_abort_code.hpp>

namespace nexigen::canopen {

std::string_view sdo_abort_code_name(std::uint32_t code) noexcept {
    switch (code) {
        case 0x05030000U: return "toggle bit not alternated";
        case 0x05040000U: return "SDO protocol timeout";
        case 0x06010000U: return "unsupported access";
        case 0x06020000U: return "object does not exist";
        case 0x06040041U: return "object not mappable";
        case 0x06040042U: return "PDO length exceeded";
        case 0x06090011U: return "subindex does not exist";
        case 0x060A0023U: return "resource not available";
        case 0x08000020U: return "data cannot be transferred";
        case 0x08000022U: return "data cannot be transferred in this state";
        default:          return "unknown abort";
    }
}

} // namespace nexigen::canopen
