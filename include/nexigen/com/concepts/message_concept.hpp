// nexigen::com — the payload contract (change add-com-module;
// spec com/publish-subscribe "Trivially-copyable message contract").
//
// Unified onto core::concepts::Message by change unify-core-concepts: the
// constraint stays visible under the com name, but its definition no longer
// lives in this module.
#pragma once

#include <nexigen/core/concepts/logger_concept.hpp>
#include <type_traits>

namespace nexigen::com::concepts {

/// @brief Payload contract for every `com` port template.
///
/// An alias of `core::concepts::Message<T>`, satisfied exactly when
/// `std::is_trivially_copyable_v<T>` holds.
///
/// @tparam T Candidate payload type.
/// @note Spec `com/publish-subscribe`, requirement "Trivially-copyable message
///       contract".
template <class T>
concept Message = core::concepts::Message<T>;

} // namespace nexigen::com::concepts

// nexigen::com — event payload contract.

namespace nexigen::com::concepts {

/// @brief Payload contract for the event system.
///
/// This is the event-specific name for the same trivially-copyable shared-memory
/// contract as `Message<T>`. It is intentionally a named concept so the event
/// system can add constraints later without changing every signature.
///
/// @tparam T Candidate event payload type.
/// @note Spec `com/event-system`, requirement "Event payload contract";
///       references the `com/publish-subscribe` "Trivially-copyable message
///       contract".
template <class T>
concept EventPayload = Message<T>;

} // namespace nexigen::com::concepts

// nexigen::com — bounded variable-size payload contract (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
//
// A bounded variable-size payload carries a runtime-length sequence of
// trivially-copyable elements through the same shared-memory pool as the
// fixed-size Message. The element type is shared by the publisher and the
// subscriber, while the element count is decided per sample.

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
