// nexigen::runtime — thread affinity for the observability modules
// (change dedup-affinity-core; spec core/affinity; moved by change
// split-core-runtime).
//
// ONE implementation of the uint64-core-mask surface (`pin_self` /
// `self_affinity`) that the chrono/logging/metrics/tracing modules used to
// carry as four byte-identical private copies (`settings_io.hpp` "three
// near-identical copy groups collapse into one" precedent — affinity is the
// remaining group of that wave). The per-module `<module>/detail/affinity.hpp`
// headers are forward-only shims.
//
// DETAIL DISCLAIMER (mirrors settings_io.hpp and fixed_writer.hpp): the
// namespace keeps a dedicated name (`nexigen::core::affinity`) so test
// scopes that `using namespace nexigen::core` never learn a SECOND bare
// `detail` candidate name. The namespace stays `core` in this change (ADR
// 0024, decision 2): the module boundary is the rank table and the target.
//
// Calling convention: callers run these ON THE THREAD TO BE PINNED — the
// worker pins itself as the first act inside its body, because
// std::jthread creation is asynchronous and pinning from the spawning
// thread could pin the wrong schedule window.
//
// Cold-path scope: pinning/querying runs only at worker/provider start
// (never inside a producer loop). The definitions are compiled in
// `src/runtime/affinity.cpp` (design D3) so consumer TUs only parse the
// declarations.
#pragma once

#include <cstdint>

#include <nexigen/core/error_code.hpp>

namespace nexigen::core::affinity {

/// @brief Pin the calling thread to the CPUs selected by `core_mask`.
///
/// Bit `i` selects CPU `i`. The mask is converted through the shared
/// `core/thread-management` machinery and applied with
/// `pthread_setaffinity_np` to the calling thread only; `noexcept`,
/// allocation-free, cold-path only (worker or provider start).
///
/// @param core_mask Bit mask of CPUs to pin to; bit `i` means CPU `i`.
/// @return `Status{}` on success; `InvalidArgument` for a zero mask (no syscall
///         runs and the affinity is untouched); `SystemError` when the pthread
///         call fails, including a mask naming cores the process may not use.
/// @note Spec `core/affinity`, requirement "Pinning the calling thread by core
///       mask".
/// @warning Call it on the thread to be pinned as that thread's first act;
///          never call `.value()` on the returned status (see `result.hpp`).
[[nodiscard]] Status pin_self(std::uint64_t core_mask) noexcept;

/// @brief Read the calling thread's current affinity into a uint64 mask.
///
/// Cores above bit 63 are unrepresentable in the uint64 mask and silently
/// dropped; `noexcept`, allocation-free, cold-path only.
///
/// @param core_mask_out Receives the affinity mask; untouched when the call
///        fails.
/// @return `Status{}` on success; `SystemError` when `pthread_getaffinity_np`
///         fails.
/// @note Spec `core/affinity`, requirement "Querying the calling thread's
///       affinity".
/// @warning Call it on the thread whose mask is requested; never call
///          `.value()` on the returned status (see `result.hpp`).
[[nodiscard]] Status self_affinity(std::uint64_t& core_mask_out) noexcept;

} // namespace nexigen::core::affinity
