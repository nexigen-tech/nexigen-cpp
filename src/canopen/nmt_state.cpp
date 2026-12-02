#include <nexigen/canopen/nmt_state.hpp>

namespace nexigen::canopen {

NmtState nmt_state_from_byte(std::uint8_t state) noexcept {
    switch (state) {
        case 0U:   return NmtState::BootUp;
        case 4U:   return NmtState::Stopped;
        case 5U:   return NmtState::Operational;
        case 127U: return NmtState::PreOperational;
        default:   return NmtState::Unknown;
    }
}

} // namespace nexigen::canopen
