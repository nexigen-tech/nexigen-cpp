// nexigen::metrics — process-wide change-detection activation flag (design D1).
//
// The per-unit generation counters exist only to serve a provider that omits
// unchanged records (`publish_unchanged == false`). Maintaining them in the
// default configuration is pure hot-path overhead, so the storage primitives
// bump a generation only while this sticky flag is set.
//
// A provider whose config enables change-detection sets the flag once in its
// constructor, before it can create any instrument. The flag is never cleared:
// it is a monotonic OR across providers, and the worst case for a later
// non-detecting provider is a counter nobody reads.
#pragma once

#include <atomic>

namespace nexigen::metrics::detail {

/// @brief Sticky process-wide flag: `true` once any provider enables
///        change-detection publishing.
///
/// Read relaxed at the top of every generation bump. Write-once (false -> true)
/// by the owning `MetricProvider` constructor; never reset. A provider that
/// reads generations sets the flag before it creates instruments, so a relaxed
/// read may miss the transition by at most one record for a provider that does
/// not read generations anyway.
inline std::atomic<bool> change_detection_active{false};

} // namespace nexigen::metrics::detail
