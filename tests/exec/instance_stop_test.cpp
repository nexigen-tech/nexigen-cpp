// nexigen::exec stop-path primitives (change raise-aggregate-coverage, task
// 3.2): group signalling, settle polling and exit-record finalization.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/exec/instance/detail/instance_stop.hpp>
#include <nexigen/exec/process/sys_helpers.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>
#include <nexigen/exec/process/terminated_by.hpp>

namespace exec = nexigen::exec;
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

[[nodiscard]] std::string temp_dir() {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/nexigen_instance_stop_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

void remove_tree(const std::string& path) {
    std::error_code error;
    std::filesystem::remove_all(path, error);
}

[[nodiscard]] exec::ExitMetadata read_exit(const std::string& path) {
    exec::ExitMetadata metadata{};
    static_cast<void>(exec::read_json_into(path, metadata));
    return metadata;
}

void test_group_signal() {
    bool sent = false;
    std::optional<std::int32_t> last;
    // Signal 0 to our own process group is a pure existence probe.
    NX_CHECK(exec::detail::send_group_signal(::getpgrp(), 0, sent, last).has_value());
    NX_CHECK(sent);
    NX_CHECK(last.has_value() && *last == 0);

    // A missing group reports ESRCH as a successful no-op.
    sent = false;
    last.reset();
    NX_CHECK(exec::detail::send_group_signal(999'999, SIGTERM, sent, last).has_value());
    NX_CHECK(!sent);
    NX_CHECK(!last.has_value());
}

void test_attribution() {
    NX_CHECK(exec::detail::attribution(true, false, 0) == exec::TerminatedBy::ExecutionManager);
    NX_CHECK(exec::detail::attribution(false, false, 0) == exec::TerminatedBy::Unknown);

    const pid_t exited = ::fork();
    if (exited == 0) {
        _exit(0);
    }
    NX_CHECK(exited > 0);
    if (exited > 0) {
        int status = 0;
        static_cast<void>(::waitpid(exited, &status, 0));
        NX_CHECK(exec::detail::attribution(false, true, status) == exec::TerminatedBy::Self);
    }

    const pid_t terminated = ::fork();
    if (terminated == 0) {
        static_cast<void>(::raise(SIGTERM));
        _exit(1);
    }
    NX_CHECK(terminated > 0);
    if (terminated > 0) {
        int status = 0;
        static_cast<void>(::waitpid(terminated, &status, 0));
        NX_CHECK(exec::detail::attribution(false, true, status) ==
                 exec::TerminatedBy::ExecutionManager);
    }

    // A signal outside the stop vocabulary stays unknown.
    const pid_t interrupted = ::fork();
    if (interrupted == 0) {
        static_cast<void>(::raise(SIGINT));
        _exit(1);
    }
    NX_CHECK(interrupted > 0);
    if (interrupted > 0) {
        int status = 0;
        static_cast<void>(::waitpid(interrupted, &status, 0));
        NX_CHECK(exec::detail::attribution(false, true, status) == exec::TerminatedBy::Unknown);
    }
}

void test_settle_polling() {
    const std::string root = temp_dir();
    const std::string exit_path = root + "/exit.json";
    {
        std::ofstream output(exit_path, std::ios::binary);
        output << "{}";
    }

    // Already settled: exit record present and the group is gone.
    NX_CHECK(exec::detail::wait_for_exit_or_settle(
        exec::detail::monotonic_now_ns() + 1'000'000'000ULL, exit_path, 999'999));
    // Deadline already passed.
    NX_CHECK(!exec::detail::wait_for_exit_or_settle(exec::detail::monotonic_now_ns(), exit_path,
                                                    999'999));
    remove_tree(root);
}

void test_finalize() {
    const std::string root = temp_dir();
    const std::string exit_path = root + "/exit.json";
    exec::ResourceMetadata resource{};
    resource.start_time_mono_ns = exec::detail::monotonic_now_ns();

    // Existing record, signal sent, dead group: attribution is rewritten.
    {
        nlohmann::json document;
        exec::to_json(document, exec::ExitMetadata{});
        NX_CHECK(exec::write_json_file(exit_path, document).has_value());
    }
    NX_CHECK(exec::detail::finalize_stop(exit_path, 999'999, resource, true, SIGTERM).has_value());
    NX_CHECK(read_exit(exit_path).terminated_by == exec::TerminatedBy::ExecutionManager);

    // Existing record, no signal: attribution stays untouched.
    NX_CHECK(
        exec::detail::finalize_stop(exit_path, 999'999, resource, false, std::nullopt).has_value());

    // Existing record but a live group is still a failed stop.
    NX_CHECK(!exec::detail::finalize_stop(exit_path, ::getpgrp(), resource, false, std::nullopt)
                  .has_value());

    // Missing record with a dead group: a fallback record is published.
    std::error_code error;
    static_cast<void>(std::filesystem::remove(exit_path, error));
    NX_CHECK(
        exec::detail::finalize_stop(exit_path, 999'999, resource, false, std::nullopt).has_value());
    NX_CHECK(read_exit(exit_path).terminated_by == exec::TerminatedBy::Unknown);

    // Missing record with a live group: fallback is written, stop still fails.
    static_cast<void>(std::filesystem::remove(exit_path, error));
    NX_CHECK(
        !exec::detail::finalize_stop(exit_path, ::getpgrp(), resource, true, SIGTERM).has_value());
    NX_CHECK(read_exit(exit_path).terminated_by == exec::TerminatedBy::ExecutionManager);

    // A future start timestamp keeps the uptime at zero.
    exec::ResourceMetadata future{};
    future.start_time_mono_ns = exec::detail::monotonic_now_ns() + 1'000'000'000'000ULL;
    static_cast<void>(std::filesystem::remove(exit_path, error));
    NX_CHECK(
        exec::detail::finalize_stop(exit_path, 999'999, future, false, std::nullopt).has_value());
    NX_CHECK(read_exit(exit_path).uptime_s == 0U);

    // Rewriting an absent record is a no-op.
    exec::detail::rewrite_terminated_by(root + "/absent.json",
                                        exec::TerminatedBy::ExecutionManager);
    remove_tree(root);
}

} // namespace

int main() {
    test_group_signal();
    test_attribution();
    test_settle_polling();
    test_finalize();
    std::printf("instance_stop: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
