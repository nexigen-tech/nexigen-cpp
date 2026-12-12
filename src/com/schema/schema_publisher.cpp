// nexigen::com — compiled schema re-announcer lifecycle (change
// com-compiled-units, task 3.3). The worker ownership stays in the header
// layout; its bodies are compiled.
#include <nexigen/com/schema/schema_publisher.hpp>

#include <chrono>
#include <stop_token>
#include <thread>
#include <utility>

namespace nexigen::com {

SchemaPublisher::SchemaPublisher(Publisher<SchemaDescriptor>* publisher,
                                 SchemaDescriptor descriptor, std::chrono::milliseconds interval)
    : publisher_(publisher), descriptor_(std::move(descriptor)), interval_(interval) {
    worker_ = std::jthread([this](std::stop_token token) { publish_loop(token); });
}

SchemaPublisher::~SchemaPublisher() {
    worker_.request_stop();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void SchemaPublisher::publish_loop(std::stop_token token) {
    while (!token.stop_requested()) {
        static_cast<void>(publisher_->send_copy(descriptor_));
        std::this_thread::sleep_for(interval_);
    }
}

} // namespace nexigen::com
