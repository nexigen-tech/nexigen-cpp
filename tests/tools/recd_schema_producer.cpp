// Test-only producer: announces the CanMessageBatch schema on the run-scoped
// schema channel (`Nexigen/<run_id>/Schema`) so the nexigen-recd schema smoke
// test can verify the recorder embeds a producer-announced schema.
#include <chrono>
#include <cstdio>
#include <thread>

#include <nexigen/com/node.hpp>
#include <nexigen/com/publisher.hpp>
#include <nexigen/com/schema_descriptor.hpp>
#include <nexigen/com/schema_publisher.hpp>
#include <nexigen/com/service_name.hpp>
#include <nexigen/com/service_naming.hpp>
#include <nexigen/hw/can/com/can_message_batch_schema.hpp>

int main() {
    using namespace nexigen;
    const std::string service = com::run_scoped_service("Schema", "");
    if (service.empty()) {
        std::fprintf(stderr, "recd-schema-producer: NEXIGEN_RUN_ID must be set\n");
        return 1;
    }
    auto node = com::Node::create();
    if (!node.has_value()) {
        return 1;
    }
    const auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        return 1;
    }
    auto publisher = com::Publisher<com::SchemaDescriptor>::create(*node, *name);
    if (!publisher) {
        return 1;
    }
    // Re-announce every 200 ms and hold long enough for a late recorder to
    // subscribe and observe at least one re-announcement.
    com::SchemaPublisher announcer(&*publisher, hw::can::can_message_batch_schema(),
                                   std::chrono::milliseconds(200));
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));
    return 0;
}
