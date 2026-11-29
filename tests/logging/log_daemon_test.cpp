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

#include <nexigen/com/event.hpp>
#include <nexigen/com/node.hpp>
#include <nexigen/com/subscriber.hpp>
#include <nexigen/com/transport_header.hpp>
#include <nexigen/com/waitset.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/iceoryx2_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/log_service_capacity.hpp>
#include <nexigen/logging/log_service_options.hpp>

#include <type_traits>
#include <nexigen/logging/log_frame.hpp>

#include "log_shape_test_support.hpp"

namespace com = nexigen::com;
namespace logging = nexigen::logging;
namespace core = nexigen::core;

namespace {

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
    static_assert(std::is_aggregate_v<logging::LogDaemonConfig>);
    // Legacy positional initialization (pre-main_thread member order) still
    // compiles because main_thread is appended last.
    [[maybe_unused]] logging::LogDaemonConfig positional{
        std::string{"svc"},      std::string{"/tmp"}, std::uint64_t{20}, std::uint32_t{5},
        core::LogLevel::Warning, core::CpuSet{},      std::uint32_t{500}};
}

void test_config_thread_fields() {
    logging::LogDaemonConfig config{};
    NX_CHECK(config.main_thread.set_name("logd-main").has_value());
    config.main_thread.set_cpus(nexigen::core::CpuSet::from_core_mask(1ULL));
    config.bg_cpu_affinity = nexigen::core::CpuSet::from_core_mask(0b10ULL);

    const nlohmann::json json = config;
    logging::LogDaemonConfig parsed{};
    logging::from_json(json, parsed);
    NX_CHECK(parsed.main_thread == config.main_thread);
    NX_CHECK(parsed.bg_cpu_affinity == config.bg_cpu_affinity);
    NX_CHECK(parsed.to_string().find("main_thread") != std::string::npos);

    // Effective spec: explicit main wins; empty main inherits legacy bg.
    NX_CHECK(logging::effective_main_thread_spec(config) == config.main_thread);
    logging::LogDaemonConfig legacy_affinity{};
    legacy_affinity.bg_cpu_affinity = nexigen::core::CpuSet::from_core_mask(0b10ULL);
    const nexigen::core::ThreadSpec inherited =
        logging::effective_main_thread_spec(legacy_affinity);
    NX_CHECK(inherited.cpus() == legacy_affinity.bg_cpu_affinity);
    NX_CHECK(!inherited.has_requests() == false);

    logging::LogDaemonConfig legacy{};
    logging::from_json(nlohmann::json{{"service_name", "Nexigen/Test/Legacy"}}, legacy);
    NX_CHECK(!legacy.main_thread.has_requests());
}

void test_config_strict_parsing() {
    logging::LogDaemonConfig cfg{};
    cfg.service_name = "Nexigen/Test/Strict";
    cfg.log_directory = "/tmp/strict-logs";
    cfg.max_file_size_mb = 42ULL;
    cfg.max_archive_files = 7U;
    cfg.min_log_level_storage = core::LogLevel::Error;
    cfg.bg_cpu_affinity = core::CpuSet::from_core_mask(0b11ULL);
    NX_CHECK(cfg.main_thread.set_name("strict-main").has_value());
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
        logging::LogDaemonConfig parsed{};
        core::SettingsDiagnostic why{};
        NX_CHECK(logging::parse_log_daemon_config(document, parsed, &why).has_value());
        NX_CHECK(why.field.empty());
        NX_CHECK(nlohmann::json(parsed) == cfg);

        logging::LogDaemonConfig json_parsed{};
        logging::from_json(document, json_parsed);
        NX_CHECK(nlohmann::json(json_parsed) == cfg);
    }
}

