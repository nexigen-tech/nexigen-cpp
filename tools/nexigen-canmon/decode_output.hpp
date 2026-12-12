#pragma once

#include <string>
#include <string_view>

#include <nexigen/canopen/decode/co_decoded.hpp>

namespace nexigen::tools::canmon {

/// @brief Render one decoded record as a monitor line.
/// @param decoded Decoded CANopen record.
/// @param channel Channel name to prefix or add as a field.
/// @param json Emit the `CoDecoded` JSON object plus `channel` instead of text.
/// @return One line without the trailing newline.
[[nodiscard]] std::string render(const nexigen::canopen::decode::CoDecoded& decoded,
                                 std::string_view channel, bool json);

} // namespace nexigen::tools::canmon
