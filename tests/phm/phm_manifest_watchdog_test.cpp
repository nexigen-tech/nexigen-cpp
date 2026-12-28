#include "phm_test_support.hpp"

void test_manifest() {
    // @scenario phm/manifest#Process entry carries its supervision parameters
    phm::PhmManifest manifest;
    phm::SupervisedProcess process = make_process("camera");
    process.recovery_rules.push_back(
        {nexigen::contracts::RecoveryAction::RestartProcess, "ignored_group"});
    manifest.processes.push_back(process);
    manifest.bg_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b10ULL));
    NX_CHECK(manifest.bg_thread.set_name("phm-bg").has_value());
    manifest.fault_storage_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    NX_CHECK(manifest.fault_storage_thread.set_name("phm-faults").has_value());
    // @scenario phm/manifest#Manifest round-trips
    nlohmann::json j;
    to_json(j, manifest);
    phm::PhmManifest back;
    from_json(j, back);
    NX_CHECK(back.processes.size() == 1U);
    NX_CHECK(back.processes[0].name == "camera");
    NX_CHECK(back.processes[0].service_name == "Nexigen/Test/camera");
    NX_CHECK(back.processes[0].alive_reference_cycle_ms == 100U);
    NX_CHECK(back.processes[0].failed_supervision_cycles_tolerance == 1U);
    NX_CHECK(back.processes[0].checkpoints.size() == 2U);
    NX_CHECK(back.processes[0].transitions.size() == 1U);
    NX_CHECK(back.processes[0].transitions[0].from_id == 1U);
    NX_CHECK(back.processes[0].transitions[0].to_id == 2U);
    NX_CHECK(back.processes[0].deadlines.size() == 1U);
    NX_CHECK(back.processes[0].deadlines[0].min_ms == 10U);
    NX_CHECK(back.processes[0].deadlines[0].max_ms == 100U);
    NX_CHECK(back.processes[0].recovery_rules.size() == 1U);
    NX_CHECK(back.processes[0].recovery_rules[0].action ==
             nexigen::contracts::RecoveryAction::RestartProcess);
    // @scenario phm/manifest#Thread specs round-trip through JSON
    NX_CHECK(back.bg_thread == manifest.bg_thread);
    NX_CHECK(back.fault_storage_thread == manifest.fault_storage_thread);

    // Backward compatibility: an old manifest without thread fields parses
    // with empty specs (inherited attributes).
    // @scenario phm/manifest#Disabled by default
    phm::PhmManifest legacy;
    from_json(nlohmann::json{{"processes", nlohmann::json::array()}}, legacy);
    NX_CHECK(!legacy.bg_thread.has_requests());
    NX_CHECK(!legacy.fault_storage_thread.has_requests());
    NX_CHECK(!legacy.watchdog.enabled);
    nexigen::test::FakeWatchdogDevice disabled_device;
    auto disabled_watchdog = phm::Watchdog::create(disabled_device, legacy.watchdog);
    NX_CHECK(disabled_watchdog.has_value());
    NX_CHECK(!disabled_watchdog->enabled());
    NX_CHECK(disabled_device.opens == 0);

    // Every manifest diagnostic is part of the public contract.
    NX_CHECK(manifest.processes[0].to_string().find("camera") != std::string::npos);
    NX_CHECK(phm::CheckpointTransition{1, 2}.to_string().find("from=1") != std::string::npos);
    NX_CHECK(phm::DeadlinePair{1, 2, 10, 100}.to_string().find("min_ms=10") != std::string::npos);
    NX_CHECK(phm::RecoveryRule{nexigen::contracts::RecoveryAction::RestartProcess, "group"}
                 .to_string()
                 .find("RestartProcess") != std::string::npos);

    // A second process exercises the separator in the manifest diagnostic.
    // @scenario phm/manifest#Manifest renders its processes
    phm::PhmManifest two;
    two.processes.push_back(make_process("alpha"));
    two.processes.push_back(make_process("beta"));
    NX_CHECK(two.to_string().find("name=alpha") != std::string::npos);
    NX_CHECK(two.to_string().find("name=beta") != std::string::npos);

    // Non-object JSON leaves each element at its defaults.
    phm::CheckpointTransition transition{};
    phm::from_json(nlohmann::json(7), transition);
    NX_CHECK(transition.from_id == 0U && transition.to_id == 0U);
    phm::DeadlinePair pair{};
    phm::from_json(nlohmann::json(7), pair);
    NX_CHECK(pair.source_id == 0U && pair.max_ms == 0U);
    phm::RecoveryRule rule{};
    phm::from_json(nlohmann::json(7), rule);
    NX_CHECK(rule.function_group.empty());

    // A malformed checkpoints array rejects the process parse.
    phm::SupervisedProcess malformed;
    phm::from_json(
        nlohmann::json{{"name", "bad"}, {"checkpoints", nlohmann::json::array({1, "nope"})}},
        malformed);
    NX_CHECK(malformed.checkpoints.empty());

    const std::string text = manifest.to_string();
    NX_CHECK(text.find("camera") != std::string::npos);
    NX_CHECK(text.find("fault_storage_thread") != std::string::npos);
    NX_CHECK(to_string(manifest) == text);
    NX_CHECK(std::format("{}", manifest) == text);

    // Hostile input leaves the target unchanged.
    from_json(nlohmann::json::array(), manifest);
    NX_CHECK(manifest.processes.size() == 1U);
    from_json(nlohmann::json{{"processes", nlohmann::json::array({42})}}, manifest);
    NX_CHECK(manifest.processes.size() == 1U);

    // Safety sections round-trip: alive counts, fork regions, watchdog.
    {
        phm::PhmManifest extended;
        phm::SupervisedProcess entry = make_process("extended");
        entry.alive_expected_indications = 4;
        entry.alive_min_margin_cycles = 1;
        entry.alive_max_margin_cycles = 2;
        entry.logical_forks.push_back({7, {8, 9}, 10});
        entry.expected_uid = 1000U;
        extended.processes.push_back(entry);
        extended.watchdog.enabled = true;
        extended.watchdog.device = "/dev/watchdog";
        extended.watchdog.timeout_ms = 1000;
        extended.watchdog.feed_period_ms = 200;

        nlohmann::json encoded;
        to_json(encoded, extended);
        phm::PhmManifest restored;
        from_json(encoded, restored);
        // @scenario phm/manifest#Count fields are parsed
        NX_CHECK(restored.processes[0].alive_expected_indications == 4);
        NX_CHECK(restored.processes[0].alive_min_margin_cycles == 1);
        NX_CHECK(restored.processes[0].alive_max_margin_cycles == 2);
        NX_CHECK(restored.processes[0].to_string().find("expected=4") != std::string::npos);
        // @scenario phm/manifest#Fork region is parsed
        NX_CHECK(restored.processes[0].logical_forks.size() == 1U);
        NX_CHECK(restored.processes[0].logical_forks[0].fork_id == 7U);
        NX_CHECK(restored.processes[0].logical_forks[0].branch_entries.size() == 2U);
        NX_CHECK(restored.processes[0].logical_forks[0].branch_entries[1] == 9U);
        NX_CHECK(restored.processes[0].logical_forks[0].join_id == 10U);
        // @scenario phm/manifest#Expected UID round-trips
        NX_CHECK(restored.processes[0].expected_uid.has_value());
        NX_CHECK(*restored.processes[0].expected_uid == 1000U);
        NX_CHECK(encoded["processes"][0].contains("expected_uid"));
        // @scenario phm/manifest#Watchdog section is parsed
        NX_CHECK(restored.watchdog.enabled);
        NX_CHECK(restored.watchdog.device == "/dev/watchdog");
        NX_CHECK(restored.watchdog.timeout_ms == 1000U);
        NX_CHECK(restored.watchdog.feed_period_ms == 200U);
        std::string watchdog_error;
        phm::PhmManifest watchdog_only;
        watchdog_only.watchdog = extended.watchdog;
        NX_CHECK(phm::validate_phm_manifest(watchdog_only, watchdog_error).has_value());
        NX_CHECK(back.to_string().find("watchdog=") != std::string::npos);
        NX_CHECK(std::format("{}", restored.watchdog).find("timeout_ms=1000") != std::string::npos);
    }

    // Recovery acknowledgement budget: default, explicit value, rejection.
    {
        phm::PhmManifest defaulted;
        // @scenario phm/manifest#Absent field takes the default
        NX_CHECK(defaulted.recovery_timeout_ms == 1000U);
        defaulted.processes.push_back(make_process("budget"));
        std::string budget_error;
        NX_CHECK(phm::validate_phm_manifest(defaulted, budget_error).has_value());

        defaulted.recovery_timeout_ms = 2500;
        nlohmann::json encoded;
        // @scenario phm/manifest#Timeout round-trips through JSON
        to_json(encoded, defaulted);
        phm::PhmManifest restored;
        from_json(encoded, restored);
        NX_CHECK(restored.recovery_timeout_ms == 2500U);
        // @scenario phm/manifest#Configured timeout is parsed
        NX_CHECK(defaulted.to_string().find("recovery_timeout_ms=2500") != std::string::npos);

        phm::PhmManifest zero;
        zero.processes.push_back(make_process("budget"));
        zero.recovery_timeout_ms = 0;
        std::string zero_error;
        // @scenario phm/manifest#Zero timeout is rejected
        NX_CHECK(!phm::validate_phm_manifest(zero, zero_error).has_value());
        NX_CHECK(zero_error.find("recovery_timeout_ms") != std::string::npos);
    }

    // Validation rejects each unsafe section and names the process.
    {
        std::string error;
        phm::PhmManifest valid;
        phm::SupervisedProcess entry;
        entry.name = "gate";
        entry.checkpoints = {1, 2, 3, 4};
        entry.transitions = {{1, 2}, {2, 3}, {3, 4}};
        entry.logical_forks = {{1, {2, 3}, 4}};
        valid.processes.push_back(entry);
        NX_CHECK(phm::validate_phm_manifest(valid, error).has_value());
        NX_CHECK(error.empty());

        auto rejects = [](phm::PhmManifest candidate, const char* needle) {
            std::string message;
            const auto status = phm::validate_phm_manifest(candidate, message);
            return !status.has_value() && message.find(needle) != std::string::npos;
        };

        // @scenario phm/manifest#Negative count is rejected
        phm::PhmManifest negative = valid;
        negative.processes[0].alive_expected_indications = -1;
        NX_CHECK(rejects(negative, "gate"));

        // @scenario phm/manifest#UID zero is rejected
        phm::PhmManifest zero_uid = valid;
        zero_uid.processes[0].expected_uid = 0U;
        NX_CHECK(rejects(zero_uid, "gate"));

        // A gated entry must have a name that fits the claim buffer; otherwise
        // its claim would always be truncated and it could never verify.
        // @scenario phm/manifest#A name that cannot fit a claim is rejected
        phm::PhmManifest long_name = valid;
        long_name.processes[0].expected_uid = 7U;
        long_name.processes[0].name = std::string(phm::k_claim_name_length, 'n');
        NX_CHECK(rejects(long_name, "expected_uid requires"));

        phm::PhmManifest empty_name = valid;
        empty_name.processes[0].expected_uid = 7U;
        empty_name.processes[0].name.clear();
        NX_CHECK(rejects(empty_name, "expected_uid requires"));

        phm::PhmManifest max_name = valid;
        max_name.processes[0].expected_uid = 7U;
        max_name.processes[0].name = std::string(phm::k_claim_name_length - 1U, 'm');
        NX_CHECK(phm::validate_phm_manifest(max_name, error).has_value());

        phm::PhmManifest negative_json;
        from_json(nlohmann::json{{"processes",
                                  nlohmann::json::array(
                                      {{{"name", "neg"}, {"alive_max_margin_cycles", -3}}})}},
                  negative_json);
        NX_CHECK(rejects(negative_json, "neg"));

        // @scenario phm/manifest#Unknown checkpoint in a fork is rejected
        phm::PhmManifest bad_branch = valid;
        bad_branch.processes[0].logical_forks[0].join_id = 99;
        NX_CHECK(rejects(bad_branch, "gate"));

        phm::PhmManifest unknown_branch = valid;
        unknown_branch.processes[0].logical_forks[0].branch_entries = {42};
        NX_CHECK(rejects(unknown_branch, "gate"));

        // @scenario phm/manifest#Fork without branches is rejected
        phm::PhmManifest empty_branch = valid;
        empty_branch.processes[0].logical_forks[0].branch_entries.clear();
        NX_CHECK(rejects(empty_branch, "gate"));

        phm::PhmManifest duplicate = valid;
        duplicate.processes[0].logical_forks.push_back({1, {2}, 3});
        NX_CHECK(rejects(duplicate, "gate"));

        phm::PhmManifest too_many = valid;
        too_many.processes[0].logical_forks.clear();
        too_many.processes[0].checkpoints.clear();
        for (std::uint32_t i = 0; i < phm::k_max_logical_forks + 1U; ++i) {
            const std::uint32_t fork = 100U + i * 3U;
            too_many.processes[0].logical_forks.push_back({fork, {fork + 1U}, fork + 2U});
            too_many.processes[0].checkpoints.push_back(fork);
            too_many.processes[0].checkpoints.push_back(fork + 1U);
            too_many.processes[0].checkpoints.push_back(fork + 2U);
        }
        NX_CHECK(rejects(too_many, "gate"));

        // @scenario phm/manifest#Feed period longer than half the timeout is rejected
        phm::PhmManifest slow_feed = valid;
        slow_feed.watchdog.enabled = true;
        slow_feed.watchdog.timeout_ms = 1000;
        slow_feed.watchdog.feed_period_ms = 600;
        NX_CHECK(rejects(slow_feed, "watchdog"));

        phm::PhmManifest zero_timeout = valid;
        zero_timeout.watchdog.enabled = true;
        zero_timeout.watchdog.timeout_ms = 0;
        NX_CHECK(rejects(zero_timeout, "watchdog"));
    }

    // @scenario phm/manifest#Manifest configures supervision
    {
        phm::PhmManifest driven;
        from_json(nlohmann::json::parse(R"({
            "processes": [{
                "name": "driven",
                "service_name": "Nexigen/Test/driven",
                "alive_reference_cycle_ms": 100,
                "alive_min_margin_ms": 1,
                "alive_max_margin_ms": 50,
                "failed_supervision_cycles_tolerance": 1,
                "checkpoints": [1, 2],
                "transitions": [{"from_id": 1, "to_id": 2}, {"from_id": 2, "to_id": 1}],
                "deadlines": [{"source_id": 1, "target_id": 2, "min_ms": 10, "max_ms": 100}],
                "recovery_rules": [{"action": "SwitchFunctionGroupState",
                                    "function_group": "motion_control"}]
            }]
        })"),
                  driven);
        std::string error;
        NX_CHECK(phm::validate_phm_manifest(driven, error).has_value());
        NX_CHECK(driven.processes.size() == 1U);
        NX_CHECK(driven.processes[0].recovery_rules.size() == 1U);
        NX_CHECK(driven.processes[0].recovery_rules[0].function_group == "motion_control");
        phm::Supervisor supervisor(driven);
        const auto t0 = phm::Supervisor::Clock::now();
        supervisor.on_checkpoint(0, 1, t0);
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(50));
        supervisor.on_alive_tick(0, t0 + std::chrono::milliseconds(100));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Ok);
        supervisor.on_checkpoint(0, 1, t0 + std::chrono::milliseconds(200));
        supervisor.on_checkpoint(0, 2, t0 + std::chrono::milliseconds(400));
        NX_CHECK(supervisor.status(0) == phm::SupervisionStatus::Failed);
        NX_CHECK(supervisor.last_fault(0) == phm::FaultKind::DeadlineFailure);
    }
}

