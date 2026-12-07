// nexigen::com — bounded variable-size payload contract (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
//
// A bounded variable-size payload carries a runtime-length sequence of
// trivially-copyable elements through the same shared-memory pool as the
// fixed-size Message. The element type is shared by the publisher and the
// subscriber, while the element count is decided per sample.
#pragma once

#include <type_traits>

namespace nexigen::com::concepts {

/// @brief Element contract for a bounded variable-size payload.
///
/// Satisfied by byte-like elements: trivially copyable, `sizeof(T) == 1`, and
/// `alignof(T) == 1`. The transport transmits the sample as a byte slice, so a
/// wider element would require a different alignment contract. `std::byte` is
/// the usual choice.
///
/// @tparam T Candidate element type.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication". The sample length travels with the sample, so the
///       element type alone never fixes the payload size.
template <class T>
concept BoundedPayload =
    !std::is_void_v<T> && std::is_trivially_copyable_v<T> && sizeof(T) == 1U && alignof(T) == 1U;

} // namespace nexigen::com::concepts
