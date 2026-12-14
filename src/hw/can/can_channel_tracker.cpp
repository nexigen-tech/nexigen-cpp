#include <nexigen/hw/can/can_channel_tracker.hpp>

namespace nexigen::hw::can {
namespace {

wire::can::CanChannelState state_from_flags(const wire::can::CanErrorFlags& flags) noexcept {
    if (flags.has(wire::can::CanErrorFlags::bus_off)) {
        return wire::can::CanChannelState::BusOff;
    }
    if (flags.has(wire::can::CanErrorFlags::error_passive)) {
        return wire::can::CanChannelState::ErrorPassive;
    }
    if (flags.has(wire::can::CanErrorFlags::error_warning)) {
        return wire::can::CanChannelState::Warning;
    }
    return wire::can::CanChannelState::Active;
}

} // namespace

void CanChannelTracker::set_state(wire::can::CanChannelState state) noexcept {
    if (state == last_state_) {
        return;
    }
    if (state == wire::can::CanChannelState::BusOff &&
        last_state_ != wire::can::CanChannelState::BusOff) {
        ++status_.bus_off_count;
    }
    status_.state = state;
    last_state_ = state;
    state_changed_ = true;
}

void CanChannelTracker::observe(const wire::can::CanMessage& message) noexcept {
    status_.timestamp_ns = message.hardware_timestamp_ns;
    status_.last_error_flags = message.error_flags;

    if (message.kind == wire::can::CanMessageKind::Error) {
        ++status_.error_frame_count;
    } else if (message.kind != wire::can::CanMessageKind::BusIdle) {
        ++status_.rx_count;
    }

    if (message.frame_flags.has(wire::can::CanFrameFlags::has_hardware_sequence)) {
        if (has_sequence_) {
            if (message.hardware_sequence > last_sequence_ + 1U) {
                status_.sequence_gap_count += message.hardware_sequence - last_sequence_ - 1U;
            }
        }
        last_sequence_ = message.hardware_sequence;
        has_sequence_ = true;
    }

    if (message.error_flags.any()) {
        set_state(state_from_flags(message.error_flags));
    } else if (last_state_ != wire::can::CanChannelState::Unknown) {
        set_state(wire::can::CanChannelState::Active);
    }
}

} // namespace nexigen::hw::can
