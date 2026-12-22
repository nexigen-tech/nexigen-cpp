// nexigen::exec low-level supervisor helpers (change raise-aggregate-coverage,
// task 3.2): pipe I/O, process/group liveness, /proc identity and start-report
// handshake edge branches.
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <cstdint>
#include <sys/wait.h>
#include <unistd.h>

#include <nexigen/exec/control/detail/start_report.hpp>
#include <nexigen/exec/detail/sys_helpers.hpp>

namespace detail = nexigen::exec::detail;
namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void test_time_and_paths() {
    NX_CHECK(detail::monotonic_now_ns() > 0U);
    NX_CHECK(!detail::utc_now_rfc3339().empty());
    NX_CHECK(detail::file_exists("/tmp"));
    NX_CHECK(!detail::file_exists("/tmp/nexigen-definitely-absent-helper"));
    NX_CHECK(detail::validate_env_entries({}).has_value());
    NX_CHECK(detail::validate_env_entries({{"KEY", "VALUE"}}).has_value());
    NX_CHECK(!detail::validate_env_entries({{"", "VALUE"}}).has_value());
    NX_CHECK(!detail::validate_env_entries({{"A=B", "VALUE"}}).has_value());
    NX_CHECK(!detail::validate_env_entries({{std::string("A\0B", 3), "VALUE"}}).has_value());
    NX_CHECK(!detail::validate_env_entries({{"KEY", std::string("V\0X", 3)}}).has_value());
}

void test_pipe_io() {
    int fds[2]{};
    NX_CHECK(::pipe(fds) == 0);
    const char payload[4] = {'a', 'b', 'c', 'd'};
    NX_CHECK(detail::write_all(fds[1], payload, sizeof(payload)));
    NX_CHECK(detail::write_all(fds[1], payload, 0U));
    static_cast<void>(::close(fds[1]));
    char read_back[4]{};
    NX_CHECK(detail::read_all(fds[0], read_back, sizeof(read_back)));
    NX_CHECK(std::memcmp(read_back, payload, sizeof(payload)) == 0);
    // EOF on a short read is a failure, not a partial success.
    NX_CHECK(!detail::read_all(fds[0], read_back, sizeof(read_back)));
    static_cast<void>(::close(fds[0]));

    // A write to a closed pipe reports failure without terminating.
    int closed[2]{};
    NX_CHECK(::pipe(closed) == 0);
    static_cast<void>(::close(closed[0]));
    NX_CHECK(!detail::write_all_no_sigpipe(closed[1], payload, sizeof(payload)));
    static_cast<void>(::close(closed[1]));
}

void test_process_liveness() {
    NX_CHECK(!detail::process_alive(0));
    NX_CHECK(detail::process_alive(::getpid()));
    NX_CHECK(!detail::process_alive(999'999));
    NX_CHECK(!detail::group_alive(0));
    NX_CHECK(detail::group_alive(::getpgrp()));
    NX_CHECK(!detail::group_alive(999'999));
    NX_CHECK(detail::proc_start_ticks(0) == 0U);
    NX_CHECK(detail::proc_start_ticks(::getpid()) > 0U);
    NX_CHECK(detail::proc_start_ticks(999'999) == 0U);
    NX_CHECK(detail::identity_matches(0, 0U));
    NX_CHECK(detail::identity_matches(::getpid(), 0U));
    const auto ticks = detail::proc_start_ticks(::getpid());
    NX_CHECK(detail::identity_matches(::getpid(), ticks));
    NX_CHECK(!detail::identity_matches(::getpid(), ticks + 1U));

    // A zombie is not a live process.
    const pid_t child = ::fork();
    if (child == 0) {
        _exit(0);
    }
    NX_CHECK(child > 0);
    if (child > 0) {
        // Give the child time to enter the zombie state.
        for (int attempt = 0; attempt < 100; ++attempt) {
            if (!detail::process_alive(child)) {
                break;
            }
            ::usleep(1000);
        }
        NX_CHECK(!detail::process_alive(child));
        int status = 0;
        static_cast<void>(::waitpid(child, &status, 0));
    }
}

void test_start_report() {
    int fds[2]{};
    NX_CHECK(::pipe(fds) == 0);
    const detail::StartReport report{::getpid(), 0};
    NX_CHECK(detail::write_start_report(fds[1], report));
    static_cast<void>(::close(fds[1]));
    NX_CHECK(detail::read_start_report(fds[0], -1).has_value());

    int failed[2]{};
    NX_CHECK(::pipe(failed) == 0);
    NX_CHECK(detail::write_start_report(failed[1], detail::StartReport{0, 0}));
    static_cast<void>(::close(failed[1]));
    NX_CHECK(!detail::read_start_report(failed[0], -1).has_value());

    // Reaping a supervisor that never existed returns without blocking.
    detail::reap_failed_supervisor(-1);
    // A pid that is not our child reports ECHILD immediately.
    detail::reap_failed_supervisor(::getpid());

    // A live supervisor that ignores the report keeps the launcher waiting at
    // most five seconds before giving up.
    const pid_t stuck = ::fork();
    if (stuck == 0) {
        ::sleep(6);
        _exit(0);
    }
    NX_CHECK(stuck > 0);
    if (stuck > 0) {
        const std::uint64_t before = detail::monotonic_now_ns();
        detail::reap_failed_supervisor(stuck);
        NX_CHECK(detail::monotonic_now_ns() - before >= 4'000'000'000ULL);
        static_cast<void>(::kill(stuck, SIGKILL));
        int status = 0;
        static_cast<void>(::waitpid(stuck, &status, 0));
    }
}

} // namespace

int main() {
    test_time_and_paths();
    test_pipe_io();
    test_process_liveness();
    test_start_report();
    std::printf("sys_helpers: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
