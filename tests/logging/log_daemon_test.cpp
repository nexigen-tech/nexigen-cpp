#include "log_daemon_test_support.hpp"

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
    // @scenario logging/log-daemon#Main spec round-trips through JSON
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
    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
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

int main(int argc, char* argv[]) {
    run_suite("config_compat", test_config_compatibility);
    run_suite("config", test_config_thread_fields);
    run_suite("config_strict", test_config_strict_parsing);
    run_suite("e2e", test_e2e);
    g_daemon_bin = argc > 1 ? argv[1] : nullptr;
    run_suite("real_daemon_e2e", test_real_daemon_e2e);
    run_suite("real_daemon_idle_cpu", test_real_daemon_idle_zero_cpu);
    run_suite("real_daemon_notification", test_real_daemon_notification_activation);
    run_suite("real_daemon_late_sub", test_real_daemon_late_subscriber_depth);
    run_suite("real_daemon_canonical", test_real_daemon_canonical_json_and_directory);
    run_suite("real_daemon_legacy_affinity", test_real_daemon_legacy_affinity_pin);
    run_suite("real_daemon_main_spec", test_real_daemon_explicit_main_thread_spec);
    run_suite("real_daemon_required_spec", test_real_daemon_required_spec_failure);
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
