#include "validate_for_view.hpp"

namespace nexigen::canview {

namespace hwcan = nexigen::wire::can;

namespace {

bool check_classic_length(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (message.dlc > 8U) {
        reason = "classic length exceeds 8 bytes";
        return false;
    }
    return true;
}

bool check_fd_length(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (!is_legal_fd_length(message.dlc)) {
        reason = "illegal CAN FD payload length";
        return false;
    }
    return true;
}

bool check_remote_length(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (message.dlc > 8U) {
        reason = "remote requested length exceeds 8 bytes";
        return false;
    }
    return true;
}

bool check_no_payload(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (message.dlc != 0U) {
        reason = "error/overload record carries a payload";
        return false;
    }
    return true;
}

bool check_bus_idle(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (message.dlc != 0U || message.can_id != 0U) {
        reason = "bus-idle record carries an identifier or payload";
        return false;
    }
    return true;
}

bool check_length(const hwcan::CanMessage& message, const char*& reason) noexcept {
    switch (message.kind) {
        case hwcan::CanMessageKind::ClassicData: return check_classic_length(message, reason);
        case hwcan::CanMessageKind::FdData:      return check_fd_length(message, reason);
        case hwcan::CanMessageKind::Remote:      return check_remote_length(message, reason);
        case hwcan::CanMessageKind::Error:
        case hwcan::CanMessageKind::Overload:    return check_no_payload(message, reason);
        case hwcan::CanMessageKind::BusIdle:     return check_bus_idle(message, reason);
    }
    reason = "unknown message kind";
    return false;
}

bool check_identifier(const hwcan::CanMessage& message, const char*& reason) noexcept {
    if (message.extended && message.can_id > 0x1FFFFFFFU) {
        reason = "29-bit identifier out of range";
        return false;
    }
    if (!message.extended && message.can_id > 0x7FFU) {
        reason = "11-bit identifier out of range";
        return false;
    }
    return true;
}

} // namespace

ViewValidation validate_for_view(const hwcan::CanMessage& message) noexcept {
    ViewValidation result{};
    result.timestamp_usable = message.frame_flags.has(hwcan::CanFrameFlags::has_hardware_timestamp);
    result.sequence_usable = message.frame_flags.has(hwcan::CanFrameFlags::has_hardware_sequence);
    result.valid = check_length(message, result.reason) && check_identifier(message, result.reason);
    return result;
}

} // namespace nexigen::canview
