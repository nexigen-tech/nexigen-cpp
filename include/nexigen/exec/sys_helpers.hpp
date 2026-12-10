// nexigen::exec — public access to the shared cold-path helpers.
//
// `hub` (the read-only observatory) needs the monotonic clock helper for its
// staleness bookkeeping. The helper lives in `exec::detail` together with the
// supervision helpers; this header exposes just the one function `hub` uses, so
// the rest of the detail header stays private.
//
// @note Spec `exec/process-supervision`, requirement "`supervise_child`
//       delegates to wait helpers".
#pragma once

#include <nexigen/exec/detail/sys_helpers.hpp>

namespace nexigen::exec {

/// @brief Read the monotonic clock in nanoseconds.
///
/// @return `Timestamp::now()` in nanoseconds, or 0 when the clock read fails.
using detail::monotonic_now_ns;

} // namespace nexigen::exec
