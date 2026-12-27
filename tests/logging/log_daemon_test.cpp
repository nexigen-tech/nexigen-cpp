// Тесты nexigen-logd (change add-log-daemon). Сборка только при NEXIGEN_ENABLE_COM=ON.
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
#include <nexigen/chrono/utc_offset.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/log_service_capacity.hpp>
#include <nexigen/logging/log_service_options.hpp>

#include <type_traits>
#include <nexigen/logging/log_frame.hpp>

#include "log_shape_test_support.hpp"
#include "logging_test_paths.hpp"

namespace com = nexigen::com;
namespace logging = nexigen::logging;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kReadinessTimeout = std::chrono::milliseconds{10000};
constexpr auto kPollInterval = std::chrono::milliseconds{5};

int g_checks = 0;
int g_failures = 0;
const char* g_daemon_bin = nullptr;
#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)
void run_suite(const char* name, void (*body)()) {
    int cb = g_checks, fb = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - cb, g_failures - fb);
}
template <class L> void wait_writer(L& l) {
    for (int i = 0; i < 5000 && !l.writer_started(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void test_config_compatibility() {
    static_assert(std::is_aggregate_v<logging::LogDaemonDraft>);
    // Canonical positional initialization has no legacy affinity member.
    [[maybe_unused]] logging::LogDaemonDraft positional{std::string{"svc"},
                                                        std::string{"/tmp"},
                                                        std::uint64_t{20},
                                                        std::uint32_t{5},
                                                        core::LogLevel::Warning,
                                                        std::uint32_t{500},
                                                        nexigen::runtime::ThreadSpec{}};
}

void test_config_thread_fields() {
    logging::LogDaemonDraft config{};
    NX_CHECK(config.main_thread.set_name("logd-main").has_value());
    config.main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));

    const nlohmann::json json = config;
    NX_CHECK(!json.contains("bg_cpu_affinity"));
    logging::LogDaemonDraft parsed{};
    logging::from_json(json, parsed);
    NX_CHECK(parsed.main_thread == config.main_thread);
    NX_CHECK(parsed.to_string().find("main_thread") != std::string::npos);

    logging::LogDaemonDraft legacy_affinity{};
    logging::from_json(nlohmann::json{{"bg_cpu_affinity", nlohmann::json::array({1U})},
                                      {"main_thread", {{"name", "legacy-main"}}}},
                       legacy_affinity);
    NX_CHECK(legacy_affinity.main_thread.name() == "legacy-main");
    NX_CHECK(legacy_affinity.main_thread.cpus() ==
             nexigen::runtime::CpuSet::from_core_mask(1ULL << 1U));
    logging::LogDaemonDraft legacy{};
    logging::from_json(nlohmann::json{{"service_name", "Nexigen/Test/Legacy"}}, legacy);
    NX_CHECK(!legacy.main_thread.has_requests());
}

void test_config_strict_parsing() {
    logging::LogDaemonDraft cfg{};
    cfg.service_name = "Nexigen/Test/Strict";
    cfg.log_directory = "/tmp/strict-logs";
    cfg.max_file_size_mb = 42ULL;
    cfg.max_archive_files = 7U;
    cfg.min_log_level_storage = core::LogLevel::Error;
    NX_CHECK(cfg.main_thread.set_name("strict-main").has_value());
    cfg.main_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
    cfg.batch_flush_interval_ms = 250U;

    const auto reject_case = [&cfg](const char* label, const nlohmann::json& document,
                                    const char* field) {
        nlohmann::json before = cfg;
        core::SettingsDiagnostic why{};
        const core::Status status = logging::parse_log_daemon_config(document, cfg, &why);
        nlohmann::json after = cfg;
        if (status.has_value()) {
            std::printf("strict config: %s accepted\n", label);
        }
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        NX_CHECK(why.source == core::SettingsSource::Local);
        NX_CHECK(why.field == field);
        NX_CHECK(!why.message.empty());
        NX_CHECK(before == after);
    };

    reject_case("service_name type", nlohmann::json{{"service_name", 7}}, "service_name");
    reject_case("log_directory type", nlohmann::json{{"log_directory", true}}, "log_directory");
    reject_case("max_file_size_mb range", nlohmann::json{{"max_file_size_mb", -1}},
                "max_file_size_mb");
    reject_case("max_archive_files range", nlohmann::json{{"max_archive_files", 4'294'967'296ULL}},
                "max_archive_files");
    reject_case("storage level", nlohmann::json{{"min_log_level_storage", "chatty"}},
                "min_log_level_storage");
    reject_case("cpu array", nlohmann::json{{"bg_cpu_affinity", nlohmann::json::array({0, 0})}},
                "bg_cpu_affinity");
    reject_case("main thread", nlohmann::json{{"main_thread", {{"cpus", "bad"}}}}, "main_thread");
    reject_case("flush interval range",
                nlohmann::json{{"batch_flush_interval_ms", 4'294'967'296ULL}},
                "batch_flush_interval_ms");

    // A non-object document is ignored and leaves the target untouched.
    {
        nlohmann::json before = cfg;
        core::SettingsDiagnostic why{};
        const core::Status status =
            logging::parse_log_daemon_config(nlohmann::json::array(), cfg, &why);
        NX_CHECK(status.has_value());
        NX_CHECK(why.field.empty());
        NX_CHECK(nlohmann::json(cfg) == before);
    }

    // Unknown keys are ignored; a valid document round-trips completely through
    // both the status-returning parser and the public ADL reader.
    {
        nlohmann::json document = cfg;
        document["unknown_key"] = nlohmann::json{{"nested", true}};
        logging::LogDaemonDraft parsed{};
        core::SettingsDiagnostic why{};
        NX_CHECK(logging::parse_log_daemon_config(document, parsed, &why).has_value());
        NX_CHECK(why.field.empty());
        NX_CHECK(nlohmann::json(parsed) == cfg);

        logging::LogDaemonDraft json_parsed{};
        logging::from_json(document, json_parsed);
        NX_CHECK(nlohmann::json(json_parsed) == cfg);
    }
}

void test_e2e() {
    logging::Iceoryx2Logger<> logger;
    logging::Iceoryx2LogDraft cfg;
    cfg.service_name = "Nexigen/Test/LogdE2E";
    cfg.app_id = nexigen::core::AppId::from_literal("E2E");
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer(logger);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto svc = com::ServiceName::create("Nexigen/Test/LogdE2E");
    NX_CHECK(svc.has_value());
    auto sub = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *svc, logging::log_service_options());
    NX_CHECK(sub.has_value());
    if (!sub.has_value()) return;

    const auto shape = logging::test_support::query_service_shape("Nexigen/Test/LogdE2E", *node);
    NX_CHECK(shape.has_value());
    if (shape.has_value()) {
        NX_CHECK(shape->buffer_depth == logging::kLogServiceBufferDepth);
        NX_CHECK(shape->max_publishers == logging::kLogServiceMaxPublishers);
        NX_CHECK(shape->safe_overflow == logging::kLogServiceSafeOverflow);
    }
    const auto evn = com::ServiceName::create("Nexigen/Test/LogdE2EEvent");
    NX_CHECK(evn.has_value());
    auto listener = com::EventListener::create(*node, *evn);
    NX_CHECK(listener.has_value());

    std::atomic<bool> stop{false};
    std::atomic<std::size_t> frame_count{0};
    std::vector<logging::LogFrame> frames;
    std::jthread drain([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            auto got = sub->receive();
            if (got && got->has_value()) {
                frames.push_back((*got)->payload());
                frame_count.fetch_add(1U, std::memory_order_release);
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
        }
        for (;;) {
            auto got = sub->receive();
            if (!got || !got->has_value()) break;
            frames.push_back((*got)->payload());
            frame_count.fetch_add(1U, std::memory_order_release);
        }
    });

    // Let the subscriber connect to the logger's service before publishing.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    logger.info("hello daemon");
    logger.warning("calibration lost");
    logger.error("fatal error {}", 42);
    NX_CHECK(logger.flush().has_value());
    const auto frame_deadline = Clock::now() + std::chrono::seconds(5);
    while (frame_count.load(std::memory_order_acquire) < 3U && Clock::now() < frame_deadline) {
        std::this_thread::sleep_for(kPollInterval);
    }
    stop.store(true, std::memory_order_relaxed);
    drain.join();

    NX_CHECK(frames.size() == 3);
    NX_CHECK(frames[0].payload_text() == "hello daemon");
    NX_CHECK(frames[1].payload_text() == "calibration lost");
    NX_CHECK(frames[2].payload_text() == "fatal error 42");
    NX_CHECK(frames[0].pid != 0U);
}

// Helpers shared by the real-daemon e2e tests: a per-PID unique service, the
// daemon config, a forked daemon child, a log-directory poll, and cleanup.

std::string make_unique_service(const char* prefix) {
    return std::string(prefix) + std::to_string(::getpid());
}

void write_logd_config(const std::string& cfg_path, const std::string& service,
                       const std::string& log_dir, unsigned flush_ms = 50U,
                       std::uint64_t max_file_size_mb = 20U, std::uint32_t max_archive_files = 5U,
                       std::string_view min_level = "verbose") {
    std::ofstream cfg_file(cfg_path, std::ios::out | std::ios::trunc);
    cfg_file << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
             << "\",\"min_log_level_storage\":\"" << min_level
             << "\",\"batch_flush_interval_ms\":" << flush_ms
             << ",\"max_file_size_mb\":" << max_file_size_mb
             << ",\"max_archive_files\":" << max_archive_files << "}";
}

void prepare_root(const std::string& root, const std::string& log_dir) {
    reset_path(root);
    std::error_code ec;
    std::filesystem::create_directories(log_dir, ec);
}

pid_t spawn_logd(const char* bin, const std::string& cfg_path, const std::string& out_path) {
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

std::string read_text_file(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool wait_for_exit(pid_t pid, int& status, std::chrono::milliseconds timeout = kReadinessTimeout) {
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

bool logdir_contains_now(const std::string& log_dir, std::string_view needle) {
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

bool logdir_contains(const std::string& log_dir, std::string_view needle,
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

bool file_contains_now(const std::string& path, std::string_view needle) {
    if (!std::filesystem::exists(path)) {
        return false;
    }
    return read_text_file(path).find(needle) != std::string::npos;
}

void stop_logd(pid_t pid) {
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

void cleanup_root(const std::string& root) {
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
        frame.pid = static_cast<std::uint32_t>(::getpid());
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
bool publish_until(LogPublisher& publisher, const std::vector<FrameSpec>& specs, Predicate&& ready,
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

bool publish_after_ready(LogPublisher& publisher, const FrameSpec& probe,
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
bool wait_for_log_subdir(const std::string& log_dir,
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
bool notify_event(const std::string& service) {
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
bool wait_for_file_text(const std::string& path, std::string_view needle,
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
std::string hour_label_of(std::int64_t utc_ns) {
    const chrono::CivilTime civil = chrono::civil_from_utc_ns(utc_ns);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04lld-%02d-%02dT%02d", static_cast<long long>(civil.year),
                  static_cast<int>(civil.month), static_cast<int>(civil.day),
                  static_cast<int>(civil.hour));
    return buf;
}

// Parse "nexigen.<n>.jsonl" in a test helper.
bool parse_test_archive_index(std::string_view name, std::uint64_t& index) {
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
std::string first_daemon_line_now(const std::string& log_dir) {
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

std::string first_daemon_line(const std::string& log_dir,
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

// Real-daemon end-to-end: spawn `nexigen-logd` and assert it writes a record
// published by an Iceoryx2Logger. `g_daemon_bin` is the executable path supplied
// by CTest; when empty the suite is skipped.
void test_real_daemon_e2e() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdE2E");
    const std::string root = "/tmp/opencode/logd_e2e_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    // The daemon starts first and must publish the shared service shape.
    {
        auto shape_node = com::Node::create();
        NX_CHECK(shape_node.has_value());
        if (shape_node.has_value()) {
            std::optional<logging::test_support::ServiceShape> shape;
            const auto shape_deadline = Clock::now() + std::chrono::seconds(5);
            while (!shape.has_value() && Clock::now() < shape_deadline) {
                shape = logging::test_support::query_service_shape(service, *shape_node);
                if (!shape.has_value()) {
                    std::this_thread::sleep_for(kPollInterval);
                }
            }
            NX_CHECK(shape.has_value());
            if (shape.has_value()) {
                NX_CHECK(shape->buffer_depth == logging::kLogServiceBufferDepth);
                NX_CHECK(shape->max_publishers == logging::kLogServiceMaxPublishers);
                NX_CHECK(shape->max_nodes == logging::kLogServiceMaxNodes);
                NX_CHECK(shape->safe_overflow == logging::kLogServiceSafeOverflow);
            }
        }
    }

    bool published = false;
    bool observed = false;
    {
        logging::Iceoryx2Logger<> logger;
        logging::Iceoryx2LogDraft cfg;
        cfg.service_name = service;
        cfg.app_id = nexigen::core::AppId::from_literal("TEST");
        if (logger.initialize(cfg).has_value()) {
            wait_writer(logger);
            const auto publish_deadline = Clock::now() + std::chrono::seconds(5);
            while (!observed && Clock::now() < publish_deadline) {
                logger.info("hello e2e daemon");
                static_cast<void>(logger.flush());
                published = true;
                observed =
                    logdir_contains(log_dir, "hello e2e daemon", std::chrono::milliseconds{20});
            }
        }
    }

    NX_CHECK(published);
    NX_CHECK(observed);

    stop_logd(pid);
    cleanup_root(root);
}

// Main-thread publisher variant, used to bisect the worker-thread hypothesis.
void test_real_daemon_main_thread_publisher() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdMainThread");
    const std::string root = "/tmp/opencode/logd_mt_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{"hello main thread"}},
                           [&] { return logdir_contains_now(log_dir, "hello main thread"); }));

    // A rendered message longer than the 211-byte frame payload is clipped.
    const std::string long_message = std::string(250U, 'x') + "TAIL";
    NX_CHECK(publish_until(publisher, {FrameSpec{long_message}},
                           [&] { return logdir_contains_now(log_dir, std::string(211U, 'x')); }));
    NX_CHECK(logdir_contains(log_dir, std::string(211U, 'x')));
    NX_CHECK(!logdir_contains(log_dir, std::string(212U, 'x'), std::chrono::milliseconds{100}));
    NX_CHECK(!logdir_contains(log_dir, "TAIL", std::chrono::milliseconds{100}));

    stop_logd(pid);
    cleanup_root(root);
}

// Unknown LogFrame versions must be dropped, not interpreted with shifted offsets.
void test_real_daemon_rejects_unknown_version() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdBadVersion");
    const std::string root = "/tmp/opencode/logd_badver_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    FrameSpec bad{"bad version must not appear"};
    bad.version = 1U;
    NX_CHECK(publish_until(publisher, {bad, FrameSpec{"valid after bad version"}}, [&] {
        return logdir_contains_now(log_dir, "valid after bad version");
    }));
    NX_CHECK(logdir_contains(log_dir, "valid after bad version"));
    NX_CHECK(
        !logdir_contains(log_dir, "bad version must not appear", std::chrono::milliseconds{100}));

    stop_logd(pid);
    cleanup_root(root);
}

// A live service created with the old 2-sample shape must make the daemon
// name both shapes instead of failing with a generic subscriber error.
void test_real_daemon_incompatible_shape() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdOldShape");
    const std::string root = "/tmp/opencode/logd_oldshape_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        cleanup_root(root);
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        cleanup_root(root);
        return;
    }
    com::PublishSubscribeOptions old{};
    old.max_subscribers = 8U;
    old.max_publishers = 2U;
    old.max_nodes = 20U;
    old.subscriber_max_buffer_size = 2U;
    old.history_size = 0U;
    old.enable_safe_overflow = false;
    auto publisher =
        com::Publisher<logging::LogFrame, com::TransportHeader>::create(*node, *name, old);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        cleanup_root(root);
        return;
    }

    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }

    const bool saw_existing = wait_for_file_text(root + "/out", "buffer_depth=2");
    const bool saw_required = wait_for_file_text(root + "/out", "buffer_depth=16384");
    NX_CHECK(saw_existing);
    NX_CHECK(saw_required);
    stop_logd(pid);
    cleanup_root(root);
}

/// Spawn `nexigen-logd` with `config` and assert the startup-rejection contract:
/// exit status 1, `expected_text` on stderr, and `absent_path` never created.
void expect_logd_config_rejected(const std::string& root, const std::string& config,
                                 std::string_view expected_text, const std::string& absent_path) {
    reset_path(root);
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    {
        std::ofstream cfg_file(root + "/config.json", std::ios::out | std::ios::trunc);
        cfg_file << config;
    }
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    int status = 0;
    const bool exited = wait_for_exit(pid, status);
    NX_CHECK(exited);
    if (!exited) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, &status, 0);
    }
    NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 1);
    const std::string out = read_text_file(root + "/out");
    NX_CHECK(out.find(expected_text) != std::string::npos);
    NX_CHECK(!std::filesystem::exists(absent_path));
    cleanup_root(root);
}

// A malformed daemon config must fail startup with a field diagnostic and exit
// before the log directory (and therefore the subscriber/sink path) is touched.
void test_real_daemon_rejects_bad_config() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }

    // Known field with a wrong type: the diagnostic names the field.
    {
        const std::string service = make_unique_service("Nexigen/Test/LogdBadConfig");
        const std::string root = "/tmp/opencode/logd_badcfg_" + std::to_string(::getpid());
        const std::string log_dir = root + "/logs";
        reset_path(root);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        {
            std::ofstream cfg_file(root + "/config.json", std::ios::out | std::ios::trunc);
            cfg_file << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
                     << "\",\"max_file_size_mb\":\"lots\"}";
        }
        const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
        NX_CHECK(pid >= 0);
        if (pid >= 0) {
            int status = 0;
            const bool exited = wait_for_exit(pid, status);
            NX_CHECK(exited);
            if (!exited) {
                ::kill(pid, SIGKILL);
                ::waitpid(pid, &status, 0);
            }
            NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 1);
            const std::string out = read_text_file(root + "/out");
            NX_CHECK(out.find("max_file_size_mb") != std::string::npos);
            NX_CHECK(out.find("expected an unsigned integer") != std::string::npos);
            NX_CHECK(!std::filesystem::exists(log_dir));
        }
        cleanup_root(root);
    }

    // Syntactically invalid JSON keeps a separate, path-named diagnostic.
    {
        const std::string root = "/tmp/opencode/logd_badjson_" + std::to_string(::getpid());
        reset_path(root);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        {
            std::ofstream cfg_file(root + "/config.json", std::ios::out | std::ios::trunc);
            cfg_file << "{not-json";
        }
        const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
        NX_CHECK(pid >= 0);
        if (pid >= 0) {
            int status = 0;
            const bool exited = wait_for_exit(pid, status);
            NX_CHECK(exited);
            if (!exited) {
                ::kill(pid, SIGKILL);
                ::waitpid(pid, &status, 0);
            }
            NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 1);
            const std::string out = read_text_file(root + "/out");
            NX_CHECK(out.find("malformed JSON at ") != std::string::npos);
            NX_CHECK(out.find(root + "/config.json") != std::string::npos);
        }
        cleanup_root(root);
    }

    // Semantic rejection: an empty service name must fail before the sink path.
    {
        const std::string root = "/tmp/opencode/logd_empty_service_" + std::to_string(::getpid());
        const std::string log_dir = root + "/logs";
        expect_logd_config_rejected(root,
                                    "{\"service_name\":\"\",\"log_directory\":\"" + log_dir +
                                        "\",\"batch_flush_interval_ms\":50}",
                                    "invalid config", log_dir);
    }

    // Semantic rejection: a relative log directory must fail before the sink path.
    {
        const std::string root = "/tmp/opencode/logd_relative_dir_" + std::to_string(::getpid());
        const std::string relative_dir = "relative-logs-" + std::to_string(::getpid());
        reset_path(relative_dir);
        expect_logd_config_rejected(
            root,
            "{\"service_name\":\"Nexigen/Test/LogdRelative\",\"log_directory\":\"" + relative_dir +
                "\"}",
            "invalid config", relative_dir);
        reset_path(relative_dir);
    }
}

// A hostile payload must still produce one valid JSON line, with quotes,
// backslashes, control bytes and UTF-8 escaped by the shared writer.
void test_real_daemon_escapes_payload() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdEscape");
    const std::string root = "/tmp/opencode/logd_escape_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    std::string message = "q\"bs\\ tab\t nl\n ct";
    message.push_back('\x01');
    message += " кириллица";
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{message, 123U}},
                           [&] { return !first_daemon_line_now(log_dir).empty(); }));
    const std::string line = first_daemon_line(log_dir);
    NX_CHECK(!line.empty());
    const nlohmann::json parsed = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(!parsed.is_discarded());
    if (!parsed.is_discarded()) {
        NX_CHECK(parsed.is_object());
        NX_CHECK(parsed["message"].is_string());
        if (parsed["message"].is_string()) {
            NX_CHECK(parsed["message"].get<std::string>() == message);
        }
        NX_CHECK(parsed["app"].is_string() && parsed["app"].get<std::string>() == "TEST");
        NX_CHECK(parsed["level"].is_string() && parsed["level"].get<std::string>() == "info");
        NX_CHECK(parsed["thread_id"].is_number_unsigned());
        NX_CHECK(parsed["thread_id"].get<std::uint32_t>() == 7U);
        NX_CHECK(parsed["pid"].is_number_unsigned());
        NX_CHECK(parsed["pid"].get<std::uint32_t>() == static_cast<std::uint32_t>(::getpid()));
        NX_CHECK(parsed["mono_ns"].is_number_unsigned());
        NX_CHECK(parsed["mono_ns"].get<std::uint64_t>() == 123U);
        NX_CHECK(parsed["boot"].is_string());
        NX_CHECK(parsed.contains("timestamp"));
    }

    stop_logd(pid);
    cleanup_root(root);
}

