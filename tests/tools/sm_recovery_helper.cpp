// Test-only PHM-side recovery notifier for nexigen-sm (change
// raise-aggregate-coverage, task 5.2): publishes one RecoveryNotification and
// prints the acknowledgement the State Manager returns.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <thread>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/contracts/recovery_ack.hpp>
#include <nexigen/contracts/recovery_notification.hpp>

namespace com = nexigen::com;
namespace contracts = nexigen::contracts;

namespace {

using Acks = com::Subscriber<nexigen::contracts::RecoveryAck>;
using Notifications = com::Publisher<nexigen::contracts::RecoveryNotification>;

bool publish_notification(Notifications& notifier, com::EventNotifier& event,
                          std::string_view group, std::uint64_t request_id) {
    nexigen::contracts::RecoveryNotification notification{};
    notification.request_id = request_id;
    std::snprintf(notification.function_group, sizeof(notification.function_group), "%.*s",
                  static_cast<int>(group.size()), group.data());
    auto loaned = notifier.loan_uninit();
    if (!loaned) {
        return false;
    }
    auto sample = loaned->write_payload(notification);
    return notifier.send(std::move(sample)).has_value() && event.notify().has_value();
}

int print_ack(Acks& acks, std::uint64_t request_id) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (std::chrono::steady_clock::now() < deadline) {
        auto received = acks.receive();
        if (received.has_value() && received->has_value()) {
            const nexigen::contracts::RecoveryAck ack = (*received)->payload();
            if (ack.request_id != request_id) {
                continue;
            }
            std::printf("outcome=%s reason=%s\n",
                        std::string(nexigen::contracts::to_string(ack.outcome)).c_str(),
                        std::string(nexigen::contracts::to_string(ack.reason)).c_str());
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    std::fprintf(stderr, "no acknowledgement\n");
    return 1;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: sm_recovery_helper <group> <request_id>\n");
        return 2;
    }
    const std::string_view group = argv[1];
    const auto request_id = static_cast<std::uint64_t>(std::strtoull(argv[2], nullptr, 10));

    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    auto scope = com::run_scope_from_env_if_present();
    if (!scope.has_value()) {
        std::fprintf(stderr, "invalid NEXIGEN_RUN_ID\n");
        return 2;
    }
    std::string recovery_service = "Nexigen/SM/Recovery";
    std::string recovery_event_service = "Nexigen/SM/RecoveryEvent";
    std::string ack_service = "Nexigen/SM/RecoveryAck";
    if (scope->has_value()) {
        auto r = (*scope)->channel("SM/Recovery");
        auto e = (*scope)->channel("SM/RecoveryEvent");
        auto a = (*scope)->channel("SM/RecoveryAck");
        if (!r.has_value() || !e.has_value() || !a.has_value()) {
            std::fprintf(stderr, "service name rejected\n");
            return 2;
        }
        recovery_service = *r;
        recovery_event_service = *e;
        ack_service = *a;
    }
    const auto channel = com::ServiceName::create(recovery_service.c_str());
    const auto event = com::ServiceName::create(recovery_event_service.c_str());
    const auto ack_channel = com::ServiceName::create(ack_service.c_str());
    if (!channel || !event || !ack_channel) {
        std::fprintf(stderr, "service name rejected\n");
        return 2;
    }
    auto notifier = Notifications::create(*node, *channel);
    auto event_notifier = com::EventNotifier::create(*node, *event);
    auto ack_subscriber = Acks::create(*node, *ack_channel);
    if (!notifier || !event_notifier || !ack_subscriber) {
        std::fprintf(stderr, "channel creation failed\n");
        return 2;
    }
    if (!publish_notification(*notifier, *event_notifier, group, request_id)) {
        std::fprintf(stderr, "publish failed\n");
        return 2;
    }
    return print_ack(*ack_subscriber, request_id);
}
