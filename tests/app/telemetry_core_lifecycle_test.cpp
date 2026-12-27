#include "telemetry_core_test_support.hpp"

void test_infrastructure_handles_survive_shutdown() {
    CountingMetricSink::batches.store(0, std::memory_order_relaxed);
    auto app = make_test_infra<CountingPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    const auto meter = app->meter("survive", "1.0");
    NX_CHECK(meter.has_value());
    const auto counter = (*meter)
                             ->create_counter<metrics::ConcurrencyPolicy::SingleThreaded,
                                              metrics::AccessPolicy::Readable>("ticks");
    NX_CHECK(counter.has_value());
    const auto gauge = (*meter)->create_gauge("level");
    NX_CHECK(gauge.has_value());
    const auto statistics = (*meter)->create_statistics("latency");
    NX_CHECK(statistics.has_value());
    const auto tracer = app->tracer_for("survive");
    NX_CHECK(tracer.has_value());
    const auto metrics_provider = app->metrics();
    const auto tracer_provider = app->tracer();
    NX_CHECK(metrics_provider.has_value());
    NX_CHECK(tracer_provider.has_value());
    if (!all_have_value(counter, gauge, statistics, tracer, metrics_provider, tracer_provider)) {
        return;
    }

    (*counter)->add(3U);
    (*gauge)->set(4);
    (*statistics)->record(1.5);
    const auto logger_handle = app->logger();
    NX_CHECK(logger_handle.has_value());
    (*logger_handle)->info("before shutdown");
    NX_CHECK(app->shutdown().has_value());

    // Every factory is closed after shutdown, but the storage behind issued
    // handles is alive.
    check_post_shutdown_control_plane(*app, metrics_provider, tracer_provider);

    // @scenario app/application#Issued handles survive shutdown
    (*counter)->add(2U);
    NX_CHECK((*counter)->read() == 5U); // recording stays memory-safe and visible
    (*gauge)->set(9);
    NX_CHECK((*gauge)->read() == 9);
    (*statistics)->record(2.5);
    NX_CHECK((*statistics)->read().count == 2U);
    auto span = (*tracer)->start_span("late", tracing::SpanKind::Internal);
    NX_CHECK(!span.active());
    NX_CHECK(span.error() == core::ErrorCode::NotInitialized);
    (*logger_handle)->info("after shutdown");

    // Re-initialization is rejected and the invariant holds for the object.
    const auto reinit = app->initialize(test_settings());
    NX_CHECK(!reinit.has_value() && reinit.error() == core::ErrorCode::NotInitialized);

    // Destruction does not drain again: the metric batch count is stable.
    const std::uint32_t batches_after_shutdown = CountingMetricSink::batches.load();
    app.reset();
    // @scenario app/application#Telemetry storage survives shutdown
    NX_CHECK(CountingMetricSink::batches.load() == batches_after_shutdown);
}

void test_infrastructure_emplace_and_domain_edges() {
    auto no_logger = make_test_infra<NoEmplaceLoggerPolicy>();
    NX_CHECK(no_logger != nullptr);
    if (no_logger) {
        const auto status = no_logger->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_logger->shutdown().has_value());
    }

    auto no_metrics = make_test_infra<NoEmplaceMetricsPolicy>();
    NX_CHECK(no_metrics != nullptr);
    if (no_metrics) {
        const auto status = no_metrics->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_metrics->shutdown().has_value());
    }

    auto no_trace = make_test_infra<NoEmplaceTracePolicy>();
    NX_CHECK(no_trace != nullptr);
    if (no_trace) {
        const auto status = no_trace->initialize(test_settings());
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(no_trace->shutdown().has_value());
    }

    // More required domains than TimeBaseClientConfig can hold fails before
    // any transport attach; one required domain exercises the copy loop.
    auto too_many = make_test_infra<TestPolicy>();
    NX_CHECK(too_many != nullptr);
    if (too_many) {
        app::Settings settings = test_settings();
        settings = settings.with_chrono(settings.chrono().with_required_domains(
            std::vector<std::uint16_t>(9U, chrono::k_monotonic_raw_domain_id)));
        const auto status = too_many->initialize(settings);
        NX_CHECK(!status.has_value());
        if (!status.has_value()) {
            NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(too_many->shutdown().has_value());
    }
    auto one_domain = make_test_infra<TestPolicy>();
    NX_CHECK(one_domain != nullptr);
    if (one_domain) {
        app::Settings settings = test_settings();
        settings = settings.with_chrono(settings.chrono().with_required_domains(
            std::vector<std::uint16_t>(1U, chrono::k_monotonic_raw_domain_id)));
        NX_CHECK(one_domain->initialize(settings).has_value());
        NX_CHECK(one_domain->shutdown().has_value());
    }
}