void test_watchdog() {
    using namespace std::chrono;

    // Disabled by default: no device is touched.
    {
        nexigen::test::FakeWatchdogDevice device;
        auto created = phm::Watchdog::create(device, phm::WatchdogConfig{});
        NX_CHECK(created.has_value());
        NX_CHECK(!created->enabled());
        NX_CHECK(created->state() == phm::WatchdogState::Disabled);
        created->tick(phm::Watchdog::Clock::now(), false);
        NX_CHECK(device.opens == 0);
        NX_CHECK(device.feeds == 0);
    }

    phm::WatchdogConfig config;
    config.enabled = true;
    config.device = "/dev/watchdog";
    config.timeout_ms = 1000;
    config.feed_period_ms = 100;

    // Armed: the device is opened and the timeout negotiated.
    {
        // @scenario phm/watchdog#Unit tests use the double
        nexigen::test::FakeWatchdogDevice device;
        // @scenario phm/watchdog#Startup arms the device
        auto created = phm::Watchdog::create(device, config);
        NX_CHECK(created.has_value());
        NX_CHECK(created->enabled());
        NX_CHECK(created->state() == phm::WatchdogState::Armed);
        NX_CHECK(created->timeout_ms() == 1000U);
        NX_CHECK(created->feeds() == 0U);
        NX_CHECK(device.opens == 1);
        NX_CHECK(device.path() == "/dev/watchdog");

        // @scenario phm/watchdog#Healthy system is fed
        const auto t0 = phm::Watchdog::Clock::now();
        created->tick(t0, false);                     // first feed
        created->tick(t0 + milliseconds(100), false); // period elapsed
        created->tick(t0 + milliseconds(150), false); // too soon
        NX_CHECK(created->feeds() == 2U);

        // @scenario phm/watchdog#Expired process stops the feed
        created->tick(t0 + milliseconds(160), true); // expired stops the feed
        NX_CHECK(created->state() == phm::WatchdogState::Stopped);
        NX_CHECK(!created->feeding());
        NX_CHECK(created->feeds() == 2U);

        // @scenario phm/watchdog#Recovery resumes the feed
        created->tick(t0 + milliseconds(200), false); // healthy resumes
        NX_CHECK(created->state() == phm::WatchdogState::Armed);
        NX_CHECK(created->feeds() == 3U);

        // @scenario phm/watchdog#Stalled monitoring loop stops the feed
        created->tick(t0 + milliseconds(700), false); // stalled loop: skip
        NX_CHECK(created->feeds() == 3U);
        created->tick(t0 + milliseconds(800), false); // clean cycle feeds
        NX_CHECK(created->feeds() == 4U);

        // @scenario phm/watchdog#Watchdog renders its state
        const std::string text = created->to_string();
        NX_CHECK(text.find("timeout_ms=1000") != std::string::npos);
        NX_CHECK(text.find("feeds=4") != std::string::npos);
        NX_CHECK(text.find("Armed") != std::string::npos);
        NX_CHECK(std::format("{}", *created) == text);

        // @scenario phm/watchdog#Clean shutdown disarms
        created->stop_feeding();
        NX_CHECK(!created->feeding());
        NX_CHECK(created->state() == phm::WatchdogState::Stopped);
        created->disarm();
        NX_CHECK(device.disarms >= 1);
    }

    // The driver may grant a shorter timeout than requested.
    {
        nexigen::test::FakeWatchdogDevice device;
        device.max_granted = 500;
        auto created = phm::Watchdog::create(device, config);
        NX_CHECK(created.has_value());
        NX_CHECK(created->timeout_ms() == 500U);
        created->disarm();
    }

    // An enabled watchdog that cannot open its device aborts creation.
    {
        // @scenario phm/watchdog#Missing device aborts startup
        nexigen::test::FakeWatchdogDevice device;
        device.fail_open = true;
        const auto created = phm::Watchdog::create(device, config);
        NX_CHECK(!created.has_value());
    }

    // A regular file stands in for /dev/watchdog: open/feed/disarm work while
    // the ioctl-based timeout negotiation reports an unsupported device.
    {
        const std::string fake_path =
            "/tmp/opencode/phm_watchdog_fake_" + std::to_string(static_cast<long>(::getpid()));
        {
            std::ofstream out(fake_path, std::ios::binary | std::ios::trunc);
            out << "seed";
        }
        phm::PosixWatchdogDevice device;
        NX_CHECK(!device.set_timeout(1000U).has_value()); // not initialised
        NX_CHECK(!device.feed().has_value());
        NX_CHECK(device.disarm().has_value()); // no-op without an fd
        NX_CHECK(device.open(fake_path).has_value());
        NX_CHECK(!device.open(fake_path).has_value());    // already open
        NX_CHECK(!device.set_timeout(1000U).has_value()); // ioctl unsupported
        NX_CHECK(device.feed().has_value());
        NX_CHECK(device.disarm().has_value());
        NX_CHECK(!device.feed().has_value());  // disarmed after magic close
        NX_CHECK(device.disarm().has_value()); // second disarm is a no-op
        NX_CHECK(device.open(fake_path).has_value());
        NX_CHECK(!device.open("/proc/nexigen-no-watchdog").has_value());
        // The destructor disarms an open device.
        {
            phm::PosixWatchdogDevice scoped;
            NX_CHECK(scoped.open(fake_path).has_value());
        }
        std::filesystem::remove(fake_path);
    }

    // Real-device smoke test is opt-in; a developer machine must not reset.
    {
        // @scenario phm/watchdog#Real-device test is skipped when absent
        const char* path = std::getenv("NEXIGEN_WATCHDOG_DEVICE");
        if (path == nullptr || ::access(path, F_OK) != 0) {
            std::printf("[watchdog-real       ] skipped (set NEXIGEN_WATCHDOG_DEVICE)\n");
        } else {
            phm::PosixWatchdogDevice device;
            NX_CHECK(device.open(path).has_value());
            const auto granted = device.set_timeout(2000);
            NX_CHECK(granted.has_value());
            NX_CHECK(device.feed().has_value());
            NX_CHECK(device.disarm().has_value());
        }
    }
}
