// Non-installed test-only raw transport support (change
// com-transport-backend-seam; spec com/transport-backend "Public native
// handles are gone").
//
// Tests that inspect transport-native service configuration or create
// intentionally unsupported service shapes use a private raw transport node
// and reconstruct a service name from the public com::ServiceName text. No
// production header exposes a native handle.
#pragma once

#include <optional>
#include <utility>

#include <iox2/iceoryx2.hpp>

#include <nexigen/com/pubsub/service_name.hpp>

namespace nexigen::com::raw_test_support {

/// @brief Process-wide private raw transport node for backend-specific tests.
[[nodiscard]] inline iox2::Node<iox2::ServiceType::Ipc>& raw_node() {
    static std::optional<iox2::Node<iox2::ServiceType::Ipc>> node;
    if (!node.has_value()) {
        auto created = iox2::NodeBuilder().create<iox2::ServiceType::Ipc>();
        node.emplace(std::move(*created));
    }
    return *node;
}

/// @brief Recreate a raw transport service name from the public text identity.
[[nodiscard]] inline iox2::ServiceName raw_service_name(const ServiceName& name) {
    const std::string text = name.to_string();
    auto created = iox2::ServiceName::create(text.c_str());
    return std::move(*created);
}

} // namespace nexigen::com::raw_test_support
