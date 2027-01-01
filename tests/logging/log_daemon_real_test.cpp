#include "log_daemon_test_support.hpp"

#include <sched.h>
#include <sstream>

namespace {

bool read_proc_cpu_ticks(pid_t pid, unsigned long long& ticks) {
    const std::string path = "/proc/" + std::to_string(static_cast<long long>(pid)) + "/stat";
    const std::string content = read_text_file(path);
    if (content.empty()) {
        return false;
    }
    const std::size_t rparen = content.rfind(')');
    if (rparen == std::string::npos || rparen + 2U >= content.size()) {
        return false;
    }
    std::istringstream in(content.substr(rparen + 2U));
    std::string token;
    int field = 3;
    unsigned long long utime = 0;
    unsigned long long stime = 0;
    bool got_utime = false;
    bool got_stime = false;
    while (in >> token) {
        if (field == 14) {
            utime = std::strtoull(token.c_str(), nullptr, 10);
            got_utime = true;
        } else if (field == 15) {
            stime = std::strtoull(token.c_str(), nullptr, 10);
            got_stime = true;
            break;
        }
        ++field;
    }
    if (!got_utime || !got_stime) {
        return false;
    }
    ticks = utime + stime;
    return true;
}

int first_allowed_cpu() {
    cpu_set_t allowed{};
    CPU_ZERO(&allowed);
    if (::sched_getaffinity(0, sizeof allowed, &allowed) != 0) {
        return -1;
    }
    for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed) != 0) {
            return cpu;
        }
    }
    return -1;
}

bool affine_to_only_cpu(pid_t pid, int cpu) {
    cpu_set_t got{};
    CPU_ZERO(&got);
    if (::sched_getaffinity(pid, sizeof got, &got) != 0) {
        return false;
    }
    int count = 0;
    for (int c = 0; c < CPU_SETSIZE; ++c) {
        if (CPU_ISSET(static_cast<std::size_t>(c), &got) != 0) {
            ++count;
        }
    }
    return count == 1 && CPU_ISSET(static_cast<std::size_t>(cpu), &got) != 0;
}

bool stop_logd_waking(const std::string& service, pid_t pid) {
    ::kill(pid, SIGTERM);
    int status = 0;
    for (int attempt = 0; attempt < 100; ++attempt) {
        static_cast<void>(notify_event(service));
        if (wait_for_exit(pid, status, std::chrono::milliseconds(100))) {
            return true;
        }
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
    return false;
}

} // namespace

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
    // @scenario logging/log-daemon#Config loads from file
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
            // @scenario logging/log-daemon#Daemon installs the shared service shape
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
        logging::ComLogger<> logger;
        logging::ComLogDraft cfg;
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
    // @scenario logging/log-daemon#Frame arrives and is processed
    // @scenario logging/log-daemon#Real daemon receives a published frame end-to-end
    NX_CHECK(observed);

    stop_logd(pid);
    // @scenario logging/log-daemon#Daemon renders its state
    NX_CHECK(file_contains_now(root + "/out", "nexigen-logd: listening on " + service +
                                                  ", writing to " + log_dir));
    NX_CHECK(file_contains_now(root + "/out",
                               "nexigen-logd: stopped (storage_errors=0, skipped_lines=0)"));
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
    // @scenario logging/com-logger#Unknown wire version is rejected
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
    // @scenario logging/log-daemon#Incompatible live service is rejected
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
            // @scenario logging/log-daemon#Malformed field names the offending field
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
    // @scenario logging/log-daemon#Invalid config is rejected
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
    // @scenario logging/log-daemon#Hostile payload still produces valid JSON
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
    // @scenario logging/log-daemon#Rotation follows the frame timestamp
    NX_CHECK(saw_a);
    NX_CHECK(saw_b);
    // @scenario logging/log-daemon#Buffered lines do not cross a rotation boundary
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
    // @scenario logging/log-daemon#Size rotation keeps the configured archives
    // @scenario logging/log-daemon#Size and archive limits are applied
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
    // @scenario logging/log-daemon#Unwritable output path is visible
    NX_CHECK(saw_diagnostic);
    NX_CHECK(wait_for_file_text(root + "/out", log_dir));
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
        // @scenario logging/log-daemon#Non-object config is rejected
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
    // @scenario logging/log-daemon#Clean shutdown remains zero
    NX_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    // @scenario logging/log-daemon#Flush empties the buffer on shutdown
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
    // @scenario logging/log-daemon#Write failure is not silent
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
    // @scenario logging/log-daemon#Storage failure makes graceful shutdown non-zero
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

// Idle daemon: WaitSet sleep must not consume CPU while no frames arrive.
void test_real_daemon_idle_zero_cpu() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdIdle");
    const std::string root = "/tmp/opencode/logd_idle_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 60'000U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    unsigned long long before = 0;
    unsigned long long after = 0;
    NX_CHECK(read_proc_cpu_ticks(pid, before));
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    NX_CHECK(read_proc_cpu_ticks(pid, after));
    // @scenario logging/log-daemon#Idle daemon costs zero CPU
    NX_CHECK(after == before);
    NX_CHECK(stop_logd_waking(service, pid));
    cleanup_root(root);
}

