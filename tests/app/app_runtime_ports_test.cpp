#include "app_runtime_test_support.hpp"

template <class T>
std::optional<com::EventProducer<T>>
make_event_producer(com::Node& node, const std::string& service, const char* tag) {
    auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        return std::nullopt;
    }
    auto channel = com::EventChannel<T>::create(node, *name);
    if (!channel) {
        return std::nullopt;
    }
    auto producer = channel->producer(tag);
    if (!producer) {
        return std::nullopt;
    }
    return std::optional<com::EventProducer<T>>{std::move(*producer)};
}

void send_runtime_input_once(const std::string& in_service) {
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    auto node = com::Node::create();
    auto name = com::ServiceName::create(in_service.c_str());
    if (!node || !name) {
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name);
    if (!channel) {
        return;
    }
    auto producer = channel->producer("TEST");
    if (!producer) {
        return;
    }
    static_cast<void>(producer->publish_now(RuntimeSignal{42U, 3.5}, 0x1001U));
    std::this_thread::sleep_for(std::chrono::milliseconds{200});
    static_cast<void>(::kill(::getpid(), SIGTERM));
}

bool observe_runtime_output(
    com::Result<com::Subscriber<RuntimeSignal, com::EventHeader>>& subscriber) {
    if (!subscriber) {
        return false;
    }
    for (int attempt = 0; attempt < 20; ++attempt) {
        auto got = subscriber->receive();
        if (got && got->has_value()) {
            NX_CHECK((**got).payload().sequence == 42U);
            NX_CHECK((**got).payload().value == 7.0);
            // @scenario app/runtime#Manifest identity is accepted
            // @scenario app/runtime#Output carries the application identity
            NX_CHECK((**got).user_header().app_id_text() == "IO_TEST");
            NX_CHECK((**got).user_header().event_code == 0x2001U);
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    return false;
}

void test_app_input_and_output() {
    auto argv = args({"--app-id", "IO_TEST"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-io",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }

    const std::string in_service = unique_service("in");
    const std::string out_service = unique_service("out");
    std::atomic<std::uint64_t> received{0};
    auto* output = app->publish<RuntimeSignal>(out_service);
    NX_CHECK(output != nullptr);
    auto subscriber_node = com::Node::create();
    auto output_name = com::ServiceName::create(out_service.c_str());
    NX_CHECK(subscriber_node.has_value());
    NX_CHECK(output_name.has_value());
    com::ChannelConfig subscribe_config{};
    auto output_subscriber =
        subscriber_node && output_name
            ? com::Subscriber<RuntimeSignal, com::EventHeader>::create(
                  *subscriber_node, *output_name, subscribe_config.publish_subscribe_options())
            : com::Result<com::Subscriber<RuntimeSignal, com::EventHeader>>{
                  std::unexpected(com::Error::Unknown)};
    NX_CHECK(output_subscriber.has_value());
    if (!output_subscriber.has_value()) {
        std::fprintf(stderr, "output subscriber: %s\n",
                     std::string(com::to_string(output_subscriber.error())).c_str());
    }
    std::atomic<std::uint32_t> input_code{0};
    std::thread::id input_thread{};
    const bool subscribed = app->subscribe<RuntimeSignal>(
        in_service, [&](const com::EventHeader& header, const RuntimeSignal& signal) {
            input_thread = std::this_thread::get_id();
            received.store(signal.sequence + 1U, std::memory_order_release);
            input_code.store(header.event_code, std::memory_order_release);
            if (output != nullptr) {
                static_cast<void>(output->publish_now(
                    RuntimeSignal{signal.sequence, signal.value * 2.0}, 0x2001U));
            }
        });
    NX_CHECK(subscribed);

    std::jthread sender{[&in_service] { send_runtime_input_once(in_service); }};

    const auto reason = app->run();
    NX_CHECK(reason.has_value());
    // @scenario app/runtime#Input is delivered to the callback
    NX_CHECK(received.load(std::memory_order_acquire) == 43U);
    NX_CHECK(input_code.load(std::memory_order_acquire) == 0x1001U);
    NX_CHECK(input_thread == std::this_thread::get_id());
    NX_CHECK(observe_runtime_output(output_subscriber));
    NX_CHECK(app->shutdown().has_value());
    sender.join();
}

void test_app_counter_capacity_gate() {
    const std::string dir = "/tmp/opencode/app-runtime-counter-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_counters":7})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "CGATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-counter",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        std::error_code cleanup_error;
        std::filesystem::remove_all(dir, cleanup_error);
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->counter("filler") != nullptr);
    auto* signals = app->counter("signals_processed");
    // @scenario app/runtime#Failed counter blocks run
    NX_CHECK(signals == nullptr);
    if (signals == nullptr) {
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        bool named = false;
        for (const auto& diagnostic : app->diagnostics()) {
            named = named || diagnostic.field == "signals_processed";
        }
        // @scenario app/runtime#Diagnostics are inspectable
        NX_CHECK(named);
    }
    NX_CHECK(app->shutdown().has_value());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

/// Gauge and histogram capacity gates fail like the counter gate: the handle
/// is null, the diagnostic names it, and run() refuses to start.
void test_app_gauge_histogram_capacity_gates() {
    const auto run_gate = [&](const char* tag, const char* metrics, bool gauge_case) {
        const std::string dir =
            "/tmp/opencode/app-runtime-" + std::string(tag) + "-" + std::to_string(::getpid());
        write_settings_directory(dir, metrics);
        auto argv = args({"--settings", dir.c_str(), "--app-id", gauge_case ? "GGATE" : "HGATE"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), tag,
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (!created.has_value() || !*created) {
            std::error_code cleanup_error;
            std::filesystem::remove_all(dir, cleanup_error);
            return;
        }
        auto app = std::move(*created);
        const double bounds[] = {1.0, 2.0};
        void* first = gauge_case ? static_cast<void*>(app->gauge("first"))
                                 : static_cast<void*>(app->histogram("first", bounds));
        NX_CHECK(first != nullptr);
        void* handle = gauge_case ? static_cast<void*>(app->gauge("value"))
                                  : static_cast<void*>(app->histogram("latency", bounds));
        NX_CHECK(handle == nullptr);
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        bool named = false;
        for (const auto& diagnostic : app->diagnostics()) {
            named = named || diagnostic.field == (gauge_case ? "value" : "latency");
        }
        NX_CHECK(named);
        NX_CHECK(app->shutdown().has_value());
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    };
    run_gate("gauge-gate", R"({"max_gauges":1})", true);
    run_gate("histogram-gate", R"({"max_explicit_histograms":1})", false);
}

/// An unusable metrics capacity configuration is rejected at create time.
void test_app_invalid_metrics_capacity() {
    const std::string dir = "/tmp/opencode/app-runtime-nometer-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_meters":0})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "NOMETER"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-nometer",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(!created.has_value());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_external_base_missing() {
    const std::string dir = "/tmp/opencode/app-runtime-external-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    const std::string segment =
        "/nexigen-app-runtime-missing-" + std::to_string(static_cast<long>(::getpid()));
    write_text(dir + "/chrono.json",
               std::string(R"({"segment_name":")") + segment + std::string(R"("})"));
    auto argv = args({"--settings", dir.c_str(), "--app-id", "EXT"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-external",
                                   app::TimeBaseMode::External);
    // @scenario app/runtime#Missing external base fails
    NX_CHECK(!created.has_value());
    if (!created.has_value()) {
        NX_CHECK(created.error() == core::ErrorCode::NotFound);
    }
    NX_CHECK(!chrono::TimeBaseClock::attached());
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_sighup() {
    auto argv = args({"--app-id", "SIGHUP"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-hup",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        static_cast<void>(::kill(::getpid(), SIGHUP));
    }};
    const auto reason = app->run();
    // @scenario app/runtime#SIGHUP drains and exits cleanly
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sighup);
        NX_CHECK(app::exit_code(*reason) == 0);
    }
    NX_CHECK(app->shutdown().has_value());
    stopper.join();
}

void test_app_multiple_subscriptions() {
    auto argv = args({"--app-id", "SECOND"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-second",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("first"), [](const RuntimeSignal&) {}));
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("second"), [](const RuntimeSignal&) {}));
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const auto reason = app->run();
    // @scenario app/runtime#Idle input still observes stop
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    NX_CHECK(app->shutdown().has_value());
    stopper.join();
}

void test_app_multiple_subscription_dispatch() {
    auto argv = args({"--app-id", "MULTI"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-multi",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string first_service = unique_service("multi-first");
    const std::string second_service = unique_service("multi-second");
    std::atomic<std::uint64_t> first_value{0};
    std::atomic<std::uint64_t> second_value{0};
    std::thread::id first_thread{};
    std::thread::id second_thread{};
    // @scenario app/runtime#Multiple subscriptions are accepted
    NX_CHECK(app->subscribe<RuntimeSignal>(first_service, [&](const RuntimeSignal& signal) {
        first_thread = std::this_thread::get_id();
        first_value.store(signal.sequence + 1U, std::memory_order_release);
    }));
    NX_CHECK(app->subscribe<OtherSignal>(second_service, [&](const OtherSignal& signal) {
        second_thread = std::this_thread::get_id();
        second_value.store(signal.sequence + 2U, std::memory_order_release);
    }));

    std::jthread sender{[&] {
        auto node = com::Node::create();
        if (!node) {
            static_cast<void>(::kill(::getpid(), SIGTERM));
            return;
        }
        auto first_producer = make_event_producer<RuntimeSignal>(*node, first_service, "MUL1");
        auto second_producer = make_event_producer<OtherSignal>(*node, second_service, "MUL2");
        if (!first_producer || !second_producer) {
            static_cast<void>(::kill(::getpid(), SIGTERM));
            return;
        }
        for (int attempt = 0; attempt < 5000; ++attempt) {
            if (first_value.load(std::memory_order_acquire) == 0U) {
                static_cast<void>(first_producer->publish_now(RuntimeSignal{41U, 3.5}, 0x4001U));
            }
            if (second_value.load(std::memory_order_acquire) == 0U) {
                static_cast<void>(second_producer->publish_now(OtherSignal{7U}, 0x4002U));
            }
            if (first_value.load(std::memory_order_acquire) != 0U &&
                second_value.load(std::memory_order_acquire) != 0U) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};

    const auto reason = app->run();
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    sender.join();
    NX_CHECK(first_value.load(std::memory_order_acquire) == 42U);
    NX_CHECK(second_value.load(std::memory_order_acquire) == 9U);
    // @scenario app/runtime#Callback work stays on the run thread
    NX_CHECK(first_thread == std::this_thread::get_id());
    NX_CHECK(second_thread == std::this_thread::get_id());
    NX_CHECK(app->shutdown().has_value());
}

void test_app_subscription_limits() {
    auto argv = args({"--app-id", "LIMIT"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-limit",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("limit0"), [](const RuntimeSignal&) {}));
    NX_CHECK(app->subscribe<OtherSignal>(unique_service("other"), [](const OtherSignal&) {}));
    for (std::size_t i = 2; i < TestApp::max_subscriptions; ++i) {
        NX_CHECK(app->subscribe<RuntimeSignal>(unique_service("limit" + std::to_string(i)),
                                               [](const RuntimeSignal&) {}));
    }
    // @scenario app/runtime#Seventeenth subscription is rejected
    NX_CHECK(
        !app->subscribe<RuntimeSignal>(unique_service("limit16"), [](const RuntimeSignal&) {}));
    bool limit_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        limit_named = limit_named || diagnostic.field.find("limit16") != std::string::npos;
    }
    NX_CHECK(limit_named);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_output_config_and_loss_overload() {
    auto argv = args({"--app-id", "OUTCFG"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-outcfg",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig valid{};
    valid.max_publishers = 2U;
    const std::string service = unique_service("outcfg");
    NX_CHECK(app->publish<RuntimeSignal>(service, valid) != nullptr);
    auto service_name = com::ServiceName::create(service.c_str());
    NX_CHECK(service_name.has_value());
    if (service_name.has_value()) {
        auto second_channel =
            com::EventChannel<RuntimeSignal>::create(app->node(), *service_name, valid);
        NX_CHECK(second_channel.has_value());
        if (second_channel.has_value()) {
            auto second_producer = second_channel->producer("SECOND");
            // @scenario app/runtime#Output channel uses explicit limits
            NX_CHECK(second_producer.has_value());
        }
    }
    com::ChannelConfig invalid{};
    invalid.queue_size = 0U;
    // @scenario app/runtime#Invalid output configuration is diagnosed
    NX_CHECK(app->publish<RuntimeSignal>(unique_service("badcfg"), invalid) == nullptr);
    NX_CHECK(!app->diagnostics().empty());
    bool badcfg_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        badcfg_named = badcfg_named || diagnostic.field.find("badcfg") != std::string::npos;
    }
    NX_CHECK(badcfg_named);
    NX_CHECK(app->subscribe<RuntimeSignal>(
        unique_service("loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    NX_CHECK(app->shutdown().has_value());
}

void test_app_subscribe_with_config_overloads() {
    auto argv = args({"--app-id", "CFGSUB"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cfgsub",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_publishers = 2U;
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-payload"), [](const RuntimeSignal&) {}, config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-header"), [](const com::EventHeader&, const RuntimeSignal&) {},
        config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {},
        config));
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-loss-header"), [](const com::EventHeader&, const RuntimeSignal&) {},
        [](const com::LossInfo&) {}, config));
    // Invalid names and channel limits take the diagnostic paths.
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>("", [](const RuntimeSignal&) {}, config));
    NX_CHECK(app->publish<RuntimeSignal>("") == nullptr);
    NX_CHECK(app->publish<RuntimeSignal>("", com::ChannelConfig{}) == nullptr);
    NX_CHECK(!app->subscribe<RuntimeSignal>(
        "", [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    com::ChannelConfig invalid{};
    invalid.queue_size = 0U;
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-bad"), [](const RuntimeSignal&) {}, invalid));
    // Fill the subscription table, then both overloads reject the 17th.
    for (std::size_t i = 4U; i < TestApp::max_subscriptions; ++i) {
        NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
            unique_service("cfg-fill" + std::to_string(i)), [](const RuntimeSignal&) {}, config));
    }
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-over"), [](const RuntimeSignal&) {}, config));
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        unique_service("cfg-over-loss"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {},
        config));
    NX_CHECK(!app->subscribe<RuntimeSignal>(
        unique_service("plain-over"), [](const RuntimeSignal&) {}, [](const com::LossInfo&) {}));
    NX_CHECK(!app->diagnostics().empty());
    NX_CHECK(app->shutdown().has_value());
}

void test_app_meter_capacity_gates() {
    const std::string dir = "/tmp/opencode/app-runtime-meter-gate-" + std::to_string(::getpid());
    write_settings_directory(dir, R"({"max_meters":1})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "METERGATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-meter",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (created.has_value() && *created) {
        auto app = std::move(*created);
        // The logging meter consumed the single slot during TelemetryCore
        // initialization, so every app instrument records the meter failure.
        NX_CHECK(app->counter("late_counter") == nullptr);
        NX_CHECK(app->gauge("late_gauge") == nullptr);
        const std::array<double, 1> bounds{1.0};
        NX_CHECK(app->histogram("late_histogram", bounds) == nullptr);
        NX_CHECK(!app->diagnostics().empty());
        const auto reason = app->run();
        NX_CHECK(!reason.has_value());
        if (!reason.has_value()) {
            NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
        }
        NX_CHECK(app->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_explicit_loss_callback() {
    auto argv = args({"--app-id", "LOSSIO"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-loss",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    const std::string service = unique_service("loss-explicit");
    std::atomic<std::uint64_t> lost{0};
    std::atomic<std::uint64_t> events{0};
    std::thread::id loss_thread{};
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        service,
        [&events](const RuntimeSignal&) { events.fetch_add(1U, std::memory_order_relaxed); },
        [&lost, &loss_thread](const com::LossInfo& info) {
            loss_thread = std::this_thread::get_id();
            lost.fetch_add(info.lost_count, std::memory_order_relaxed);
        },
        config));

    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    if (!node || !name) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto producer = channel->producer("LOSS");
    NX_CHECK(producer.has_value());
    if (!producer) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }

    // Establish the subscriber with one event, then overflow the four-slot
    // queue with six events in the next tick; the following drain invokes the
    // explicit loss callback with the two dropped events.
    int stage = 0;
    const auto reason = app->run([&] {
        if (stage == 0) {
            NX_CHECK(producer->publish_now(RuntimeSignal{0U, 0.0}, 0x3001U).has_value());
            stage = 1;
            return true;
        }
        if (stage == 1) {
            if (events.load(std::memory_order_relaxed) == 0U) {
                return true;
            }
            for (std::uint64_t sequence = 1U; sequence <= 6U; ++sequence) {
                NX_CHECK(producer
                             ->publish_now(RuntimeSignal{sequence, static_cast<double>(sequence)},
                                           0x3001U)
                             .has_value());
            }
            stage = 2;
            return true;
        }
        return false;
    });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Requested);
    }
    NX_CHECK(stage == 2);
    // @scenario app/runtime#Loss callback receives transport loss
    NX_CHECK(lost.load(std::memory_order_relaxed) == 2U);
    NX_CHECK(loss_thread == std::this_thread::get_id());
    NX_CHECK(events.load(std::memory_order_relaxed) == 5U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_default_loss_callback() {
    auto argv = args({"--app-id", "LOSSDEF"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-lossdef",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 0U;
    const std::string service = unique_service("loss-default");
    std::atomic<std::uint64_t> events{0};
    NX_CHECK(app->subscribe_with_config<RuntimeSignal>(
        service,
        [&events](const RuntimeSignal&) { events.fetch_add(1U, std::memory_order_relaxed); },
        config));

    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    if (!node || !name) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
    NX_CHECK(channel.has_value());
    if (!channel) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }
    auto producer = channel->producer("LOSS");
    NX_CHECK(producer.has_value());
    if (!producer) {
        NX_CHECK(app->shutdown().has_value());
        return;
    }

    // Same overflow through the default logger-backed loss callback.
    int stage = 0;
    const auto reason = app->run([&] {
        if (stage == 0) {
            NX_CHECK(producer->publish_now(RuntimeSignal{0U, 0.0}, 0x3002U).has_value());
            stage = 1;
            return true;
        }
        if (stage == 1) {
            if (events.load(std::memory_order_relaxed) == 0U) {
                return true;
            }
            for (std::uint64_t sequence = 1U; sequence <= 6U; ++sequence) {
                NX_CHECK(producer
                             ->publish_now(RuntimeSignal{sequence, static_cast<double>(sequence)},
                                           0x3002U)
                             .has_value());
            }
            stage = 2;
            return true;
        }
        return false;
    });
    NX_CHECK(reason.has_value());
    NX_CHECK(stage == 2);
    NX_CHECK(events.load(std::memory_order_relaxed) == 5U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_consumer_create_failure() {
    auto argv = args({"--app-id", "SUBCREATE"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-subcreate",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string service = unique_service("sub-create-fail");
    auto node = com::Node::create();
    auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(node.has_value() && name.has_value());
    com::ChannelConfig config{};
    config.max_consumers = 1U;
    config.max_publishers = 1U;
    config.queue_size = 4U;
    config.history_size = 0U;
    std::optional<com::EventChannel<RuntimeSignal>> other_channel{};
    std::optional<com::EventProducer<RuntimeSignal>> other_producer{};
    std::optional<com::EventListener> existing_listener{};
    if (node && name) {
        auto channel = com::EventChannel<RuntimeSignal>::create(*node, *name, config);
        NX_CHECK(channel.has_value());
        if (channel) {
            other_channel.emplace(std::move(*channel));
            auto producer = other_channel->producer("OTHER");
            NX_CHECK(producer.has_value());
            if (producer.has_value()) {
                other_producer.emplace(std::move(*producer));
            }
        }
        auto listener = com::EventListener::create(*node, *name, config.event_options());
        NX_CHECK(listener.has_value());
        if (listener.has_value()) {
            existing_listener.emplace(std::move(*listener));
        }
    }
    std::atomic<std::uint64_t> callbacks{0};
    // @scenario app/runtime#Failed subscription blocks run
    NX_CHECK(!app->subscribe_with_config<RuntimeSignal>(
        service, [&callbacks](const RuntimeSignal&) { callbacks.fetch_add(1U); }, config));
    NX_CHECK(!app->diagnostics().empty());
    bool service_named = false;
    for (const auto& diagnostic : app->diagnostics()) {
        service_named = service_named || diagnostic.field == service;
    }
    NX_CHECK(service_named);
    const auto reason = app->run();
    NX_CHECK(!reason.has_value());
    if (!reason.has_value()) {
        NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(callbacks.load() == 0U);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_after_shutdown_and_type_mismatch() {
    {
        auto argv = args({"--app-id", "DONE1"});
        auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-done",
                                       app::TimeBaseMode::Embedded);
        NX_CHECK(created.has_value());
        if (!created.has_value() || !*created) {
            return;
        }
        auto app = std::move(*created);
        NX_CHECK(app->shutdown().has_value());
        NX_CHECK(!app->run().has_value());
        NX_CHECK(!app->run([] {}).has_value());
        NX_CHECK(!app->logger().has_value());
        NX_CHECK(app->logger().error() == core::ErrorCode::NotInitialized);
        NX_CHECK(app->shutdown().has_value());
    }
}

void test_app_diagnostic_gate() {
    auto argv = args({"--app-id", "DIAG"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-diag",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    auto app = std::move(*created);
    if (!app) {
        return;
    }
    NX_CHECK(!app->subscribe<RuntimeSignal>("", [](const RuntimeSignal&) {}));
    NX_CHECK(app->counter("") == nullptr);
    NX_CHECK(app->gauge("") == nullptr);
    const std::array<double, 1> bounds{1.0};
    NX_CHECK(app->histogram("", bounds) == nullptr);
    const auto reason = app->run();
    NX_CHECK(!reason.has_value());
    if (!reason.has_value()) {
        NX_CHECK(reason.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!app->diagnostics().empty());
    NX_CHECK(!app->to_string().empty());
    NX_CHECK(app->to_string().find("diagnostics=") != std::string::npos);
    const auto cyclic = app->run([] { return false; });
    NX_CHECK(!cyclic.has_value());
    if (!cyclic.has_value()) {
        NX_CHECK(cyclic.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(app->shutdown().has_value());
}

void test_app_cyclic_run_tick() {
    auto argv = args({"--app-id", "CYCLIC"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cyclic",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    int ticks = 0;
    // @scenario app/runtime#Cyclic tick runs each iteration
    const auto reason = app->run([&ticks]() {
        ++ticks;
        return ticks < 3;
    });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Requested);
    }
    NX_CHECK(ticks == 3);
    NX_CHECK(app->shutdown().has_value());
}

void test_app_cyclic_run_time_base_lost() {
    const std::string segment_name =
        "/nexigen-app-runtime-cyclic-lost-" + std::to_string(static_cast<long>(::getpid()));
    auto created = chrono::time_base_access::TimeBaseSegment::create(segment_name, 0x5255U);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        return;
    }
    chrono::time_base_access::TimeBaseSegment segment = std::move(*created);
    chrono::TimeBaseBlock block{};
    block.status = chrono::TimeBaseStatus::Ready;
    block.boot_token = 0x5255U;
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
    chrono::time_base_access::TimeBaseWriter{*segment.block()}.publish(block, 1U);

    const std::string dir = "/tmp/opencode/app-runtime-cyclic-lost-" + std::to_string(::getpid());
    write_settings_directory(dir, "{}");
    write_text(dir + "/chrono.json", std::string(R"({"segment_name":")") + segment_name +
                                         R"(","stale_after_ns":1,"holdover_ns":2})");
    auto argv = args({"--settings", dir.c_str(), "--app-id", "TBLOST"});
    auto app_created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                       "runtime-cyclic-lost", app::TimeBaseMode::External);
    NX_CHECK(app_created.has_value());
    if (app_created.has_value() && *app_created) {
        auto app = std::move(*app_created);
        int ticks = 0;
        const auto reason = app->run([&ticks] { ++ticks; });
        // @scenario app/runtime#Cyclic tick observes stop and time base
        NX_CHECK(reason.has_value());
        if (reason.has_value()) {
            NX_CHECK(*reason == app::StopReason::TimeBaseLost);
        }
        NX_CHECK(ticks == 0);
        NX_CHECK(app->shutdown().has_value());
    }
    std::error_code error;
    std::filesystem::remove_all(dir, error);
}

void test_app_cyclic_run_subscriptions() {
    auto argv = args({"--app-id", "CYCLIO"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(), "runtime-cyclio",
                                   app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    const std::string in_service = unique_service("cyclic-in");
    std::atomic<std::uint64_t> received{0};
    std::atomic<std::uint64_t> ticks{0};
    NX_CHECK(app->subscribe<RuntimeSignal>(in_service, [&received](const RuntimeSignal& signal) {
        received.store(signal.sequence + 1U, std::memory_order_release);
    }));
    std::jthread sender{[&in_service] { send_runtime_input_once(in_service); }};
    const auto reason = app->run([&ticks] { ticks.fetch_add(1U, std::memory_order_relaxed); });
    NX_CHECK(reason.has_value());
    if (reason.has_value()) {
        NX_CHECK(*reason == app::StopReason::Sigterm);
    }
    // @scenario app/runtime#Cyclic tick still dispatches subscriptions
    NX_CHECK(received.load(std::memory_order_acquire) == 43U);
    NX_CHECK(ticks.load(std::memory_order_relaxed) > 0U);
    NX_CHECK(app->shutdown().has_value());
    sender.join();
}