void test_e2e() {
    logging::Iceoryx2Logger<> logger;
    logging::Iceoryx2LoggerConfig cfg;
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
    std::vector<logging::LogFrame> frames;
    std::jthread drain([&] {
        while (!stop.load(std::memory_order_relaxed)) {
            auto got = sub->receive();
            if (got && got->has_value())
                frames.push_back((*got)->payload());
            else
                std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        for (;;) {
            auto got = sub->receive();
            if (!got || !got->has_value()) break;
            frames.push_back((*got)->payload());
        }
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    logger.info("hello daemon");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    logger.warning("calibration lost");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    logger.error("fatal error {}", 42);
    NX_CHECK(logger.flush().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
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
                       const std::string& log_dir) {
    std::ofstream cfg_file(cfg_path, std::ios::out | std::ios::trunc);
    cfg_file << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
             << "\",\"min_log_level_storage\":\"verbose\",\"batch_flush_interval_ms\":50}";
}

void prepare_root(const std::string& root, const std::string& log_dir) {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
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

bool wait_for_exit(pid_t pid, int& status, int attempts = 250) {
    for (int attempt = 0; attempt < attempts; ++attempt) {
        const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
        if (reaped == pid) {
            return true;
        }
        if (reaped < 0) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

bool logdir_contains(const std::string& log_dir, std::string_view needle, int attempts = 100) {
    for (int attempt = 0; attempt < attempts; ++attempt) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(log_dir)) {
            if (!entry.is_regular_file() || entry.file_size() == 0U) {
                continue;
            }
            std::ifstream in(entry.path());
            const std::string content((std::istreambuf_iterator<char>(in)),
                                      std::istreambuf_iterator<char>());
            if (content.find(needle) != std::string::npos) {
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

void stop_logd(pid_t pid) {
    ::kill(pid, SIGTERM);
    int status = 0;
    for (int i = 0; i < 50; ++i) {
        const pid_t reaped = ::waitpid(pid, &status, WNOHANG);
        if (reaped == pid || reaped < 0) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
}

void cleanup_root(const std::string& root) {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

// Publish one LogFrame from a main-thread publisher, mirroring how the metrics
// sink constructs its transport (node + publisher + notifier on the caller's
// thread), then notify the companion event service.
bool publish_main_thread(const std::string& service, std::string_view msg,
                         std::uint16_t version = logging::LogFrame::format_version) {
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
    auto notifier = ev_name ? com::EventNotifier::create(*node, *ev_name)
                            : com::Result<com::EventNotifier>{std::unexpected(com::Error::Unknown)};

    logging::LogFrame frame{};
    frame.timestamp_ns = 123;
    std::memcpy(frame.app_id, "TEST", 4);
    frame.pid = static_cast<std::uint32_t>(::getpid());
    frame.log_level = core::LogLevel::Info;
    const std::size_t n = msg.size() < sizeof(frame.payload) ? msg.size() : sizeof(frame.payload);
    std::memcpy(frame.payload, msg.data(), n);
    frame.payload_size = static_cast<std::uint16_t>(n);
    frame.version = version;

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    com::TransportHeader header{};
    std::memcpy(header.app_id, "TEST", 4);
    header.pid = static_cast<std::uint32_t>(::getpid());
    header.sequence = 1U;
    const auto sent = publisher->send_copy(frame, header);
    if (sent.has_value() && notifier) {
        static_cast<void>(notifier->notify());
    }
    return sent.has_value();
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
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // The daemon starts first and must publish the shared service shape.
    {
        auto shape_node = com::Node::create();
        NX_CHECK(shape_node.has_value());
        if (shape_node.has_value()) {
            std::optional<logging::test_support::ServiceShape> shape;
            for (int attempt = 0; attempt < 50 && !shape.has_value(); ++attempt) {
                shape = logging::test_support::query_service_shape(service, *shape_node);
                if (!shape.has_value()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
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
        logging::Iceoryx2LoggerConfig cfg;
        cfg.service_name = service;
        cfg.app_id = nexigen::core::AppId::from_literal("TEST");
        if (logger.initialize(cfg).has_value()) {
            wait_writer(logger);
            for (int attempt = 0; attempt < 50 && !observed; ++attempt) {
                logger.info("hello e2e daemon");
                static_cast<void>(logger.flush());
                published = true;
                observed = logdir_contains(log_dir, "hello e2e daemon", 2);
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
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    const bool published = publish_main_thread(service, "hello main thread");
    NX_CHECK(published);
    bool observed = false;
    for (int attempt = 0; attempt < 50 && !observed; ++attempt) {
        observed = logdir_contains(log_dir, "hello main thread", 2);
        if (!observed) {
            static_cast<void>(publish_main_thread(service, "hello main thread"));
        }
    }
    NX_CHECK(observed);

    // A rendered message longer than the 211-byte frame payload is clipped.
    const std::string long_message = std::string(250U, 'x') + "TAIL";
    NX_CHECK(publish_main_thread(service, long_message));
    NX_CHECK(logdir_contains(log_dir, std::string(211U, 'x'), 20));
    NX_CHECK(!logdir_contains(log_dir, std::string(212U, 'x'), 1));
    NX_CHECK(!logdir_contains(log_dir, "TAIL", 1));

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
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    NX_CHECK(publish_main_thread(service, "bad version must not appear", 1U));
    NX_CHECK(publish_main_thread(service, "valid after bad version"));
    NX_CHECK(logdir_contains(log_dir, "valid after bad version", 20));
    NX_CHECK(!logdir_contains(log_dir, "bad version must not appear", 1));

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

    bool saw_existing = false;
    bool saw_required = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
        std::ifstream in(root + "/out");
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        saw_existing = text.find("buffer_depth=2") != std::string::npos;
        saw_required = text.find("buffer_depth=16384") != std::string::npos;
        if (saw_existing && saw_required) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    NX_CHECK(saw_existing);
    NX_CHECK(saw_required);
    stop_logd(pid);
    cleanup_root(root);
}

/// Spawn `nexigen-logd` with `config` and assert the startup-rejection contract:
/// exit status 1, `expected_text` on stderr, and `absent_path` never created.
void expect_logd_config_rejected(const std::string& root, const std::string& config,
                                 std::string_view expected_text, const std::string& absent_path) {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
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
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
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
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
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
        std::error_code ec;
        std::filesystem::remove_all(relative_dir, ec);
        expect_logd_config_rejected(
            root,
            "{\"service_name\":\"Nexigen/Test/LogdRelative\",\"log_directory\":\"" + relative_dir +
                "\"}",
            "invalid config", relative_dir);
        std::filesystem::remove_all(relative_dir, ec);
    }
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
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}