// A frame keeps its own UTC hour: a delayed previous-hour frame lands in the
// previous hour's file, and a buffered line is flushed to the file it belongs to
// before the descriptor switches.
void test_real_daemon_hour_rotation() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    std::int64_t offset_ns = 0;
    NX_CHECK(chrono::sample_utc_offset(offset_ns));
    const std::string service = make_unique_service("Nexigen/Test/LogdHour");
    const std::string root = "/tmp/opencode/logd_hour_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 2000U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    constexpr std::int64_t hour_ns = 3600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t now_utc = chrono::utc_from_mono_ns(now->nanoseconds(), offset_ns);
    const std::int64_t hour_a_start = ((now_utc - 3LL * hour_ns) / hour_ns) * hour_ns;
    const std::int64_t utc_a = hour_a_start + 600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t utc_b = utc_a + hour_ns;
    const auto to_mono = [offset_ns](std::int64_t utc_ns) {
        return static_cast<std::uint64_t>(utc_ns - offset_ns);
    };
    const std::string file_a = log_dir + "/" + hour_label_of(utc_a) + "/nexigen.jsonl";
    const std::string file_b = log_dir + "/" + hour_label_of(utc_b) + "/nexigen.jsonl";

    // Publish the newer hour first, then the delayed previous-hour frame, so a
    // switch back to an earlier hour must also keep the files separate.
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(
        publisher,
        {FrameSpec{"hour-b-line", to_mono(utc_b)}, FrameSpec{"hour-a-line", to_mono(utc_a)}}, [&] {
            return file_contains_now(file_a, "hour-a-line") &&
                   file_contains_now(file_b, "hour-b-line");
        }));
    const bool saw_a = wait_for_file_text(file_a, "hour-a-line");
    const bool saw_b = wait_for_file_text(file_b, "hour-b-line");
    NX_CHECK(saw_a);
    NX_CHECK(saw_b);
    NX_CHECK(read_text_file(file_a).find("hour-b-line") == std::string::npos);
    NX_CHECK(read_text_file(file_b).find("hour-a-line") == std::string::npos);

    stop_logd(pid);
    cleanup_root(root);
}

