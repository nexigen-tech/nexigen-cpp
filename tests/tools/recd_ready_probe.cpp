// Test-only EM readiness event listener for nexigen-recd readiness tests.
// Opens the per-application state event service, prints "ready", then reports
// every event id observed until the timeout elapses (or the first event when
// `--exit-on-event` is passed).
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>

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
    const auto name = nexigen::com::ServiceName::create(service.data());
    if (!name.has_value()) {
        return 2;
    }
    auto listener = nexigen::com::EventListener::create(*node, *name);
    if (!listener.has_value()) {
        return 2;
    }
    std::printf("ready\n");
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    bool seen = false;
    while (std::chrono::steady_clock::now() < deadline) {
        bool event_now = false;
        const auto collected = listener->try_wait([&](nexigen::com::EventId id) {
            std::printf("event %llu\n", static_cast<unsigned long long>(id.as_value()));
            std::fflush(stdout);
            seen = true;
            event_now = true;
        });
        if (!collected.has_value()) {
            return 1;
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
