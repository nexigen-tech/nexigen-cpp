// nexigen-logd — per-session storage accounting and graceful-exit status
// (change fix-logd-storage-exit-status; spec logging/log-daemon, requirement
// "Daemon reports storage failures").
//
// The two counters are reported in the final `stopped` summary, but only
// storage failures decide the process status: a skipped oversized line is not
// a storage failure and must not trigger a supervisor restart (design D3).
#pragma once

#include <cstdint>

namespace nexigen::logd {

/// @brief Lifetime counters of one daemon drain session.
///
/// `storage_errors` counts open/write/rename/`fsync`/close failures reported by
/// the sink; `skipped_lines` counts frames whose rendered line did not fit the
/// pending-batch scratch. Both are printed on graceful shutdown, but only
/// storage failures affect the exit status.
struct SessionCounters {
    std::uint64_t storage_errors{0}; ///< storage operations that failed
    std::uint64_t skipped_lines{0};  ///< lines dropped because they did not fit

    /// @brief Record one reported storage failure.
    void on_storage_failure() noexcept { ++storage_errors; }

    /// @brief Record one line skipped because it did not fit the scratch.
    ///
    /// Skipped oversized lines stay in the summary but never make the process
    /// look degraded, so a single malformed frame cannot cause a restart loop.
    void on_skipped_line() noexcept { ++skipped_lines; }

    /// @brief Exit status of a gracefully stopped session.
    ///
    /// @return 1 when at least one storage failure was seen, 0 otherwise.
    /// @note Deliberately independent of `skipped_lines` (design D3).
    [[nodiscard]] constexpr int exit_status() const noexcept {
        return storage_errors == 0U ? 0 : 1;
    }
};

} // namespace nexigen::logd