// Crossing max_file_size_mb must produce numbered archives and
// max_archive_files must delete the oldest of them.
void test_real_daemon_size_rotation() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    std::int64_t offset_ns = 0;
    NX_CHECK(chrono::sample_utc_offset(offset_ns));
    const std::string service = make_unique_service("Nexigen/Test/LogdSize");
    const std::string root = "/tmp/opencode/logd_size_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 50U, 1U, 2U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    constexpr std::int64_t hour_ns = 3600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t now_utc = chrono::utc_from_mono_ns(now->nanoseconds(), offset_ns);
    const std::int64_t hour_start = ((now_utc - 3LL * hour_ns) / hour_ns) * hour_ns;
    const std::int64_t utc_frame = hour_start + 600LL * 1000LL * 1000LL * 1000LL;
    const std::uint64_t mono_frame = static_cast<std::uint64_t>(utc_frame - offset_ns);
    const std::string hour_dir = log_dir + "/" + hour_label_of(utc_frame);
    const std::string active = hour_dir + "/nexigen.jsonl";
    const std::string payload(211U, 'x');

    std::vector<FrameSpec> frames(12000U, FrameSpec{payload, mono_frame});
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    const FrameSpec probe{payload, mono_frame};
    NX_CHECK(publish_after_ready(publisher, probe, frames,
                                 [&] { return file_contains_now(active, payload); }));

    std::vector<std::uint64_t> archives;
    const auto archive_deadline = Clock::now() + kReadinessTimeout;
    while (Clock::now() < archive_deadline) {
        archives.clear();
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(hour_dir, ec)) {
            if (ec) {
                break;
            }
            std::uint64_t index = 0;
            if (parse_test_archive_index(entry.path().filename().string(), index)) {
                archives.push_back(index);
            }
        }
        if (std::filesystem::exists(active) && archives.size() == 2U &&
            *std::min_element(archives.begin(), archives.end()) > 1U)
            break;
        std::this_thread::sleep_for(kPollInterval);
    }
    std::sort(archives.begin(), archives.end());
    NX_CHECK(std::filesystem::exists(active));
    NX_CHECK(archives.size() == 2U);
    if (!archives.empty()) {
        // At least one older archive was deleted, so the oldest survivor is > 1.
        NX_CHECK(archives.front() > 1U);
    }

    stop_logd(pid);
    cleanup_root(root);
}

