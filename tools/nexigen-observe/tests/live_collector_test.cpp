// nexigen-observe — read-only live COM collector mock publisher tests.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <stop_token>
#include <thread>

#include <unistd.h>

#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/observe/live_collector.hpp>
#include <nexigen/observe/live_model.hpp>
#include <nexigen/observe/observe_config.hpp>
#include <nexigen/observe/observe_log.hpp>

namespace observe = nexigen::observe;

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

nexigen::exec::SuiteStatusSnapshot snapshot(std::uint64_t seq) {
    nexigen::exec::SuiteStatusSnapshot snap{};
    snap.version = nexigen::exec::kSuiteStatusVersion;
    snap.app_count = 1;
    snap.set_run_id("obs-live-test");
    snap.pid = 1234;
    snap.start_ticks = 99;
    snap.heartbeat_seq = seq;
    snap.mono_ns = 1000000000ULL;
    snap.suite_state = nexigen::exec::SuiteState::Running;
    snap.apps[0].set_app("app1");
    snap.apps[0].set_instance("app1");
    snap.apps[0].pid = 1234;
    snap.apps[0].start_ticks = 99;
    snap.apps[0].state = nexigen::contracts::AppState::Running;
    snap.apps[0].phase = nexigen::contracts::ApplicationPhase::Running;
    snap.apps[0].set_phase_reported(true);
    return snap;
}
} // namespace

int main() {
    // @scenario observe/live-data#Late subscriber gets the latest snapshot
    // @scenario observe/live-data#Companion event updates status without polling
    const std::string run_id = "obs-live-" + std::to_string(::getpid());
    const std::string service_name = "Nexigen/" + run_id + "/EM/Status";
    {
        auto publisher_node = nexigen::com::Node::create();
        NX_CHECK(publisher_node.has_value());
        if (!publisher_node.has_value()) {
            return 1;
        }
        auto service = nexigen::com::ServiceName::create(service_name.c_str());
        NX_CHECK(service.has_value());
        if (!service.has_value()) {
            return 1;
        }
        auto field = nexigen::com::Field<nexigen::exec::SuiteStatusSnapshot>::create(
            *publisher_node, *service, snapshot(7));
        NX_CHECK(field.has_value());
        if (!field.has_value()) {
            return 1;
        }
        const std::filesystem::path root =
            std::filesystem::temp_directory_path() / "nexigen-observe-collector-test";
        std::error_code code;
        std::filesystem::remove_all(root, code);
        std::filesystem::create_directories(root / "run", code);
        observe::ObserveConfig config{};
        config.logging.directory = (root / "logs").string();
        config.run_dir = (root / "run").string();
        observe::LiveModel model(config);
        observe::ObserveLog log;
        std::string error;
        NX_CHECK(log.initialize(config.logging, config.threads, "", "", false, error).has_value());
        observe::LiveCollector collector(config, model, log, run_id);
        NX_CHECK(collector.initialize(error).has_value());
        NX_CHECK(collector.com_initialized());
        NX_CHECK(collector.open_status_channels() >= 1U);
        collector.poll_once(1000000000ULL);
        NX_CHECK(model.em_present());
        NX_CHECK(model.em_snapshot().heartbeat_seq == 7U);
        NX_CHECK(model.em_snapshot().app_count == 1U);
        NX_CHECK(field->set(snapshot(8)).has_value());
        collector.poll_once(1100000000ULL);
        NX_CHECK(model.em_snapshot().heartbeat_seq == 8U);
        std::stop_source stop;
        std::thread runner([&]() { collector.run(stop.get_token()); });
        NX_CHECK(field->set(snapshot(9)).has_value());
        bool woke = false;
        for (int i = 0; i < 40; ++i) {
            if (model.em_snapshot().heartbeat_seq == 9U) {
                woke = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        stop.request_stop();
        runner.join();
        NX_CHECK(woke);
        std::filesystem::remove_all(root, code);
    }
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_live_collector_tests: %d/%d checks failed\n", g_failures,
                     g_checks);
        return 1;
    }
    std::printf("observe_live_collector_tests: %d checks passed\n", g_checks);
    return 0;
}