// Notification with no queued frame must drain the activation and block again.
void test_real_daemon_notification_activation() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdNotify");
    const std::string root = "/tmp/opencode/logd_notify_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir, 60'000U);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    unsigned long long before = 0;
    unsigned long long after = 0;
    NX_CHECK(read_proc_cpu_ticks(pid, before));
    for (int i = 0; i < 4; ++i) {
        NX_CHECK(notify_event(service));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    NX_CHECK(read_proc_cpu_ticks(pid, after));
    const long ticks_per_sec = ::sysconf(_SC_CLK_TCK);
    const unsigned long long cpu_delta = after >= before ? after - before : 0ULL;
    // @scenario logging/log-daemon#Notification activation is consumed
    NX_CHECK(after >= before);
    if (ticks_per_sec > 0) {
        NX_CHECK(cpu_delta * 10ULL < static_cast<unsigned long long>(ticks_per_sec));
    }
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{"after-notification-frame"}}, [&] {
        return logdir_contains_now(log_dir, "after-notification-frame");
    }));
    NX_CHECK(logdir_contains(log_dir, "after-notification-frame"));
    NX_CHECK(stop_logd_waking(service, pid));
    cleanup_root(root);
}

// A late viewer subscribes after the daemon created the service and sees depth.
void test_real_daemon_late_subscriber_depth() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdLateSub");
    const std::string root = "/tmp/opencode/logd_latesub_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    write_logd_config(root + "/config.json", service, log_dir);
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        stop_logd(pid);
        cleanup_root(root);
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    std::optional<com::Subscriber<logging::LogFrame, com::TransportHeader>> subscriber;
    if (name.has_value()) {
        auto created = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
            *node, *name, logging::log_service_options());
        NX_CHECK(created.has_value());
        if (created.has_value()) {
            subscriber.emplace(std::move(*created));
        }
    }
    // @scenario logging/log-daemon#Late subscriber sees the same depth
    NX_CHECK(name.has_value());
    const auto shape = logging::test_support::query_service_shape(service, *node);
    NX_CHECK(shape.has_value());
    if (shape.has_value()) {
        NX_CHECK(shape->buffer_depth == logging::kLogServiceBufferDepth);
        NX_CHECK(shape->max_subscribers == logging::kLogServiceMaxSubscribers);
    }
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{"late subscriber shared service"}}, [&] {
        return logdir_contains_now(log_dir, "late subscriber shared service");
    }));
    NX_CHECK(logdir_contains(log_dir, "late subscriber shared service"));
    stop_logd(pid);
    cleanup_root(root);
}

// Canonical frame values render one JSON line under the frame's UTC hour dir.
void test_real_daemon_canonical_json_and_directory() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    constexpr std::uint64_t kFrameTs = 123'456'789ULL;
    constexpr std::int64_t kFixedUtc = 1'794'407'400'000'000'000LL; // 2026-11-11T14:30:00Z
    constexpr std::int64_t kHourNs = 3'600'000'000'000LL;
    auto segment = chrono::time_base_access::TimeBaseSegment::create("/nexigen-timebase", 0x7465U);
    NX_CHECK(segment.has_value());
    if (!segment.has_value()) {
        return;
    }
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
    block.rows[0].native_anchor = static_cast<std::uint64_t>(kFixedUtc);
    block.rows[0].canonical_anchor_ns = static_cast<std::int64_t>(kFrameTs);
    block.rows[0].valid_from_canonical = 0U;
    block.rows[0].valid_to_canonical = kFrameTs + 2ULL * static_cast<std::uint64_t>(kHourNs);
    block.rows[0].valid_from_native = static_cast<std::uint64_t>(kFixedUtc);
    block.rows[0].valid_to_native = static_cast<std::uint64_t>(kFixedUtc + 2LL * kHourNs);
    block.rows[0].flags = chrono::DomainCoefficient::has_reverse_bit;
    chrono::time_base_access::TimeBaseWriter{*segment->block()}.publish(block, 5'000U);

    const std::string service = make_unique_service("Nexigen/Test/LogdCanon");
    const std::string root = "/tmp/opencode/logd_canon_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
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
    const FrameSpec canonical{"calibration lost",
                              kFrameTs,
                              core::LogLevel::Warning,
                              "LIDR",
                              7U,
                              logging::LogFrame::format_version,
                              42U};
    NX_CHECK(publish_until(publisher, {canonical},
                           [&] { return logdir_contains_now(log_dir, "calibration lost"); }));
    const std::string expected_path = log_dir + "/2026-11-11T14/nexigen.jsonl";
    // @scenario logging/log-daemon#Log file is written to the configured directory
    NX_CHECK(wait_for_file_text(expected_path, "calibration lost"));
    NX_CHECK(std::filesystem::exists(expected_path));
    const std::string content = read_text_file(expected_path);
    std::istringstream lines(content);
    std::string line;
    std::string canonical_line;
    while (std::getline(lines, line)) {
        if (line.find("\"message\":\"calibration lost\"") != std::string::npos) {
            canonical_line = line;
            break;
        }
    }
    NX_CHECK(!canonical_line.empty());
    char timestamp[31]{};
    chrono::format_utc_iso8601_ns(kFixedUtc, timestamp);
    const std::string expected_timestamp = std::string("\"timestamp\":\"") + timestamp + "\"";
    // @scenario logging/log-daemon#Frame renders to the canonical JSON line
    NX_CHECK(canonical_line.find("\"app\":\"LIDR\"") != std::string::npos);
    NX_CHECK(canonical_line.find("\"level\":\"warning\"") != std::string::npos);
    NX_CHECK(canonical_line.find(expected_timestamp) != std::string::npos);
    NX_CHECK(canonical_line.find("\"thread_id\":7,") != std::string::npos);
    NX_CHECK(canonical_line.find("\"pid\":42,") != std::string::npos);
    NX_CHECK(canonical_line.find("\"message\":\"calibration lost\"") != std::string::npos);

    const FrameSpec second{"second same hour",
                           kFrameTs + 1U,
                           core::LogLevel::Info,
                           "LIDR",
                           7U,
                           logging::LogFrame::format_version,
                           42U};
    NX_CHECK(publish_until(publisher, {second},
                           [&] { return file_contains_now(expected_path, "second same hour"); }));
    const std::string both = read_text_file(expected_path);
    NX_CHECK(both.find("calibration lost") != std::string::npos);
    NX_CHECK(both.find("second same hour") != std::string::npos);
    stop_logd(pid);
    cleanup_root(root);
}