// Malformed archive names in the period directory must not break rotation:
// only `nexigen.<digits>.jsonl` participates in the index/retention scan.
void test_real_daemon_archive_name_edges() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    std::int64_t offset_ns = 0;
    NX_CHECK(chrono::sample_utc_offset(offset_ns));
    const std::string service = make_unique_service("Nexigen/Test/LogdNames");
    const std::string root = "/tmp/opencode/logd_names_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 50U, 1U, 2U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    constexpr std::int64_t hour_ns = 3600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t now_utc = chrono::utc_from_mono_ns(now->nanoseconds(), offset_ns);
    const std::int64_t hour_start = ((now_utc - 3LL * hour_ns) / hour_ns) * hour_ns;
    const std::int64_t utc_frame = hour_start + 600LL * 1000LL * 1000LL * 1000LL;
    const std::uint64_t mono_frame = static_cast<std::uint64_t>(utc_frame - offset_ns);
    const std::string hour_dir = log_dir + "/" + hour_label_of(utc_frame);
    std::error_code error;
    std::filesystem::create_directories(hour_dir, error);

    const std::vector<std::string> malformed{
        "nexigen.bad.jsonl", "nexigen..jsonl",  "nexigen.7x.jsonl", "other.log",
        "nexigen.2.txt",     "nexigen.0.jsonl", "nexigen.1.jsonx"};
    for (const std::string& name : malformed) {
        std::ofstream file(hour_dir + "/" + name, std::ios::binary | std::ios::trunc);
        file << "seed";
    }
    // A pre-existing numbered archive makes the next index skip it.
    {
        std::ofstream existing(hour_dir + "/nexigen.6.jsonl", std::ios::binary | std::ios::trunc);
        existing << "seed";
    }

    const std::string payload(211U, 'n');
    std::vector<FrameSpec> frames(4000U, FrameSpec{payload, mono_frame});
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    const std::string active = hour_dir + "/nexigen.jsonl";
    const FrameSpec probe{payload, mono_frame};
    NX_CHECK(publish_after_ready(publisher, probe, frames,
                                 [&] { return file_contains_now(active, payload); }));

    std::vector<std::uint64_t> archives;
    const auto archive_deadline = Clock::now() + kReadinessTimeout;
    while (Clock::now() < archive_deadline) {
        archives.clear();
        for (const auto& entry : std::filesystem::directory_iterator(hour_dir, error)) {
            std::uint64_t index = 0;
            if (parse_test_archive_index(entry.path().filename().string(), index)) {
                archives.push_back(index);
            }
        }
        if (archives.size() >= 2U) {
            break;
        }
        std::this_thread::sleep_for(kPollInterval);
    }
    NX_CHECK(archives.size() >= 2U);
    for (const std::string& name : malformed) {
        if (name == "nexigen.0.jsonl") {
            continue; // a valid archive may be rotated or pruned
        }
        NX_CHECK(std::filesystem::exists(hour_dir + "/" + name));
    }
    NX_CHECK(kill(pid, 0) == 0);

    stop_logd(pid);
    cleanup_root(root);
}

