#include "telemetry_core_test_support.hpp"

void test_infrastructure_lifecycle() {
    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }

    // @scenario app/application#Factory access before initialization is rejected
    NX_CHECK(!app->meter("sim", "1.0").has_value());
    NX_CHECK(app->meter("sim", "1.0").error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer_for("sim").has_value());
    NX_CHECK(app->tracer_for("sim").error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
    NX_CHECK(app->metrics().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer().has_value());
    NX_CHECK(app->tracer().error() == core::ErrorCode::NotInitialized);

    // @scenario app/application#Repeated initialization is idempotent
    NX_CHECK(app->initialize(test_settings()).has_value());
    NX_CHECK(app->initialize(test_settings()).has_value()); // idempotent

    g_log_lines.clear();
    (*app->logger())->info("lifecycle record");
    NX_CHECK(g_log_lines.size() == 1U);

    const auto base_now = chrono::Timestamp::now();
    NX_CHECK(base_now.has_value());
    if (base_now) {
        NX_CHECK(app->chrono().on_tick(base_now->nanoseconds()) != chrono::ClientState::Lost);
    }

    const auto meter = app->meter("sim", "1.0");
    NX_CHECK(meter.has_value());
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    (*counter)->inc();
    (*counter)->inc();
    NX_CHECK((*counter)->read() == 2ULL);

    const auto tracer = app->tracer_for("sim.control");
    NX_CHECK(tracer.has_value());
    {
        auto span = (*tracer)->start_span("tick", tracing::SpanKind::Internal);
        NX_CHECK(span.set_attribute("n", 1));
    }

    int ticks = 0;
    // @scenario app/application#Host can request a stop
    const app::StopReason reason = app->run([&] {
        ++ticks;
        if (ticks == 3) {
            app->request_stop(app::StopReason::Requested);
        }
    });
    NX_CHECK(reason == app::StopReason::Requested);
    NX_CHECK(ticks == 3);

    NX_CHECK(app->shutdown().has_value());
    // @scenario app/application#Double shutdown is harmless
    NX_CHECK(app->shutdown().has_value()); // idempotent
    // @scenario app/application#Shutdown reason is logged once
    NX_CHECK(count_log_lines("shutdown reason: requested") == 1);
    NX_CHECK(!app->meter("x", "1").has_value());
    NX_CHECK(!app->logger().has_value());
    NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->metrics().has_value());
    NX_CHECK(app->metrics().error() == core::ErrorCode::NotInitialized);
    NX_CHECK(!app->tracer().has_value());
    NX_CHECK(app->tracer().error() == core::ErrorCode::NotInitialized);
}

void test_infrastructure_failures() {
    auto bool_app = make_test_infra<TestPolicy>();
    NX_CHECK(bool_app != nullptr);
    if (bool_app) {
        NX_CHECK(bool_app->initialize(test_settings()).has_value());
        NX_CHECK(bool_app->run([] { return false; }) == app::StopReason::Requested);
        NX_CHECK(bool_app->shutdown().has_value());
    }

    auto fail_logger = make_test_infra<FailLoggerPolicy>();
    NX_CHECK(fail_logger != nullptr);
    if (fail_logger) {
        NX_CHECK(!fail_logger->initialize(test_settings()).has_value());
        NX_CHECK(fail_logger->shutdown().has_value());
    }
    auto fail_metrics = make_test_infra<FailMetricsPolicy>();
    NX_CHECK(fail_metrics != nullptr);
    if (fail_metrics) {
        NX_CHECK(!fail_metrics->initialize(test_settings()).has_value());
        NX_CHECK(fail_metrics->shutdown().has_value());
    }
    auto fail_trace = make_test_infra<FailTracePolicy>();
    NX_CHECK(fail_trace != nullptr);
    if (fail_trace) {
        NX_CHECK(!fail_trace->initialize(test_settings()).has_value());
        NX_CHECK(fail_trace->shutdown().has_value());
    }
    auto missing_base = make_test_infra<TestPolicy>();
    NX_CHECK(missing_base != nullptr);
    if (missing_base) {
        app::Settings settings = settings_with_chrono_segment("/nexigen-timebase-does-not-exist");
        NX_CHECK(!missing_base->initialize(settings).has_value());
        NX_CHECK(missing_base->shutdown().has_value());
    }
    auto flush_fail = make_test_infra<FlushFailPolicy>();
    NX_CHECK(flush_fail != nullptr);
    if (flush_fail) {
        NX_CHECK(flush_fail->initialize(test_settings()).has_value());
        const core::Status status = flush_fail->shutdown();
        NX_CHECK(!status.has_value());
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
    }
}

