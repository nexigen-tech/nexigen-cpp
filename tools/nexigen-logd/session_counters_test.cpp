// nexigen-logd — session counters and graceful-exit status
// (change fix-logd-storage-exit-status; spec logging/log-daemon, requirement
// "Daemon reports storage failures").
//
// The skip path is not reachable end-to-end through frames (a 211-byte payload
// renders far below the 32 KiB half-buffer flush threshold), so the
// skip-plus-status rule is pinned here instead of by a daemon run.
#include <cstdint>
#include <cstdio>

#include "nexigen-logd/session_counters.hpp"

namespace {
int g_failures = 0;
#define CHECK(...)                                                                                 \
    do {                                                                                           \
        if (!(__VA_ARGS__)) {                                                                      \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #__VA_ARGS__);                      \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (false)
} // namespace

int main() {
    using nexigen::logd::SessionCounters;

    // A clean session exits 0 (scenario "Clean shutdown remains zero").
    SessionCounters clean{};
    CHECK(clean.storage_errors == 0U);
    CHECK(clean.skipped_lines == 0U);
    CHECK(clean.exit_status() == 0);

    // Skipped oversized lines stay in the summary but never change the status
    // (scenario "Skipped lines alone keep the clean status").
    SessionCounters skipped{};
    skipped.on_skipped_line();
    skipped.on_skipped_line();
    skipped.on_skipped_line();
    CHECK(skipped.skipped_lines == 3U);
    CHECK(skipped.storage_errors == 0U);
    CHECK(skipped.exit_status() == 0);

    // A storage failure makes the graceful stop non-zero (scenario "Storage
    // failure makes graceful shutdown non-zero").
    SessionCounters failed{};
    failed.on_storage_failure();
    CHECK(failed.storage_errors == 1U);
    CHECK(failed.skipped_lines == 0U);
    CHECK(failed.exit_status() == 1);

    // Mixed loss: skipped lines do not mask the storage failure.
    SessionCounters mixed{};
    mixed.on_skipped_line();
    mixed.on_storage_failure();
    mixed.on_skipped_line();
    CHECK(mixed.storage_errors == 1U);
    CHECK(mixed.skipped_lines == 2U);
    CHECK(mixed.exit_status() == 1);

    if (g_failures == 0) {
        std::printf("session counters: clean, skipped-only, storage-failure and mixed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
