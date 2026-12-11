// nexigen::com — periodic schema re-announcer (change
// recorder-suite-scoped-capture).
//
// Re-announces a payload schema descriptor on an interval so a late-starting
// consumer (the recorder) still learns the schema without a handshake. The
// owning producer keeps one SchemaPublisher per payload type for the lifetime
// of its publication.
#pragma once

#include <chrono>
#include <thread>
#include <utility>

#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>

namespace nexigen::com {

/// @brief Re-announces one payload schema descriptor on an interval.
///
/// Publishes the descriptor immediately and then again every `interval`, so a
/// consumer that subscribes after the first announcement still receives it. The
/// publisher must outlive the announcer; the announcer owns a worker thread and
/// is neither copyable nor movable.
class SchemaPublisher {
public:
    /// @brief Start re-announcing a descriptor.
    /// @param publisher Publisher owned by the caller; must outlive this object.
    /// @param descriptor Schema descriptor to re-announce.
    /// @param interval Re-announce period (default 1 s).
    SchemaPublisher(Publisher<SchemaDescriptor>* publisher, SchemaDescriptor descriptor,
                    std::chrono::milliseconds interval = std::chrono::milliseconds(1000))
        : publisher_(publisher), descriptor_(std::move(descriptor)), interval_(interval) {
        worker_ = std::jthread([this](std::stop_token token) { publish_loop(token); });
    }

    /// @brief Stop and join the worker thread.
    ~SchemaPublisher() {
        worker_.request_stop();
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    SchemaPublisher(const SchemaPublisher&) = delete;
    SchemaPublisher& operator=(const SchemaPublisher&) = delete;
    SchemaPublisher(SchemaPublisher&&) = delete;
    SchemaPublisher& operator=(SchemaPublisher&&) = delete;

private:
    void publish_loop(std::stop_token token) {
        while (!token.stop_requested()) {
            static_cast<void>(publisher_->send_copy(descriptor_));
            std::this_thread::sleep_for(interval_);
        }
    }

    Publisher<SchemaDescriptor>* publisher_;
    SchemaDescriptor descriptor_;
    std::chrono::milliseconds interval_;
    std::jthread worker_;
};

} // namespace nexigen::com
