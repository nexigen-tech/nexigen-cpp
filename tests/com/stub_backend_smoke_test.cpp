// Stub backend seam smoke (change com-transport-backend-seam; spec
// com/transport-backend "Stub backend proves the seam without becoming
// production IPC"). Built only with NEXIGEN_COM_BACKEND=stub.
#include <cstdio>
#include <string>
#include <string_view>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/waitset.hpp>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "stub smoke failed: %s\n", what);
        ++failures;
    }
}

} // namespace

int main() {
    using namespace nexigen::com;

    check(to_string(Error::CreationFailed) == std::string_view{"CreationFailed"},
          "error vocabulary to_string");
    Error parsed = Error::Unknown;
    check(from_string("InvalidArgument", parsed) && parsed == Error::InvalidArgument,
          "error vocabulary from_string");

    auto node = Node::create();
    check(node.has_value(), "stub node_create");
    if (!node.has_value()) {
        return 1;
    }
    check(node->to_string().find("stub") != std::string::npos, "stub node name");

    auto name = ServiceName::create("Nexigen/Stub/Smoke");
    check(name.has_value(), "service-name create");
    check(!ServiceName::create(nullptr).has_value(), "null service-name rejected");
    check(!ServiceName::create("").has_value(), "empty service-name rejected");
    check(!ServiceName::create("iox2://Rejected").has_value(),
          "transport-prefixed service-name rejected");
    if (!name.has_value()) {
        return 1;
    }
    auto copy = *name;
    check(copy == *name, "service-name copy equality");
    check(copy.to_string() == "Nexigen/Stub/Smoke", "service-name to_string");

    struct Pod {
        int value;
    };
    auto publisher = Publisher<Pod>::create(*node, *name);
    check(!publisher.has_value() && publisher.error() == Error::CreationFailed,
          "pub-sub fails closed");
    auto subscriber = Subscriber<Pod>::create(*node, *name);
    check(!subscriber.has_value() && subscriber.error() == Error::CreationFailed,
          "subscriber fails closed");
    auto notifier = EventNotifier::create(*node, *name);
    check(!notifier.has_value() && notifier.error() == Error::CreationFailed,
          "event notifier fails closed");
    auto waitset = WaitSet::create();
    check(!waitset.has_value() && waitset.error() == Error::CreationFailed, "waitset fails closed");
    auto field = Field<int>::create(*node, *name, 7);
    check(!field.has_value() && field.error() == Error::CreationFailed, "field fails closed");
    auto client = Client<Pod, Pod>::create(*node, *name);
    check(!client.has_value() && client.error() == Error::CreationFailed, "client fails closed");
    auto server = Server<Pod, Pod>::create(*node, *name);
    check(!server.has_value() && server.error() == Error::CreationFailed, "server fails closed");
    auto raw = RawSubscriber::create(*name);
    check(!raw.has_value() && raw.error() == Error::CreationFailed, "raw subscriber fails closed");
    check(!query_pub_sub_service_shape(*node, "Nexigen/Stub/Smoke", nullptr, nullptr, nullptr,
                                       nullptr, nullptr, nullptr),
          "service shape query fails closed");

    if (failures != 0) {
        return 1;
    }
    std::printf("stub backend smoke: ok\n");
    return 0;
}
