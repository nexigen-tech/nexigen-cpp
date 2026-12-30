// Packaging smoke test (change com-transport-backend-seam): consume the
// installed transport-neutral nexigen::com facade and link the selected
// packaged backend. In the stub package the transport operations fail closed
// with a structured nexigen::com::Error.
#include <cstdio>
#include <string>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace {

struct SeamPayload {
    int value;
};

} // namespace

int main() {
    namespace com = nexigen::com;

    if (com::to_string(com::Error::CreationFailed) != "CreationFailed") {
        std::fputs("com error vocabulary mismatch\n", stderr);
        return 1;
    }
    auto node = com::Node::create();
    if (!node.has_value()) {
        std::fputs("com Node::create failed\n", stderr);
        return 1;
    }
    auto name = com::ServiceName::create("Nexigen/Seam/Consumer");
    if (!name.has_value()) {
        std::fputs("com ServiceName::create failed\n", stderr);
        return 1;
    }
    auto copy = *name;
    if (!(copy == *name) || copy.to_string() != "Nexigen/Seam/Consumer") {
        std::fputs("com ServiceName copy/equality mismatch\n", stderr);
        return 1;
    }
#ifdef NEXIGEN_CONSUMER_EXPECT_STUB
    auto publisher = com::Publisher<SeamPayload>::create(*node, *name);
    if (publisher.has_value() || publisher.error() != com::Error::CreationFailed) {
        std::fputs("stub backend did not fail closed\n", stderr);
        return 1;
    }
    std::puts("installed com seam consumer (stub): ok");
#else
    std::puts("installed com seam consumer: ok");
#endif
    return 0;
}
