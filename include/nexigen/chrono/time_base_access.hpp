// nexigen::chrono — public access to the mapped time-base segment.
//
// The segment, the seqlock writer and the seqlock reader are implementation
// details of the shared-memory publication contract: they are only meaningful
// together, so this header re-exports exactly those three types. Applications
// (the embedded time base), the `nexigen-chronod` publisher and the
// `nexigen-traced` fixture use this header; everything else in
// `nexigen/chrono/detail/` stays private.
//
// @note Spec `chrono/time-base`, requirement "Shared-memory publication
//       contract".
#pragma once

#include <nexigen/chrono/detail/time_base_segment.hpp>
#include <nexigen/chrono/detail/time_base_seqlock.hpp>

namespace nexigen::chrono::time_base_access {

/// @brief One mapped time-base segment, owned or attached.
using detail::TimeBaseSegment;
/// @brief The single writer of a mapped time-base block.
using detail::TimeBaseWriter;
/// @brief A read-only view of a mapped time-base block.
using detail::TimeBaseReader;

} // namespace nexigen::chrono::time_base_access
