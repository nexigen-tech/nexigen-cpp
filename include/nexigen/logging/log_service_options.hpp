// nexigen::logging — the log service's publish-subscribe options
// (change fix-log-subscriber-capacity; spec logging/iceoryx2-logger "Log
// service capacity is a shared contract").
//
// Every log participant — the Iceoryx2Logger publisher, nexigen-logd,
// nexigen-recd, and the realtime viewer — must pass the same options when it
// creates or opens the service. The first participant fixes the shape for the
// lifetime of the service; a mismatch is rejected by the transport.
#pragma once

#include <cstdint>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>

// nexigen::logging — the fixed quality-of-service shape of the log service
// (change fix-log-subscriber-capacity; spec logging/iceoryx2-logger "Log
// service capacity is a shared contract").
//
// The log publish-subscribe service is one cross-process contract: the first
// participant creates it and iceoryx2 verifies the shape when any later
// participant opens it. These constants are the single source of truth for the
// logger, the daemon, the recorder, and the viewer.
//
// COM-FREE by design: `nexigen_logging` compiles every src/logging/*.cpp,
// including the config JSON unit, so this header may not include nexigen::com.
// The options factory lives in log_service_options.hpp.

namespace nexigen::logging {

/// @brief Maximum log-subscriber ports on the shared service.
///
/// Four covers the daemon, the recorder, the viewer, and one spare. Each unit
/// multiplies the shared-memory data segment every publisher allocates.
inline constexpr std::uint64_t kLogServiceMaxSubscribers = 4U;

/// @brief Maximum log-publisher ports on the shared service.
///
/// One per logging application process. The iceoryx2 default of two rejects a
/// third application's logger outright.
inline constexpr std::uint64_t kLogServiceMaxPublishers = 64U;

/// @brief Maximum nodes that may open the log service in parallel.
///
/// Publishers, subscribers, and tools each count as one node.
inline constexpr std::uint64_t kLogServiceMaxNodes = 64U;

/// @brief Per-subscriber sample depth, in frames.
///
/// 16 384 frames cover about 327 ms at 50 000 msg/s, absorbing scheduler wakes
/// and page faults without hiding sustained lag.
inline constexpr std::uint64_t kLogServiceBufferDepth = 16384U;

/// @brief Publisher history kept for late subscribers, in frames.
///
/// Small on purpose: the viewer does not promise a backlog, but the transport
/// may hand over a few recent frames on attach.
inline constexpr std::uint64_t kLogServiceHistoryDepth = 4U;

/// @brief Whether the transport evicts the oldest unread frame on overflow.
///
/// Enabled for the log service: a slow subscriber loses its oldest frames
/// (visible through the sequence gap) instead of failing the publisher's send.
inline constexpr bool kLogServiceSafeOverflow = true;

} // namespace nexigen::logging

namespace nexigen::logging {

/// @brief Build the shared quality-of-service options of the log service.
///
/// The returned options apply the capacity constants: four subscribers, 64
/// publishers, 64 nodes, a 16 384-frame subscriber depth, four frames of
/// publisher history, and safe overflow.
///
/// @return The options to pass to a log publisher or subscriber factory.
/// @note Cold path only: called once during initialization, never per record.
/// @note Spec `logging/iceoryx2-logger`, requirement "Log service capacity is a
///       shared contract".
[[nodiscard]] constexpr com::PublishSubscribeOptions log_service_options() noexcept {
    com::PublishSubscribeOptions options{};
    options.max_subscribers = kLogServiceMaxSubscribers;
    options.max_publishers = kLogServiceMaxPublishers;
    options.max_nodes = kLogServiceMaxNodes;
    options.subscriber_max_buffer_size = kLogServiceBufferDepth;
    options.history_size = kLogServiceHistoryDepth;
    options.enable_safe_overflow = kLogServiceSafeOverflow;
    return options;
}

} // namespace nexigen::logging
