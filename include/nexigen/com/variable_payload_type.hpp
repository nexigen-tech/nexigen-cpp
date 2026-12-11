// nexigen::com — shared setup for bounded variable-size endpoints (change
// video-as-com-stream).
//
// Both endpoints must present the same runtime payload identity to the
// transport: a dynamic slice whose type name is the producer-announced name.
// iceoryx2 allows that override only for the custom payload marker, so the
// helper pins the element type and copies the name into the transport's fixed
// type-name slot.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include <iox2/iceoryx2.hpp>

namespace nexigen::com::detail {

/// @brief Payload shape of every bounded variable-size service.
///
/// The custom marker is one byte, so `number_of_elements` is also the sample's
/// byte length; the runtime type name supplied by the producer carries the
/// semantic identity instead of the C++ template name.
using VariablePayloadSlice = iox2::bb::Slice<iox2::CustomPayloadMarker>;

/// @brief Override a publish-subscribe builder with the variable payload type.
///
/// @tparam Builder `iox2::ServiceBuilderPublishSubscribe` for the variable
///         payload slice.
/// @param builder Builder to configure in place.
/// @param type_name Producer-announced payload type name.
/// @note The transport copies the name into its fixed-size slot during the
///       call, so the caller's view need not outlive it.
template <class Builder>
void apply_variable_payload_type(Builder& builder, std::string_view type_name) {
    const std::string name(type_name);
    const iox2::TypeDetail detail(iox2::TypeVariant::Dynamic, name.c_str(),
                                  sizeof(iox2::CustomPayloadMarker),
                                  alignof(iox2::CustomPayloadMarker));
    iox2::set_payload_type_details(builder, detail);
}

} // namespace nexigen::com::detail
