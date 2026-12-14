// libFuzzer harness for CANopen EDS parsing and SDO assembly.
// Built only with -DNEXIGEN_BUILD_FUZZERS=ON (Clang).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include <nexigen/canopen/eds_access.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/canopen/sdo_assembler.hpp>
#include <nexigen/wire/can/can_message.hpp>

namespace canopen = nexigen::canopen;
namespace hw = nexigen::wire::can;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0U) {
        return 0;
    }
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    static_cast<void>(canopen::EdsParser::parse(text, "fuzz"));
    static_cast<void>(canopen::parse_eds_access(text));

    canopen::SdoAssembler assembler;
    for (std::size_t offset = 0; offset + 3U <= size && offset < 13U * 64U; offset += 13U) {
        hw::CanMessage message{};
        message.can_id = 0x600U + (data[offset] & 0x7FU);
        message.kind = hw::CanMessageKind::ClassicData;
        message.dlc = static_cast<std::uint8_t>(
            std::min<std::uint8_t>(static_cast<std::uint8_t>(data[offset + 1U] & 0x0FU), 8U));
        const std::size_t available = size - (offset + 2U);
        const std::size_t take = std::min<std::size_t>(message.dlc, available);
        message.dlc = static_cast<std::uint8_t>(take);
        std::copy_n(data + offset + 2U, take, message.data.begin());
        canopen::SdoEvent event{};
        static_cast<void>(assembler.feed(message, (data[offset + 2U] & 0x01U) != 0U,
                                         static_cast<std::uint64_t>(offset) * 1'000U, event));
        while (assembler.take_completed().has_value()) {}
        assembler.expire(static_cast<std::uint64_t>(offset) * 2'000U);
    }
    return 0;
}