// Legacy bg_cpu_affinity maps into main_thread and pins the daemon thread.
void test_real_daemon_legacy_affinity_pin() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0 && cpu <= 1023);
    if (cpu < 0 || cpu > 1023) {
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdLegacyPin");
    const std::string root = "/tmp/opencode/logd_legacy_pin_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    {
        std::ofstream cfg(root + "/config.json", std::ios::out | std::ios::trunc);
        cfg << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
            << "\",\"bg_cpu_affinity\":[" << cpu << "],\"batch_flush_interval_ms\":50}";
    }
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    // @scenario logging/log-daemon#Default derives affinity from the legacy field
    NX_CHECK(affine_to_only_cpu(pid, cpu));
    stop_logd(pid);
    cleanup_root(root);
}

// Explicit main_thread CPU/policy/priority apply before the first drain.
void test_real_daemon_explicit_main_thread_spec() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const int cpu = first_allowed_cpu();
    NX_CHECK(cpu >= 0 && cpu <= 1023);
    if (cpu < 0 || cpu > 1023) {
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdMainSpec");
    const std::string root = "/tmp/opencode/logd_main_spec_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    prepare_root(root, log_dir);
    {
        std::ofstream cfg(root + "/config.json", std::ios::out | std::ios::trunc);
        cfg << "{\"service_name\":\"" << service << "\",\"log_directory\":\"" << log_dir
            << "\",\"min_log_level_storage\":\"verbose\",\"main_thread\":{\"cpus\":[" << cpu
            << "],\"policy\":\"other\",\"priority\":0,\"mode\":\"required\"},"
               "\"batch_flush_interval_ms\":50}";
    }
    const pid_t pid = spawn_logd(g_daemon_bin, root + "/config.json", root + "/out");
    NX_CHECK(pid >= 0);
    if (pid < 0) {
        cleanup_root(root);
        return;
    }
    NX_CHECK(wait_for_log_subdir(log_dir));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    // @scenario logging/log-daemon#Explicit spec adds scheduler attributes
    NX_CHECK(affine_to_only_cpu(pid, cpu));
    NX_CHECK(::sched_getscheduler(pid) == SCHED_OTHER);
    sched_param param{};
    NX_CHECK(::sched_getparam(pid, &param) == 0);
    NX_CHECK(param.sched_priority == 0);
    LogPublisher publisher;
    NX_CHECK(publisher.open(service));
    NX_CHECK(publish_until(publisher, {FrameSpec{"explicit spec frame"}},
                           [&] { return logdir_contains_now(log_dir, "explicit spec frame"); }));
    NX_CHECK(logdir_contains(log_dir, "explicit spec frame"));
    stop_logd(pid);
    cleanup_root(root);
}

// Required main-thread spec rejection must exit before any subscriber exists.
void test_real_daemon_required_spec_failure() {
    if (g_daemon_bin == nullptr || g_daemon_bin[0] == '\0') {
        std::printf("  (skipped: no daemon binary path)\n");
        return;
    }
    const std::string service = make_unique_service("Nexigen/Test/LogdRequiredSpec");
    const std::string root = "/tmp/opencode/logd_required_spec_" + std::to_string(::getpid());
    const std::string log_dir = root + "/logs";
    const std::string config = "{\"service_name\":\"" + service + "\",\"log_directory\":\"" +
                               log_dir +
                               "\",\"main_thread\":{\"cpus\":[999],\"mode\":\"required\"},"
                               "\"batch_flush_interval_ms\":50}";
    // @scenario logging/log-daemon#Required failure stops startup
    expect_logd_config_rejected(root, config, "main thread spec failed", log_dir);
    cleanup_root(root);
}