void test_infrastructure_tracing_quiesce_failure() {
    g_log_lines.clear();
    auto app = make_test_infra<FailingFlushTracePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());
    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
    }
    bool logged = false;
    for (const std::string& line : g_log_lines) {
        if (line.find("tracing quiesce failed") != std::string::npos) {
            logged = true;
        }
    }
    NX_CHECK(logged);
}

void test_watcher_default_report_and_ignored_signal() {
    app::detail::SignalWatcher empty{};
    NX_CHECK(!empty.active());
    NX_CHECK(!empty.thread_ready());
    NX_CHECK(empty.thread_mask() == 0U);
    NX_CHECK(empty.thread_report().requested() == 0U);

    sigset_t previous{};
    sigset_t blocked{};
    ::sigemptyset(&previous);
    ::sigemptyset(&blocked);
    ::sigaddset(&blocked, SIGUSR1);
    ::sigaddset(&blocked, SIGTERM);
    NX_CHECK(::pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);

    struct WatchTarget {
        std::atomic<int> reason{-1};
        void request_stop(app::StopReason value) noexcept {
            reason.store(static_cast<int>(value), std::memory_order_release);
        }
    };
    WatchTarget target{};
    // Both signals are pending before the watcher starts; the lowest-numbered
    // pending signal (SIGUSR1) is drained and ignored, then SIGTERM dispatches.
    NX_CHECK(::kill(::getpid(), SIGUSR1) == 0);
    NX_CHECK(::kill(::getpid(), SIGTERM) == 0);
    app::detail::SignalWatcher watcher{};
    NX_CHECK(
        watcher.start<WatchTarget>(&target, blocked, nexigen::runtime::ThreadSpec{}).has_value());
    for (int spin = 0; spin < 100000 && target.reason.load(std::memory_order_acquire) < 0; ++spin) {
        std::this_thread::yield();
    }
    NX_CHECK(target.reason.load(std::memory_order_acquire) ==
             static_cast<int>(app::StopReason::Sigterm));
    watcher.stop();
    NX_CHECK(!watcher.active());
    // Drain any still-pending test signal so restoring the mask cannot raise it
    // with its default disposition.
    const timespec zero{0, 0};
    while (::sigtimedwait(&blocked, nullptr, &zero) > 0) {}
    NX_CHECK(::pthread_sigmask(SIG_SETMASK, &previous, nullptr) == 0);
}

void test_infrastructure_bootstrap_write_failure() {
    std::fflush(stderr);
    const int full = ::open("/dev/full", O_WRONLY);
    NX_CHECK(full >= 0);
    if (full < 0) {
        return;
    }
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_err >= 0);
    NX_CHECK(::dup2(full, STDERR_FILENO) == STDERR_FILENO);
    static_cast<void>(::close(full));
    {
        auto infra = make_test_infra<TestPolicy>();
        NX_CHECK(infra != nullptr);
        if (infra) {
            app::Settings settings =
                settings_with_chrono_segment("/nexigen-timebase-missing-bootstrap-full");
            NX_CHECK(!infra->initialize(settings).has_value());
            NX_CHECK(infra->shutdown().has_value());
        }
    }
    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    static_cast<void>(::close(saved_err));
}