// A read-only period directory makes size rotation fail; the daemon must
// report the storage failure and keep running instead of losing the stream.
void test_real_daemon_rotation_failure() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    std::int64_t offset_ns = 0;
    NX_CHECK(chrono::sample_utc_offset(offset_ns));
    const std::string service = make_unique_service("Nexigen/Test/LogdRotateFail");
    const std::string root = "/tmp/opencode/logd_rotfail_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 50U, 1U, 5U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    constexpr std::int64_t hour_ns = 3600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t now_utc = chrono::utc_from_mono_ns(now->nanoseconds(), offset_ns);
    const std::int64_t hour_start = ((now_utc - 3LL * hour_ns) / hour_ns) * hour_ns;
    const std::int64_t utc_frame = hour_start + 600LL * 1000LL * 1000LL * 1000LL;
    const std::uint64_t mono_frame = static_cast<std::uint64_t>(utc_frame - offset_ns);
    const std::string hour_dir = log_dir + "/" + hour_label_of(utc_frame);
    std::error_code error;
    std::filesystem::create_directories(hour_dir, error);
    std::filesystem::permissions(
        hour_dir, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace, error);

    const std::string payload(211U, 'r');
    std::vector<FrameSpec> frames(4000U, FrameSpec{payload, mono_frame});
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    const FrameSpec probe{payload, mono_frame};
    NX_CHECK(publish_after_ready(publisher, probe, frames, [&] {
        return file_contains_now(root + "/out", "nexigen-logd: storage:");
    }));
    NX_CHECK(kill(pid, 0) == 0);

    std::filesystem::permissions(hour_dir, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, error);
    stop_logd(pid);
    cleanup_root(root);
}

