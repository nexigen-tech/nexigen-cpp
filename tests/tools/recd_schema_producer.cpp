// Test-only producer: announces two event payload schemas on the run-scoped
// schema channel (`Nexigen/<run_id>/Schema`) so the nexigen-recd schema smoke
// test can verify the recorder embeds every producer-announced schema.
#include <chrono>
#include <cstdio>
#include <thread>

#include <nexigen/com/node.hpp>
#include <nexigen/com/publisher.hpp>
#include <nexigen/com/schema_descriptor.hpp>
#include <nexigen/com/service_name.hpp>
#include <nexigen/com/service_naming.hpp>
#include <nexigen/hw/can/com/can_message_batch_schema.hpp>
#include <nexigen/synchro/sync_payload_schema.hpp>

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
    const com::SchemaDescriptor batch = hw::can::can_message_batch_schema();
    const com::SchemaDescriptor sync = synchro::sync_payload_schema();

    // Re-announce both descriptors every 200 ms from one thread (a Publisher is
    // single-threaded) and hold long enough for a late recorder to subscribe.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2500);
    while (std::chrono::steady_clock::now() < deadline) {
        static_cast<void>(publisher->send_copy(batch));
        static_cast<void>(publisher->send_copy(sync));
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return 0;
}
