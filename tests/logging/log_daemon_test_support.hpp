// Shared harness and real-daemon fixtures for the split log_daemon test TUs.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <csignal>
#include <cstdlib>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/domain_coefficient.hpp>
#include <nexigen/chrono/lock_state.hpp>
#include <nexigen/chrono/service_flags.hpp>
#include <nexigen/chrono/sync_mode.hpp>
#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/chrono/time_base_block.hpp>
#include <nexigen/chrono/time_base_status.hpp>
#include <nexigen/chrono/time_domain.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/logging/log_service_options.hpp>

#include <type_traits>
#include <nexigen/logging/log_frame.hpp>

#include "log_shape_test_support.hpp"
#include "logging_test_paths.hpp"

namespace com = nexigen::com;
namespace logging = nexigen::logging;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;

using Clock = std::chrono::steady_clock;
constexpr auto kReadinessTimeout = std::chrono::milliseconds{10000};
constexpr auto kPollInterval = std::chrono::milliseconds{5};

inline int g_checks = 0;
inline int g_failures = 0;
inline const char* g_daemon_bin = nullptr;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

inline void run_suite(const char* name, void (*body)()) {
    int cb = g_checks, fb = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - cb, g_failures - fb);
}

template <class L> inline void wait_writer(L& l) {
    for (int i = 0; i < 5000 && !l.writer_started(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

inline std::string make_unique_service(const char* prefix) {
    return std::string(prefix) + std::to_string(::getpid());
}

inline void write_logd_config(const std::string& cfg_path, const std::string& service,
                              const std::string& log_dir, unsigned flush_ms = 50U,
                              std::uint64_t max_file_size_mb = 20U,
                              std::uint32_t max_archive_files = 5U,
                              std::string_view min_level = "verbose") {
    std::ofstream cfg_file(cfg_path, std::ios::out | std::ios::trunc);
    cfg_file << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
             << "\",\"min_log_level_storage\":\"" << min_level
             << "\",\"batch_flush_interval_ms\":" << flush_ms
             << ",\"max_file_size_mb\":" << max_file_size_mb
             << ",\"max_archive_files\":" << max_archive_files << "}";
}

inline void prepare_root(const std::string& root, const std::string& log_dir) {
    reset_path(root);
    std::error_code ec;
    std::filesystem::create_directories(log_dir, ec);
}

inline pid_t spawn_logd(const char* bin, const std::string& cfg_path, const std::string& out_path) {
    const pid_t pid = ::fork();
    if (pid != 0) {
        return pid;
    }
    const int fd = ::open(out_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        ::dup2(fd, 1);
        ::dup2(fd, 2);
        ::close(fd);
    }
    ::execl(bin, bin, "--config", cfg_path.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
}

inline std::string read_text_file(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

inline bool wait_for_exit(pid_t pid, int& status,
                          std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (Clock::now() < deadline) {
        const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
        if (reaped == pid) {
            return true;
        }
        if (reaped < 0) {
            return false;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
    const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
    return reaped == pid;
}

inline bool logdir_contains_now(const std::string& log_dir, std::string_view needle) {
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(log_dir, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file() || it->file_size() == 0U) {
            continue;
        }
        const std::string content = read_text_file(it->path().string());
        if (content.find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

inline bool logdir_contains(const std::string& log_dir, std::string_view needle,
                            std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (true) {
        if (logdir_contains_now(log_dir, needle)) {
            return true;
        }
        if (Clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
}

inline bool file_contains_now(const std::string& path, std::string_view needle) {
    if (!std::filesystem::exists(path)) {
        return false;
    }
    return read_text_file(path).find(needle) != std::string::npos;
}

inline void stop_logd(pid_t pid) {
    int status = 0;
    ::kill(pid, SIGTERM);
    const auto deadline = Clock::now() + kReadinessTimeout;
    while (Clock::now() < deadline) {
        if (wait_for_exit(pid, status, std::chrono::milliseconds{10})) {
            return;
        }
        // A signal that lands while the WaitSet callback is draining is not
        // observed until the next blocking wait returns; re-raise it to
        // interrupt that wait instead of waiting for the kill fallback.
        ::kill(pid, SIGTERM);
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
}

inline void cleanup_root(const std::string& root) {
    reset_path(root);
}

// A single frame description for the richer daemon tests below: the message,
// explicit monotonic timestamp, level and app code all matter.
struct FrameSpec {
    std::string message;
    std::uint64_t timestamp_ns{123U};
    core::LogLevel level{core::LogLevel::Info};
    std::string_view app{"TEST"};
    std::uint32_t thread_id{7U};
    std::uint16_t version{logging::LogFrame::format_version};
    std::uint32_t pid{0U}; ///< 0 keeps the publishing process id.
};

// Publish frames from a main-thread transport (node + publisher + notifier on
// the caller's thread), mirroring how the metrics sink constructs its transport.
class LogPublisher {
public:
    bool open(const std::string& service) {
        auto node = com::Node::create();
        if (!node) {
            return false;
        }
        const auto name = com::ServiceName::create(service.c_str());
        if (!name) {
            return false;
        }
        auto publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
            *node, *name, logging::log_service_options());
        if (!publisher) {
            return false;
        }
        const auto ev_name = com::ServiceName::create((service + "Event").c_str());
        if (ev_name) {
            auto notifier = com::EventNotifier::create(*node, *ev_name);
            if (notifier) {
                notifier_.emplace(std::move(*notifier));
            }
        }
        node_.emplace(std::move(*node));
        publisher_.emplace(std::move(*publisher));
        return true;
    }

    bool send(const FrameSpec& spec) {
        if (!publisher_) {
            return false;
        }
        logging::LogFrame frame{};
        frame.timestamp_ns = spec.timestamp_ns;
        const std::size_t app_len =
            spec.app.size() < sizeof(frame.app_id) ? spec.app.size() : sizeof(frame.app_id);
        std::memcpy(frame.app_id, spec.app.data(), app_len);
        frame.thread_id = spec.thread_id;
        frame.pid = spec.pid != 0U ? spec.pid : static_cast<std::uint32_t>(::getpid());
        frame.log_level = spec.level;
        const std::size_t n = spec.message.size() < sizeof(frame.payload) ? spec.message.size()
                                                                          : sizeof(frame.payload);
        std::memcpy(frame.payload, spec.message.data(), n);
        frame.payload_size = static_cast<std::uint16_t>(n);
        frame.version = spec.version;

        com::TransportHeader header{};
        std::memcpy(header.app_id, "TEST", 4);
        header.pid = static_cast<std::uint32_t>(::getpid());
        header.sequence = 1U;
        if (!publisher_->send_copy(frame, header)) {
            return false;
        }
        if (notifier_) {
            static_cast<void>(notifier_->notify());
        }
        return true;
    }

private:
    std::optional<com::Node> node_{};
    std::optional<com::EventNotifier> notifier_{};
    std::optional<com::Publisher<logging::LogFrame, com::TransportHeader>> publisher_{};
};

// Publish repeatedly on one live publisher until the readiness predicate holds
// or the bounded timeout expires (connection discovery can lag the first send).
template <class Predicate>
inline bool publish_until(LogPublisher& publisher, const std::vector<FrameSpec>& specs,
                          Predicate&& ready,
                          std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (true) {
        for (const FrameSpec& spec : specs) {
            if (!publisher.send(spec)) {
                return false;
            }
        }
        if (ready()) {
            return true;
        }
        if (Clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
}

inline bool publish_after_ready(LogPublisher& publisher, const FrameSpec& probe,
                                const std::vector<FrameSpec>& batch, auto&& ready,
                                std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (true) {
        if (!publisher.send(probe)) {
            return false;
        }
        if (ready()) {
            break;
        }
        if (Clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
    for (const FrameSpec& spec : batch) {
        if (!publisher.send(spec)) {
            return false;
        }
    }
    return true;
}

// Wait until the daemon has created its startup hour directory, which proves
// its subscriber exists before the test creates a publisher.
inline bool wait_for_log_subdir(const std::string& log_dir,
                                std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (Clock::now() < deadline) {
        std::error_code ec;
        for (auto it = std::filesystem::directory_iterator(log_dir, ec);
             !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
            if (it->is_directory()) {
                return true;
            }
        }
        std::this_thread::sleep_for(kPollInterval);
    }
    return false;
}

// Wake the daemon through its event listener without publishing a frame. Used
// by the shutdown-flush test so the loop can observe the stop flag without
// waiting for a long batch-flush timer.
inline bool notify_event(const std::string& service) {
    auto node = com::Node::create();
    if (!node) {
        return false;
    }
    const auto name = com::ServiceName::create((service + "Event").c_str());
    if (!name) {
        return false;
    }
    auto notifier = com::EventNotifier::create(*node, *name);
    if (!notifier) {
        return false;
    }
    return notifier->notify().has_value();
}

// Wait until `path` exists and contains `needle`.
inline bool wait_for_file_text(const std::string& path, std::string_view needle,
                               std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (true) {
        if (file_contains_now(path, needle)) {
            return true;
        }
        if (Clock::now() >= deadline) {
            return false;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
}

// UTC hour directory label, e.g. "2026-11-21T14".
inline std::string hour_label_of(std::int64_t utc_ns) {
    const chrono::CivilTime civil = chrono::civil_from_utc_ns(utc_ns);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04lld-%02d-%02dT%02d", static_cast<long long>(civil.year),
                  static_cast<int>(civil.month), static_cast<int>(civil.day),
                  static_cast<int>(civil.hour));
    return buf;
}

// Parse "nexigen.<n>.jsonl" in a test helper.
inline bool parse_test_archive_index(std::string_view name, std::uint64_t& index) {
    constexpr std::string_view prefix = "nexigen.";
    constexpr std::string_view suffix = ".jsonl";
    if (name.size() <= prefix.size() + suffix.size() || name.substr(0, prefix.size()) != prefix ||
        name.substr(name.size() - suffix.size()) != suffix) {
        return false;
    }
    const std::string_view digits =
        name.substr(prefix.size(), name.size() - prefix.size() - suffix.size());
    if (digits.empty()) {
        return false;
    }
    std::uint64_t value = 0;
    for (const char c : digits) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<std::uint64_t>(c - '0');
    }
    index = value;
    return true;
}

// Read the first JSON line from the first non-empty file under `log_dir`.
inline std::string first_daemon_line_now(const std::string& log_dir) {
    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(log_dir, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file() || it->file_size() == 0U) {
            continue;
        }
        const std::string content = read_text_file(it->path().string());
        if (!content.empty()) {
            return content.substr(0, content.find('\n'));
        }
    }
    return {};
}

inline std::string first_daemon_line(const std::string& log_dir,
                                     std::chrono::milliseconds timeout = kReadinessTimeout) {
    const auto deadline = Clock::now() + timeout;
    while (true) {
        std::string line = first_daemon_line_now(log_dir);
        if (!line.empty()) {
            return line;
        }
        if (Clock::now() >= deadline) {
            return {};
        }
        std::this_thread::sleep_for(kPollInterval);
    }
}

void test_config_compatibility();
void test_config_thread_fields();
void test_config_strict_parsing();
void test_e2e();
void test_real_daemon_e2e();
void test_real_daemon_main_thread_publisher();
void test_real_daemon_rejects_unknown_version();
void test_real_daemon_incompatible_shape();
void test_real_daemon_rejects_bad_config();
void test_real_daemon_escapes_payload();
void test_real_daemon_hour_rotation();
void test_real_daemon_size_rotation();
void test_real_daemon_archive_name_edges();
void test_real_daemon_rotation_failure();
void test_real_daemon_rotation_rename_failure();
void test_real_daemon_storage_level_filter();
void test_real_daemon_storage_diagnostic();
void test_real_daemon_rejects_non_object_config();
void test_real_daemon_flushes_on_shutdown();
void test_real_daemon_reports_write_failure();
void test_real_daemon_published_timebase();
void test_real_daemon_idle_zero_cpu();
void test_real_daemon_notification_activation();
void test_real_daemon_late_subscriber_depth();
void test_real_daemon_canonical_json_and_directory();
void test_real_daemon_legacy_affinity_pin();
void test_real_daemon_explicit_main_thread_spec();
void test_real_daemon_required_spec_failure();