// After a successful open, a read-only hour directory and active file make
// size rotation fail its rename and reopen. The daemon must report both storage
// failures, drop the in-memory batch for the broken file, and keep running.
void test_real_daemon_rotation_rename_failure() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdRenameFail");
    const std::string root = "/tmp/opencode/logd_renamefail_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 50U, 1U, 0U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::filesystem::path hour_dir{};
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(log_dir, error)) {
        if (entry.is_directory()) {
            hour_dir = entry.path();
            break;
        }
    }
    NX_CHECK(!hour_dir.empty());
    const std::string active = (hour_dir / "nexigen.jsonl").string();
    NX_CHECK(wait_for_file_text(active, ""));
    std::filesystem::permissions(active, std::filesystem::perms::owner_read,
                                 std::filesystem::perm_options::replace, error);
    std::filesystem::permissions(
        hour_dir, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace, error);

    const std::string payload(211U, 'x');
    std::vector<FrameSpec> frames(4000U, FrameSpec{payload, now->nanoseconds()});
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    const FrameSpec probe{payload, now->nanoseconds()};
    NX_CHECK(publish_after_ready(publisher, probe, frames,
                                 [&] { return file_contains_now(active, payload); }));
    NX_CHECK(wait_for_file_text(root + "/out", "storage: rename"));
    NX_CHECK(wait_for_file_text(root + "/out", "storage: open"));
    NX_CHECK(kill(pid, 0) == 0);
    std::filesystem::permissions(hour_dir, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, error);
    std::filesystem::permissions(
        active, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
        std::filesystem::perm_options::replace, error);
    stop_logd(pid);
    cleanup_root(root);
}