void test_infrastructure_logs_quiesce_failures() {
    g_log_lines.clear();
    auto app = make_test_infra<FailingMetricSinkPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    // @scenario app/application#Quiescence failures reach the log
    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::SystemError);

    bool logged = false;
    for (const std::string& line : g_log_lines) {
        if (line.find("metrics quiesce failed") != std::string::npos) {
            logged = true;
        }
    }
    NX_CHECK(logged);
}

void test_infrastructure_logger_quiesced_last() {
    SequencedLogger::events.clear();
    auto app = make_test_infra<OrderedQuiescePolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    NX_CHECK(app->initialize(test_settings()).has_value());

    const core::Status status = app->shutdown();
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::SystemError);

    const std::vector<std::string>& events = SequencedLogger::events;
    // @scenario app/application#Logger is quiesced last
    NX_CHECK(!events.empty());
    NX_CHECK(events.back() == "quiesce"); // logger quiesced last

    // The metrics quiescence failure was logged while the logger was still
    // active, i.e. before the final quiesce call.
    bool warning_before_quiesce = false;
    for (std::size_t i = 0; i + 1 < events.size(); ++i) {
        if (events[i].find("metrics quiesce failed") != std::string::npos) {
            warning_before_quiesce = true;
        }
    }
    NX_CHECK(warning_before_quiesce);
}

void test_infrastructure_bootstrap_diagnostics() {
    int pipefd[2]{};
    NX_CHECK(::pipe(pipefd) == 0);
    const int saved_err = ::dup(STDERR_FILENO);
    NX_CHECK(saved_err >= 0);
    NX_CHECK(::dup2(pipefd[1], STDERR_FILENO) == STDERR_FILENO);
    ::close(pipefd[1]);

    {
        auto app = make_test_infra<TestPolicy>();
        NX_CHECK(app != nullptr);
        if (app) {
            app::Settings settings =
                settings_with_chrono_segment("/nexigen-timebase-missing-bootstrap");
            NX_CHECK(!app->initialize(settings).has_value());
            NX_CHECK(app->shutdown().has_value());
        }
    }

    NX_CHECK(::dup2(saved_err, STDERR_FILENO) == STDERR_FILENO);
    ::close(saved_err);
    char buffer[1024]{};
    const ssize_t n = ::read(pipefd[0], buffer, sizeof buffer - 1U);
    ::close(pipefd[0]);
    NX_CHECK(n > 0);
    if (n > 0) {
        // @scenario app/application#Attach failure reaches the bootstrap channel
        NX_CHECK(std::strstr(buffer, "nexigen-bootstrap") != nullptr);
        NX_CHECK(std::strstr(buffer, "source=chrono") != nullptr);
        NX_CHECK(std::strstr(buffer, "kind=degraded") != nullptr);
    }
}

void test_infrastructure_logs_startup_failures() {
    g_log_lines.clear();
    auto app = make_test_infra<FailMetricsPolicy>();
    NX_CHECK(app != nullptr);
    if (!app) {
        return;
    }
    const core::Status status = app->initialize(test_settings());
    NX_CHECK(!status.has_value());
    NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);

    std::size_t chrono_index = std::string::npos;
    std::size_t metrics_index = std::string::npos;
    for (std::size_t i = 0; i < g_log_lines.size(); ++i) {
        if (g_log_lines[i].find("chrono started") != std::string::npos) {
            chrono_index = i;
        }
        if (g_log_lines[i].find("metrics sink") != std::string::npos &&
            g_log_lines[i].find("InvalidArgument") != std::string::npos) {
            metrics_index = i;
        }
    }
    // The time-base client was bound to the logger before the metrics stage
    // ran, which is what makes the startup failure loggable.
    // @scenario app/application#Provider startup failures are logged
    NX_CHECK(chrono_index != std::string::npos);
    NX_CHECK(metrics_index != std::string::npos);
    NX_CHECK(chrono_index < metrics_index);
}
