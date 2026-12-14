// Shared fixtures for the headless CANopen decode tests.
//
// The EDS document lives once in `tests/canopen/fixtures/decode.eds`; the
// helpers below read that file so the tests and the golden cannot drift apart.
#pragma once

#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <sstream>
#include <string>

#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>

#ifndef NEXIGEN_DECODE_FIXTURE_DIR
#error "NEXIGEN_DECODE_FIXTURE_DIR must point at tests/canopen/fixtures"
#endif

namespace nexigen::canopen::decode::test {

/// @brief Contents of `tests/canopen/fixtures/decode.eds`.
inline std::string eds_text() {
    std::ifstream in(std::string{NEXIGEN_DECODE_FIXTURE_DIR} + "/decode.eds", std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

/// @brief Parse the fixture EDS with a stable source path.
inline std::shared_ptr<const EdsDictionary> make_dictionary() {
    auto parsed = EdsParser::parse(eds_text(), "decode.eds");
    if (!parsed.ok()) {
        return nullptr;
    }
    return std::shared_ptr<const EdsDictionary>(std::move(parsed.dictionary));
}

/// @brief Build one classic CAN frame on channel 1.
inline nexigen::wire::can::CanMessage make_message(std::uint32_t can_id,
                                                   std::initializer_list<std::uint8_t> data) {
    nexigen::wire::can::CanMessage message{};
    message.channel_id = 1U;
    message.can_id = can_id;
    message.dlc = static_cast<std::uint8_t>(data.size());
    std::size_t index = 0U;
    for (const std::uint8_t value : data) {
        if (index < message.data.size()) {
            message.data[index++] = value;
        }
    }
    return message;
}

/// @brief Registry with one bound Drive node (channel 1, node 2).
struct Fixture {
    std::shared_ptr<const EdsDictionary> dictionary{};
    CanOpenRegistry registry{};

    explicit Fixture(std::shared_ptr<const EdsDictionary> shared) : dictionary(std::move(shared)) {
        if (dictionary != nullptr) {
            static_cast<void>(
                registry.bind(1U, 2U, "Drive", 0xFF00FF00U, dictionary, "decode.eds"));
        }
    }

    Fixture() : Fixture(make_dictionary()) {}

    /// @brief Whether the EDS parsed and the node bound.
    [[nodiscard]] bool valid() const {
        return dictionary != nullptr && registry.find(1U, 2U) != nullptr;
    }
};

} // namespace nexigen::canopen::decode::test
