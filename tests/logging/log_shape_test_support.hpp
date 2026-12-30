// Shared test helper: read a live log service's static capacity shape.
//
// Both the logger suite and the daemon suite assert the same contract, so the
// transport query lives here instead of being copied into each test file.
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <nexigen/com/pubsub/node.hpp>
#include "../support/logging_config_drafts.hpp"

namespace nexigen::logging::test_support {

/// The service-level shape visible to any participant.
struct ServiceShape {
    std::uint64_t max_subscribers{0};
    std::uint64_t max_publishers{0};
    std::uint64_t max_nodes{0};
    std::uint64_t buffer_depth{0};
    std::uint64_t history{0};
    bool safe_overflow{false};
};

/// Read the live service's static publish-subscribe configuration.
inline std::optional<ServiceShape> query_service_shape(const std::string& service,
                                                       com::Node& node) {
    ServiceShape shape{};
    if (!com::query_pub_sub_service_shape(
            node, service.c_str(), &shape.max_subscribers, &shape.max_publishers, &shape.max_nodes,
            &shape.buffer_depth, &shape.history, &shape.safe_overflow)) {
        return std::nullopt;
    }
    return shape;
}

} // namespace nexigen::logging::test_support