// Frames below min_log_level_storage are skipped without being written.
void test_real_daemon_storage_level_filter() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdLevel");
    const std::string root = "/tmp/opencode/logd_level_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 50U, 20U, 5U, "error");
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher,
                           {FrameSpec{"filtered-info-line", 123U, core::LogLevel::Info},
                            FrameSpec{"kept-error-line", 124U, core::LogLevel::Error}},
                           [&] { return logdir_contains_now(log_dir, "kept-error-line"); }));
    NX_CHECK(logdir_contains(log_dir, "kept-error-line"));
    NX_CHECK(!logdir_contains(log_dir, "filtered-info-line", std::chrono::milliseconds{100}));
    stop_logd(pid);
    cleanup_root(root);
}

// An uncreatable output directory must be visible on stderr and must not abort
// the daemon.
void test_real_daemon_storage_diagnostic() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdStorage");
    const std::string root = "/tmp/opencode/logd_storage_" + std::to_string(::getpid());
    reset_path(root);
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    {
        // A regular file where the log directory's parent should be makes
        // mkdir/open fail with ENOTDIR deterministically.
        std::ofstream blocker(root + "/blocker");
        blocker << "not a directory";
    }
    const std::string log_dir = root + "/blocker/logs";
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    const bool saw_diagnostic = wait_for_file_text(root + "/out", "nexigen-logd: storage:");
    NX_CHECK(saw_diagnostic);
    NX_CHECK(::kill(pid, 0) == 0); // still draining, not crashed

    stop_logd(pid);
    cleanup_root(root);
}

// A non-object config root is rejected before any node/subscriber/thread.
void test_real_daemon_rejects_non_object_config() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string root = "/tmp/opencode/logd_nonobject_" + std::to_string(::getpid());
    reset_path(root);
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    {
        std::ofstream cfg_file(root + "/config.json", std::ios::out | std::ios::trunc);
        cfg_file << "[]";
    }
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid >= 0) {
        int status = 0;
        const bool exited = wait_for_exit(pid, status);
        NX_CHECK(exited);
        if (!exited) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, &status, 0);
        }
        NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 1);
        NX_CHECK(read_text_file(root + "/out").find("config root must be a JSON object") !=
                 std::string::npos);
    }
    cleanup_root(root);
}

// A line still buffered when SIGTERM arrives must be flushed by the shutdown
// path, not lost with the buffer. A long flush interval keeps the second batch
// buffered; an event notification wakes the loop so it can observe the stop flag
// without waiting for the 60 s timer.
void test_real_daemon_flushes_on_shutdown() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdShutdown");
    const std::string root = "/tmp/opencode/logd_shutdown_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 60'000U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));

    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    // The first batch proves the daemon is draining and moves its flush clock.
    NX_CHECK(publish_until(publisher, {FrameSpec{"shutdown-first-flushed", 123U}},
                           [&] { return logdir_contains_now(log_dir, "shutdown-first-flushed"); }));

    // The second batch arrives well inside the 60 s window and stays buffered.
    NX_CHECK(publisher.send(FrameSpec{"shutdown-buffered-line", 123U}));
    NX_CHECK(!logdir_contains(log_dir, "shutdown-buffered-line", std::chrono::milliseconds{100}));

    ::kill(pid, SIGTERM);
    int status = 0;
    bool exited = false;
    for (int attempt = 0; attempt < 50 && !exited; ++attempt) {
        static_cast<void>(notify_event(service));
        exited = wait_for_exit(pid, status, std::chrono::milliseconds{100});
    }
    NX_CHECK(exited);
    if (!exited) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, &status, 0);
    }
    NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    NX_CHECK(logdir_contains(log_dir, "shutdown-buffered-line"));

    cleanup_root(root);
}

// A write() failure after a successful open must be visible, counted, must not
// stop the daemon from switching to a healthy file, and must make the graceful
// shutdown exit non-zero (spec logging/log-daemon, "Daemon reports storage
// failures"). One hour file is a symlink to /dev/full: open succeeds and every
// write fails with ENOSPC.
void test_real_daemon_reports_write_failure() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now.has_value()) {
        return;
    }
    std::int64_t offset_ns = 0;
    NX_CHECK(chrono::sample_utc_offset(offset_ns));
    constexpr std::int64_t hour_ns = 3600LL * 1000LL * 1000LL * 1000LL;
    const std::int64_t now_utc = chrono::utc_from_mono_ns(now->nanoseconds(), offset_ns);
    const std::int64_t hour_start = ((now_utc - 3LL * hour_ns) / hour_ns) * hour_ns;
    const std::int64_t failed_utc = hour_start + 600LL * 1000LL * 1000LL * 1000LL;
    const std::uint64_t failed_mono = static_cast<std::uint64_t>(failed_utc - offset_ns);
    const std::uint64_t next_mono = static_cast<std::uint64_t>(failed_utc + hour_ns - offset_ns);

    const std::string service = make_unique_service("Nexigen/Test/LogdWriteFail");
    const std::string root = "/tmp/opencode/logd_writefail_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    const std::string failed_hour_dir = log_dir + "/" + hour_label_of(failed_utc);
    std::error_code ec;
    std::filesystem::create_directories(failed_hour_dir, ec);
    NX_CHECK(!ec);
    std::filesystem::create_symlink("/dev/full", failed_hour_dir + "/nexigen.jsonl", ec);
    NX_CHECK(!ec);

    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{"write-failure-line", failed_mono}}, [&] {
        return file_contains_now(root + "/out", "nexigen-logd: storage: write ");
    }));

    // A later-hour frame switches descriptor to a real directory; it must be
    // written despite the previous write failure.
    NX_CHECK(publish_until(publisher, {FrameSpec{"write-after-failure", next_mono}},
                           [&] { return logdir_contains_now(log_dir, "write-after-failure"); }));
    NX_CHECK(logdir_contains(log_dir, "write-after-failure"));

    ::kill(pid, SIGTERM);
    int status = 0;
    const bool exited = wait_for_exit(pid, status);
    NX_CHECK(exited);
    if (!exited) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, &status, 0);
    }
    // Storage errors were counted, so the graceful stop must not look healthy.
    NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) != 0);
    const std::string out = read_text_file(root + "/out");
    const std::size_t counter_pos = out.find("storage_errors=");
    NX_CHECK(counter_pos != std::string::npos);
    if (counter_pos != std::string::npos) {
        const unsigned long long errors =
            std::strtoull(out.c_str() + counter_pos + std::strlen("storage_errors="), nullptr, 10);
        NX_CHECK(errors > 0ULL);
    }

    cleanup_root(root);
}

