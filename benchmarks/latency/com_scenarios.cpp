// nexigen latency benchmark — COM-only scenarios.
//
// `com_publish_receive` measures a publish→receive round trip on one iceoryx2
// service; `waitset_try_wait_drain` measures a notify→`try_wait` wake and
// drains every pending activation. Both call the shipped com wrappers as-is and
// fail the run when the transport cannot start (change latency-baseline,
// scenarios 2.2 and 2.5).
#include "scenarios.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unistd.h>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>

#include "clock.hpp"
#include "scenario_support.hpp"

namespace nexigen::latency {

namespace {

constexpr std::uint64_t receive_deadline_ns = 1'000'000'000ULL;

struct alignas(64) Payload {
    std::array<std::byte, 256> bytes{};
};
static_assert(com::concepts::Message<Payload>);

[[nodiscard]] std::string service_name(std::string_view stem) {
    return std::string(stem) + "/" + std::to_string(static_cast<long long>(::getpid()));
}

/// @brief One publish→receive round trip.
[[nodiscard]] bool publish_receive(com::Publisher<Payload>& publisher,
                                   com::Subscriber<Payload>& subscriber, const Payload& payload,
                                   std::uint64_t deadline_ns, std::uint64_t& latency_ns) {
    const std::uint64_t start = raw_monotonic_ns();
    if (!publisher.send_copy(payload).has_value()) {
        return false;
    }
    const std::uint64_t deadline = start + deadline_ns;
    for (;;) {
        auto received = subscriber.receive();
        if (!received.has_value()) {
            return false;
        }
        if (received->has_value()) {
            const std::uint64_t end = raw_monotonic_ns();
            latency_ns = end >= start ? end - start : 0U;
            return true;
        }
        if (raw_monotonic_ns() > deadline) {
            return false;
        }
    }
}

/// @brief One notify→`try_wait` wake, draining every pending activation.
[[nodiscard]] bool notify_and_drain(com::EventNotifier& notifier, com::EventListener& listener,
                                    std::uint64_t deadline_ns, std::uint64_t& latency_ns) {
    const std::uint64_t start = raw_monotonic_ns();
    if (!notifier.notify().has_value()) {
        return false;
    }
    const std::uint64_t deadline = start + deadline_ns;
    for (;;) {
        std::uint64_t activations = 0;
        auto drained = listener.try_wait([&activations](com::EventId /*id*/) { ++activations; });
        if (!drained.has_value()) {
            return false;
        }
        if (*drained > 0U) {
            const std::uint64_t end = raw_monotonic_ns();
            latency_ns = end >= start ? end - start : 0U;
            return true;
        }
        if (raw_monotonic_ns() > deadline) {
            return false;
        }
    }
}

} // namespace

ScenarioOutcome run_com_publish_receive(const RunConfig& config, ScenarioStats& stats) {
    auto node = com::Node::create();
    if (!node.has_value()) {
        return {false, "iceoryx2 node creation failed"};
    }
    const std::string text = service_name("Nexigen/Latency/PubReceive");
    const auto name = com::ServiceName::create(text.c_str());
    if (!name.has_value()) {
        return {false, "service name rejected"};
    }
    auto publisher = com::Publisher<Payload>::create(*node, *name);
    if (!publisher.has_value()) {
        return {false, "publisher creation failed"};
    }
    auto subscriber = com::Subscriber<Payload>::create(*node, *name);
    if (!subscriber.has_value()) {
        return {false, "subscriber creation failed"};
    }

    const Payload payload{};
    return collect_repeats(
        config, stats, [&](std::size_t warmup, std::uint64_t* samples, std::size_t measured) {
            std::uint64_t latency = 0;
            for (std::size_t index = 0; index < warmup; ++index) {
                static_cast<void>(
                    publish_receive(*publisher, *subscriber, payload, 1'000'000ULL, latency));
            }
            for (std::size_t index = 0; index < measured; ++index) {
                if (!publish_receive(*publisher, *subscriber, payload, receive_deadline_ns,
                                     latency)) {
                    return false;
                }
                samples[index] = latency;
            }
            return true;
        });
}

ScenarioOutcome run_waitset_try_wait_drain(const RunConfig& config, ScenarioStats& stats) {
    auto node = com::Node::create();
    if (!node.has_value()) {
        return {false, "iceoryx2 node creation failed"};
    }
    const std::string text = service_name("Nexigen/Latency/WaitSet");
    const auto name = com::ServiceName::create(text.c_str());
    if (!name.has_value()) {
        return {false, "service name rejected"};
    }
    auto listener = com::EventListener::create(*node, *name);
    if (!listener.has_value()) {
        return {false, "event listener creation failed"};
    }
    auto notifier = com::EventNotifier::create(*node, *name);
    if (!notifier.has_value()) {
        return {false, "event notifier creation failed"};
    }

    return collect_repeats(
        config, stats, [&](std::size_t warmup, std::uint64_t* samples, std::size_t measured) {
            std::uint64_t latency = 0;
            for (std::size_t index = 0; index < warmup; ++index) {
                static_cast<void>(notify_and_drain(*notifier, *listener, 1'000'000ULL, latency));
            }
            for (std::size_t index = 0; index < measured; ++index) {
                if (!notify_and_drain(*notifier, *listener, receive_deadline_ns, latency)) {
                    return false;
                }
                samples[index] = latency;
            }
            return true;
        });
}

} // namespace nexigen::latency
