// nexigen::canopen::decode — PDO mapping unpacking.
#pragma once

#include <cstdint>

#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/co_decoded.hpp>

#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/eds_pdo_mapping.hpp>

namespace nexigen::canopen::decode {

using canopen::EdsDictionary;
using canopen::EdsPdoMapping;

/// @brief Unpack one PDO payload using a mapping snapshot.
/// @param message Frame.
/// @param mapping Mapping for this PDO.
/// @param dictionary Bound dictionary, or `nullptr` for raw decode.
/// @param out Decoded output.
/// @return `true` when at least one signal was decoded.
bool decode_pdo(const nexigen::wire::can::CanMessage& message, const EdsPdoMapping& mapping,
                const EdsDictionary* dictionary, CoDecoded& out) noexcept;

} // namespace nexigen::canopen::decode