// A published time base drives UTC in the JSON line; instants outside its
// validity window emit an explicit null timestamp.
void test_real_daemon_published_timebase() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdTimeBase");
    const std::string root = "/tmp/opencode/logd_timebase_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);

    auto segment = chrono::time_base_access::TimeBaseSegment::create("/nexigen-timebase", 0x7465U);
    NX_CHECK(segment.has_value());
    if (!segment.has_value()) {
        cleanup_root(root);
        return;
    }
    constexpr std::int64_t kUtcBase = 1'700'000'000'000'000'000LL;
    chrono::TimeBaseBlock block{};
    block.status = chrono::TimeBaseStatus::Ready;
    block.boot_token = 0x7465U;
    block.domain_count = 1U;
    block.rows[0].domain_id = chrono::k_realtime_domain_id;
    block.rows[0].domain_class = chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = chrono::LockState::Locked;
    block.rows[0].epoch = 1U;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].scale_rev_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = kUtcBase;
    block.rows[0].canonical_anchor_ns = 2'000;
    block.rows[0].valid_from_canonical = 1'000;
    block.rows[0].valid_to_canonical = 1'000'000;
    block.rows[0].valid_from_native = kUtcBase;
    block.rows[0].valid_to_native = kUtcBase + 1'000'000;
    block.rows[0].flags = chrono::DomainCoefficient::has_reverse_bit;
    chrono::time_base_access::TimeBaseWriter{*segment->block()}.publish(block, 5'000U);

    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(
        publisher, {FrameSpec{"inside-window", 5'000U}, FrameSpec{"outside-window", 2'000'000U}},
        [&] {
            return logdir_contains_now(log_dir, "inside-window") &&
                   logdir_contains_now(log_dir, "outside-window");
        }));
    NX_CHECK(logdir_contains(log_dir, "inside-window"));
    NX_CHECK(logdir_contains(log_dir, "outside-window"));
    bool null_timestamp = false;
    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(log_dir, ec)) {
        if (!entry.is_regular_file() || entry.file_size() == 0U) {
            continue;
        }
        const std::string content = read_text_file(entry.path().string());
        if (content.find("\"timestamp\":null,\"mono_ns\":2000000") != std::string::npos) {
            null_timestamp = true;
        }
    }
    NX_CHECK(null_timestamp);
    stop_logd(pid);
    cleanup_root(root);
}

} // namespace

int main(int argc, char* argv[]) {
    run_suite("config_compat", test_config_compatibility);
    run_suite("config", test_config_thread_fields);
    run_suite("config_strict", test_config_strict_parsing);
    run_suite("e2e", test_e2e);
    g_daemon_bin = argc > 1 ? argv[1] : nullptr;
    run_suite("real_daemon_e2e", test_real_daemon_e2e);
    run_suite("real_daemon_main_thread", test_real_daemon_main_thread_publisher);
    run_suite("real_daemon_bad_version", test_real_daemon_rejects_unknown_version);
    run_suite("real_daemon_old_shape", test_real_daemon_incompatible_shape);
    run_suite("real_daemon_bad_config", test_real_daemon_rejects_bad_config);
    run_suite("real_daemon_escaping", test_real_daemon_escapes_payload);
    run_suite("real_daemon_hour_rotation", test_real_daemon_hour_rotation);
    run_suite("real_daemon_size_rotation", test_real_daemon_size_rotation);
    run_suite("real_daemon_archive_names", test_real_daemon_archive_name_edges);
    run_suite("real_daemon_rotation_failure", test_real_daemon_rotation_failure);
    run_suite("real_daemon_rotation_rename", test_real_daemon_rotation_rename_failure);
    run_suite("real_daemon_storage_level", test_real_daemon_storage_level_filter);
    run_suite("real_daemon_storage", test_real_daemon_storage_diagnostic);
    run_suite("real_daemon_non_object", test_real_daemon_rejects_non_object_config);
    run_suite("real_daemon_shutdown_flush", test_real_daemon_flushes_on_shutdown);
    run_suite("real_daemon_write_failure", test_real_daemon_reports_write_failure);
    run_suite("real_daemon_published_timebase", test_real_daemon_published_timebase);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
