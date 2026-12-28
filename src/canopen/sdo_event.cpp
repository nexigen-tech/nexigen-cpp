#include <nlohmann/json.hpp>

#include <nexigen/canopen/sdo_event.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::canopen {

namespace {

std::uint32_t read_le32(const std::uint8_t* data) noexcept {
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8U) |
           (static_cast<std::uint32_t>(data[2]) << 16U) |
           (static_cast<std::uint32_t>(data[3]) << 24U);
}

} // namespace

namespace {

std::optional<SdoEvent> decode_sdo_response(const nexigen::wire::can::CanMessage& message,
                                            SdoEvent event) noexcept {
    const std::uint8_t command = message.data[0];
    if (command == 0x60U) {
        event.kind = SdoEventKind::DownloadResponse;
        return event;
    }
    if ((command & 0xE0U) == 0x00U) {
        event.kind = SdoEventKind::UploadSegment;
        event.segmented = true;
        event.last = (command & 0x02U) == 0U;
        return event;
    }
    if ((command & 0xE0U) != 0x40U || (command & 0x01U) == 0U) {
        return std::nullopt;
    }
    event.kind = SdoEventKind::UploadResponse;
    if ((command & 0x02U) == 0U) {
        event.segmented = true;
        return event;
    }
    const std::size_t bytes = 4U - ((command >> 2U) & 0x03U);
    event.segmented = false;
    event.value_bytes = static_cast<std::uint8_t>(bytes);
    std::uint32_t value = 0U;
    for (std::size_t index = 0U; index < bytes && 4U + index < message.dlc; ++index) {
        value |= static_cast<std::uint32_t>(message.data[4U + index]) << (8U * index);
    }
    event.value = value;
    return event;
}

std::optional<SdoEvent> decode_sdo_request(const nexigen::wire::can::CanMessage& message,
                                           SdoEvent event) noexcept {
    const std::uint8_t command = message.data[0];
    if ((command & 0xE0U) == 0x00U) {
        event.kind = SdoEventKind::DownloadSegment;
        event.segmented = true;
        event.last = (command & 0x02U) == 0U;
        return event;
    }
    if (command == 0x40U) {
        event.kind = SdoEventKind::UploadRequest;
        return event;
    }
    if ((command & 0xE0U) != 0x20U || (command & 0x01U) == 0U) {
        return std::nullopt;
    }
    if ((command & 0x02U) != 0U) {
        event.kind = SdoEventKind::ExpeditedWriteRequest;
        return event;
    }
    const std::size_t size = message.dlc >= 8U ? read_le32(&message.data[4]) : 0U;
    event.segmented = true;
    event.kind = size > 4096U ? SdoEventKind::TooLarge : SdoEventKind::SegmentedDownloadRequest;
    return event;
}

} // namespace

std::optional<SdoEvent> decode_sdo_frame(const nexigen::wire::can::CanMessage& message,
                                         bool response) noexcept {
    if (message.dlc < 4U) {
        return std::nullopt;
    }
    SdoEvent event{};
    event.response = response;
    event.index = static_cast<std::uint16_t>(message.data[1]) |
                  static_cast<std::uint16_t>(static_cast<std::uint16_t>(message.data[2]) << 8U);
    event.subindex = message.data[3];
    if (message.data[0] == 0x80U) {
        event.kind = SdoEventKind::Abort;
        event.abort_code = message.dlc >= 8U ? read_le32(&message.data[4]) : 0U;
        return event;
    }
    return response ? decode_sdo_response(message, event) : decode_sdo_request(message, event);
}

void to_json(nlohmann::json& j, const SdoEvent& event) {
    j = nlohmann::json{{"kind", event.kind},
                       {"response", event.response},
                       {"segmented", event.segmented},
                       {"last", event.last},
                       {"index", event.index},
                       {"subindex", event.subindex},
                       {"abort_code", event.abort_code},
                       {"value", event.value},
                       {"value_bytes", event.value_bytes},
                       {"size", event.size}};
}

void from_json(const nlohmann::json& j, SdoEvent& event) noexcept {
    if (!j.is_object()) {
        return;
    }
    core::mandate::read_enum(j, "kind", event.kind);
    static_cast<void>(core::json_field::read_bool(j, "response", event.response));
    static_cast<void>(core::json_field::read_bool(j, "segmented", event.segmented));
    static_cast<void>(core::json_field::read_bool(j, "last", event.last));
    static_cast<void>(core::json_field::read_unsigned(j, "index", event.index));
    static_cast<void>(core::json_field::read_unsigned(j, "subindex", event.subindex));
    static_cast<void>(core::json_field::read_unsigned(j, "abort_code", event.abort_code));
    static_cast<void>(core::json_field::read_unsigned(j, "value", event.value));
    static_cast<void>(core::json_field::read_unsigned(j, "value_bytes", event.value_bytes));
    static_cast<void>(core::json_field::read_unsigned(j, "size", event.size));
}

} // namespace nexigen::canopen