std::atomic<int> g_affinity_failures{0};

void test_infrastructure_required_thread_rollback() {
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    cpu_set_t allowed;
    CPU_ZERO(&allowed);
    NX_CHECK(::sched_getaffinity(0, sizeof(allowed), &allowed) == 0);
    int first_cpu = -1;
    for (int cpu = 0; cpu < 64 && first_cpu < 0; ++cpu) {
        if (CPU_ISSET(static_cast<std::size_t>(cpu), &allowed)) {
            first_cpu = cpu;
        }
    }
    NX_CHECK(first_cpu >= 0);

    // Background placement is affinity-only and best-effort. A rejected
    // affinity call on every background thread must not roll back a valid
    // initialization, and shutdown stays idempotent.
    auto infra = make_test_infra<RtPolicy>();
    NX_CHECK(infra != nullptr);
    if (infra) {
        app::Settings settings = test_settings();
        settings = settings.with_app_name("rt-test");
        configure_file_telemetry_settings(settings, "/tmp/opencode/app-rt-logs", false);
        settings = settings.with_background_cpus(
            nexigen::runtime::CpuSet::from_core_mask(std::uint64_t{1} << first_cpu));
        g_affinity_failures.store(0, std::memory_order_relaxed);
        auto fail_affinity = [](nexigen::core::fault_injection::FaultPoint point) noexcept {
            if (point == nexigen::core::fault_injection::FaultPoint::Thread_set_affinity) {
                g_affinity_failures.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
            return false;
        };
        nexigen::core::fault_injection::set_fault_hook(fail_affinity);
        // @scenario app/application#Best-effort partial application does not trigger rollback
        NX_CHECK(infra->initialize(settings).has_value());
        NX_CHECK(g_affinity_failures.load(std::memory_order_relaxed) > 0);
        nexigen::core::fault_injection::set_fault_hook(nullptr);
        NX_CHECK(infra->shutdown().has_value());
        NX_CHECK(infra->shutdown().has_value()); // idempotent
    }
#else
    std::printf("infrastructure_required_thread_rollback: fault injection disabled; skipped\n");
#endif
}

void test_infrastructure_signals() {
    auto int_app = make_test_infra<TestPolicy>();
    NX_CHECK(int_app != nullptr);
    if (!int_app) {
        return;
    }
    NX_CHECK(int_app->initialize(test_settings()).has_value());
    g_log_lines.clear();
    std::atomic<bool> running{false};
    std::jthread raiser{[&running] {
        while (!running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGINT));
    }};
    const app::StopReason reason = int_app->run([&running] {
        running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    // @scenario app/application#Signal stops the loop
    NX_CHECK(reason == app::StopReason::Sigint);
    // @scenario app/application#Signals cannot terminate the process abruptly
    NX_CHECK(int_app->shutdown().has_value());
    raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sigint (2)") == 1);

    auto term_app = make_test_infra<TestPolicy>();
    NX_CHECK(term_app != nullptr);
    if (!term_app) {
        return;
    }
    NX_CHECK(term_app->initialize(test_settings()).has_value());
    std::atomic<bool> term_running{false};
    std::jthread term_raiser{[&term_running] {
        while (!term_running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const app::StopReason term_reason = term_app->run([&term_running] {
        term_running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    NX_CHECK(term_reason == app::StopReason::Sigterm);
    NX_CHECK(term_app->shutdown().has_value());
    term_raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sigterm (15)") == 1);

    auto hup_app = make_test_infra<TestPolicy>();
    NX_CHECK(hup_app != nullptr);
    if (!hup_app) {
        return;
    }
    NX_CHECK(hup_app->initialize(test_settings()).has_value());
    g_log_lines.clear();
    std::atomic<bool> hup_running{false};
    std::jthread hup_raiser{[&hup_running] {
        while (!hup_running.load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGHUP));
    }};
    const app::StopReason hup_reason = hup_app->run([&hup_running] {
        hup_running.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
    // @scenario app/application#SIGHUP cannot terminate the process abruptly
    NX_CHECK(hup_reason == app::StopReason::Sighup);
    NX_CHECK(hup_app->shutdown().has_value());
    hup_raiser.join();
    NX_CHECK(count_log_lines("shutdown reason: sighup (1)") == 1);
}

void test_infrastructure_tick_allocation() {
    auto infra = make_test_infra<TestPolicy>();
    NX_CHECK(infra != nullptr);
    if (!infra) {
        return;
    }
    const std::string core_header = read_source_file("include/nexigen/app/telemetry_core.hpp");
    const std::string core_source = read_source_file("src/app/telemetry_core.cpp");
    NX_CHECK(core_header.find("parse_command_line") == std::string::npos);
    NX_CHECK(core_header.find("make_app_settings_paths") == std::string::npos);
    NX_CHECK(core_source.find("parse_command_line") == std::string::npos);
    NX_CHECK(core_source.find("make_app_settings_paths") == std::string::npos);
    NX_CHECK(infra->initialize(test_settings()).has_value());
    int ticks = 0;
    [[maybe_unused]] const std::size_t before = ::mallinfo2().uordblks;
    const app::StopReason reason = infra->run([&] {
        ++ticks;
        if (ticks == 1000) {
            infra->request_stop(app::StopReason::Requested);
        }
    });
    [[maybe_unused]] const std::size_t after = ::mallinfo2().uordblks;
    NX_CHECK(reason == app::StopReason::Requested);
#ifndef NX_SANITIZER_BUILD
    // @scenario app/command-line#Tick path is unaffected
    // @scenario app/settings#Tick path stays allocation-free
    NX_CHECK(after == before);
#endif
    NX_CHECK(infra->shutdown().has_value());
}

void test_watcher_empty_spec_inherits() {
    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR2);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        void request_stop(app::StopReason) const noexcept {}
    };
    std::uint64_t inherited = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(inherited).has_value());
    app::detail::SignalWatcher watcher{};
    const core::Status started =
        watcher.start<WatchTarget>(nullptr, blocked, nexigen::runtime::ThreadSpec{});
    NX_CHECK(started.has_value());
    if (started) {
        for (int i = 0; i < 2000 && !watcher.thread_ready(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(watcher.thread_ready());
        NX_CHECK(watcher.thread_report().requested() == 0U);
        NX_CHECK(watcher.thread_mask() == inherited);
        watcher.stop();
    }
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_watcher_required_failure() {
    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR2);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        void request_stop(app::StopReason) const noexcept {}
    };
    nexigen::runtime::ThreadSpec failing_spec{};
    NX_CHECK(failing_spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
    failing_spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    if (!nexigen::runtime::probe_thread_spec(failing_spec).has_value()) {
        const auto count_fds = [] {
            std::size_t count = 0U;
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++count;
            }
            return count;
        };
        const std::size_t fds_before = count_fds();
        app::detail::SignalWatcher failing_watcher{};
        core::Status failed{};
        // @scenario app/application#Required worker-attribute failure starts no non-RT fallback
        failed = failing_watcher.start<WatchTarget>(nullptr, blocked, failing_spec);
        NX_CHECK(!failed.has_value());
        NX_CHECK(!failing_watcher.active());
        NX_CHECK(!failing_watcher.thread_ready());
        NX_CHECK(failing_watcher.thread_report().first_error() != core::ErrorCode::Ok);
        NX_CHECK(count_fds() == fds_before);
    }
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_infrastructure_conflict() {
    // SignalWatcher double-start guard (analysis #22; change
    // fix-p2-observability-and-writers): a second start on the same
    // watcher returns Conflict and installs no extra signalfd — the
    // previous implementation leaked an fd and a thread from every retry
    // (reachable through the detail API, not through TelemetryCore).
    {
        sigset_t previous{};
        sigset_t blocked{};
        ::sigemptyset(&previous);
        ::sigemptyset(&blocked);
        ::sigaddset(&blocked, SIGUSR2);
        NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);
        std::size_t fds_with_watcher = 0;
        app::detail::SignalWatcher watcher_probe{};
        // The watcher never fires (SIGUSR2 stays blocked, nothing raises
        // it); the target stub only answers the type requirement.
        struct WatchTarget {
            void request_stop(app::StopReason) const noexcept {}
        };
        nexigen::runtime::ThreadSpec watcher_spec{};
        NX_CHECK(watcher_spec.set_name("sig-watch").has_value());
        const core::Status started =
            watcher_probe.start<WatchTarget>(nullptr, blocked, watcher_spec);
        NX_CHECK(started.has_value());
        if (started) {
            for (int i = 0; i < 2000 && !watcher_probe.thread_ready(); ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            NX_CHECK(watcher_probe.thread_ready());
            NX_CHECK((watcher_probe.thread_report().applied() &
                      nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++fds_with_watcher;
            }
            NX_CHECK(fds_with_watcher >= 1U);
            const core::Status second_start =
                watcher_probe.start<WatchTarget>(nullptr, blocked, nexigen::runtime::ThreadSpec{});
            NX_CHECK(!second_start.has_value());
            NX_CHECK(second_start.error() == core::ErrorCode::Conflict);
            std::size_t fds_after_conflict = 0;
            for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
                static_cast<void>(entry);
                ++fds_after_conflict;
            }
            NX_CHECK(fds_after_conflict == fds_with_watcher);
            NX_CHECK(watcher_probe.active());
            watcher_probe.stop();
        }
        NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
    }
    auto first = make_test_infra<TestPolicy>();
    auto second = make_test_infra<TestPolicy>();
    NX_CHECK(first != nullptr && second != nullptr);
    if (!first || !second) {
        return;
    }
    NX_CHECK(first->initialize(test_settings()).has_value());
    // @scenario app/application#Second infrastructure is rejected
    const core::Status conflict = second->initialize(test_settings());
    NX_CHECK(!conflict.has_value());
    NX_CHECK(conflict.error() == core::ErrorCode::Conflict);
    // @scenario app/application#Shutdown releases signal ownership
    NX_CHECK(first->shutdown().has_value());
    NX_CHECK(second->initialize(test_settings()).has_value());
    NX_CHECK(second->shutdown().has_value());

    // A failed initialization releases ownership for the next infrastructure.
    auto failing = make_test_infra<FailLoggerPolicy>();
    NX_CHECK(failing != nullptr);
    if (failing) {
        // @scenario app/application#Failed initialization releases ownership
        NX_CHECK(!failing->initialize(test_settings()).has_value());
        auto after_failure = make_test_infra<TestPolicy>();
        NX_CHECK(after_failure != nullptr);
        if (after_failure) {
            NX_CHECK(after_failure->initialize(test_settings()).has_value());
            NX_CHECK(after_failure->shutdown().has_value());
        }
    }

    // Different policies still conflict on the process-global guard.
    auto trace_first = make_test_infra<TestPolicy>();
    auto trace_second = make_test_infra<FailTracePolicy>();
    NX_CHECK(trace_first != nullptr && trace_second != nullptr);
    if (trace_first && trace_second) {
        NX_CHECK(trace_first->initialize(test_settings()).has_value());
        // @scenario app/application#Different policies still conflict
        const core::Status policy_conflict = trace_second->initialize(test_settings());
        NX_CHECK(!policy_conflict.has_value());
        NX_CHECK(policy_conflict.error() == core::ErrorCode::Conflict);
        NX_CHECK(trace_first->shutdown().has_value());
        NX_CHECK(trace_second->shutdown().has_value());
    }
}

void test_infrastructure_stop_and_mask() {
    {
        auto first = make_test_infra<TestPolicy>();
        NX_CHECK(first != nullptr);
        if (first) {
            NX_CHECK(first->initialize(test_settings()).has_value());
            first->request_stop(app::StopReason::None);
            NX_CHECK(!first->stop_requested());
            first->request_stop(app::StopReason::Requested);
            first->request_stop(app::StopReason::Sigint);
            // @scenario app/application#First stop reason wins
            NX_CHECK(first->stop_reason() == app::StopReason::Requested);
            NX_CHECK(first->shutdown().has_value());
        }
    }
    {
        auto second = make_test_infra<TestPolicy>();
        NX_CHECK(second != nullptr);
        if (second) {
            NX_CHECK(second->initialize(test_settings()).has_value());
            second->request_stop(app::StopReason::Sigint);
            second->request_stop(app::StopReason::Requested);
            NX_CHECK(second->stop_reason() == app::StopReason::Sigint);
            NX_CHECK(second->shutdown().has_value());
        }
    }

    auto masked = make_test_infra<TestPolicy>();
    NX_CHECK(masked != nullptr);
    if (!masked) {
        return;
    }
    NX_CHECK(masked->initialize(test_settings()).has_value());
    std::atomic<bool> both_blocked{false};
    std::jthread probe{[&] {
        sigset_t current;
        sigemptyset(&current);
        if (::pthread_sigmask(SIG_BLOCK, nullptr, &current) == 0) {
            both_blocked.store(::sigismember(&current, SIGINT) == 1 &&
                                   ::sigismember(&current, SIGTERM) == 1 &&
                                   ::sigismember(&current, SIGHUP) == 1,
                               std::memory_order_release);
        }
    }};
    probe.join();
    NX_CHECK(both_blocked.load(std::memory_order_acquire));
    NX_CHECK(masked->shutdown().has_value());
}

void test_time_base_loss() {
    const std::string name = "/nexigen-tb-loss-" + std::to_string(static_cast<long>(::getpid()));
    auto created = chrono::detail::TimeBaseSegment::create(name, 0x1U);
    NX_CHECK(created.has_value());
    if (!created) {
        return;
    }
    chrono::detail::TimeBaseSegment segment = std::move(*created);

    // A published but stale base: the client attaches successfully, then the run
    // loop must stop with the dedicated reason instead of spinning.
    const auto now = chrono::Timestamp::now();
    NX_CHECK(now.has_value());
    if (!now) {
        return;
    }
    chrono::TimeBaseBlock block{};
    block.status = chrono::TimeBaseStatus::Ready;
    block.boot_token = 0x1U;
    block.domain_count = 1U;
    block.rows[0].domain_id = chrono::k_monotonic_raw_domain_id;
    block.rows[0].domain_class = chrono::TimeDomainClass::SystemClock;
    block.rows[0].lock = chrono::LockState::Locked;
    block.rows[0].scale_fwd_q32 = 1ULL << 32U;
    block.rows[0].native_anchor = 1U;
    block.rows[0].canonical_anchor_ns = 1;
    block.rows[0].valid_from_native = 1U;
    block.rows[0].valid_to_native = std::numeric_limits<std::uint64_t>::max();
    block.rows[0].valid_from_canonical = 1U;
    block.rows[0].valid_to_canonical = std::numeric_limits<std::uint64_t>::max();
    chrono::detail::TimeBaseWriter writer{*segment.block()};
    writer.publish(block, 1U); // heartbeat far behind the current canonical instant

    app::Settings settings{};
    settings = settings.with_chrono(settings.chrono().with_segment_name(name));
    settings =
        settings.with_chrono(settings.chrono().with_stale_after(std::chrono::milliseconds{1}));
    settings = settings.with_chrono(settings.chrono().with_holdover(std::chrono::milliseconds{2}));

    auto app = make_test_infra<TestPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(settings).has_value());
    g_log_lines.clear();
    int ticks = 0;
    const app::StopReason reason = app->run([&] { ++ticks; });
    // @scenario app/application#Lost time base is a distinct reason
    NX_CHECK(reason == app::StopReason::TimeBaseLost);
    NX_CHECK(ticks == 0);
    NX_CHECK(app->shutdown().has_value());
    NX_CHECK(count_log_lines("shutdown reason: time_base_lost") == 1);
}

void suite_background_pool() {
    run_suite("background_pool", test_infrastructure_background_pool);
}

void run_app_infrastructure_suites() {
    run_suite("lifecycle", test_infrastructure_lifecycle);
    run_suite("handles_survive_shutdown", test_infrastructure_handles_survive_shutdown);
    run_suite("quiesce_failure_logging", test_infrastructure_logs_quiesce_failures);
    run_suite("emplace_and_domain_edges", test_infrastructure_emplace_and_domain_edges);
    run_suite("tracing_quiesce_failure", test_infrastructure_tracing_quiesce_failure);
    run_suite("watcher_default_and_ignored", test_watcher_default_report_and_ignored_signal);
    run_suite("bootstrap_write_failure", test_infrastructure_bootstrap_write_failure);
    run_suite("logger_quiesced_last", test_infrastructure_logger_quiesced_last);
    run_suite("bootstrap_diagnostics", test_infrastructure_bootstrap_diagnostics);
    run_suite("startup_failure_logging", test_infrastructure_logs_startup_failures);
    run_suite("failures", test_infrastructure_failures);
    run_suite("time_base_loss", test_time_base_loss);
    run_suite("required_thread_rollback", test_infrastructure_required_thread_rollback);
    run_suite("conflict", test_infrastructure_conflict);
    run_suite("watcher_empty_spec", test_watcher_empty_spec_inherits);
    run_suite("watcher_required_failure", test_watcher_required_failure);
    run_suite("stop_and_mask", test_infrastructure_stop_and_mask);
    run_suite("signals", test_infrastructure_signals);
    run_suite("tick_allocation", test_infrastructure_tick_allocation);
    run_suite("init_order", test_infrastructure_initialization_order);
    run_suite("diagnostics_binding", test_infrastructure_diagnostics_binding);
    run_suite("trace_failure_rollback", test_infrastructure_trace_failure_rollback);
    run_suite("signal_mask_workers", test_infrastructure_signal_mask_workers);
    run_suite("chrono_handle_lifetime", test_infrastructure_chrono_handle_lifetime);
    run_suite("factory_contract", test_infrastructure_factory_contract);
    run_suite("allocation_failure_contract", test_infrastructure_allocation_failure_contract);
    run_suite("component_lifetime", test_infrastructure_component_lifetime);
    run_suite("policy_identity", test_infrastructure_policy_identity);
    run_suite("metric_creation", test_infrastructure_metric_creation);
    run_suite("lifetime_documentation", test_infrastructure_lifetime_documentation);
    run_suite("application_example_source", test_application_lifecycle_example_source);
    run_suite("cli_settings_example_source", test_cli_settings_example_source);
}
