// Test-only EM readiness listener for nexigen-recd readiness tests.
// Opens the per-application phase publisher service, prints "ready", then
// reports every observed phase until the timeout elapses (or the first event
// when `--exit-on-event` is passed). Running prints `event 0` to preserve the
// event-pattern numeric readiness contract.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/contracts/application_lifecycle_event.hpp>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: recd_ready_probe <service> <timeout_ms> [--exit-on-event]\n");
        return 2;
    }
    const std::string_view service = argv[1];
    const auto timeout_ms = std::strtoll(argv[2], nullptr, 10);
    if (timeout_ms <= 0) {
        return 2;
    }
    const bool exit_on_event = argc > 3 && std::string_view(argv[3]) == "--exit-on-event";

    auto node = nexigen::com::Node::create();
    if (!node.has_value()) {
        return 2;
    }
    const auto name = nexigen::com::ServiceName::create(std::string(service).c_str());
    if (!name.has_value()) {
        return 2;
    }
    auto subscriber =
        nexigen::com::Subscriber<nexigen::contracts::ApplicationLifecycleEvent>::create(*node,
                                                                                        *name);
    if (!subscriber.has_value()) {
        return 2;
    }
    std::printf("ready\n");
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    bool seen = false;
    while (std::chrono::steady_clock::now() < deadline) {
        bool event_now = false;
        for (;;) {
            auto received = subscriber->receive();
            if (!received.has_value() || !received->has_value()) {
                break;
            }
            const auto phase = (*received)->payload().phase;
            if (phase == nexigen::contracts::ApplicationPhase::Running) {
                std::printf("event 0\n");
                std::fflush(stdout);
                seen = true;
                event_now = true;
            }
        }
        if (seen && exit_on_event) {
            break;
        }
        if (!event_now) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    return 0;
}
