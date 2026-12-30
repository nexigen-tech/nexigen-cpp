// nexigen::com — process membership in the communication fabric (change
// add-com-module; change com-transport-backend-seam; spec
// com/service-management "Node and daemon-less discovery").
//
// Transport-neutral process membership over one opaque backend node handle.
// Discovery is decentralized inside the selected transport (no broker, no PID
// binding) — a publisher may start before any subscriber and vice versa.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Fixed-capacity multiplexer for heterogeneous event consumers.
///
/// Defined in `com/event/event_consumer_set.hpp`; forward-declared here so
/// lightweight declaration surfaces (for example the synchro headers) can name
/// the wait set without pulling the event transport templates.
/// @note Spec `com/event-system`, requirement "Consumer waiting and
///       multiplexing".
template <std::size_t MaxConsumers> class EventConsumerSet;

/// @brief One process's membership in the local IPC fabric.
///
/// Every port (`Publisher`, `Subscriber`, `Client`, `Server`, event and field
/// endpoints) is created through a `Node`, which owns the process's transport
/// membership and must outlive those ports.
///
/// @note Spec `com/service-management`, requirement "Node and daemon-less
///       discovery" and "Protocol-independent boundary".
class Node {
public:
    /// @brief Create the node on the local IPC transport.
    ///
    /// @return The constructed node, or a mapped `com::Error` (`CreationFailed`,
    ///         `Unknown`, ...) when the transport cannot create it.
    /// @note Spec `com/service-management`, requirement "Node and daemon-less
    ///       discovery".
    [[nodiscard]] static Result<Node> create() noexcept {
        backend::NodeHandle handle = nullptr;
        const Error error = backend::node_create(&handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return Node{handle};
    }

    /// @brief Copying is disabled: the node owns the transport handle.
    Node(const Node&) = delete;

    /// @brief Copy assignment is disabled: the node owns the transport handle.
    Node& operator=(const Node&) = delete;

    /// @brief Move-construct a node, transferring the transport handle.
    ///
    /// The moved-from source no longer owns a transport handle and must not be
    /// used to create ports.
    Node(Node&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a node, transferring the transport handle.
    ///
    /// The destination's previous handle is released; self-assignment is a
    /// no-op.
    /// @return `*this`.
    Node& operator=(Node&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned backend node.
    ~Node() { release(); }

    /// @brief Render the cold-path diagnostic string.
    ///
    /// @return `Node(name=<name>)`, using the transport-assigned node name.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        char name[256]{};
        static_cast<void>(backend::node_name_copy(handle_, name, sizeof(name)));
        return std::format("Node(name={})", name);
    }

    /// @brief Backend handle for the private transport seam.
    ///
    /// @return Opaque backend node handle; null for a moved-from node.
    /// @note Module-internal seam access used by the compiled facade/backend
    ///       boundary; business code must stay transport-agnostic.
    [[nodiscard]] backend::NodeHandle backend_handle() const noexcept { return handle_; }

private:
    /// @brief Adopt an already-created backend node handle.
    ///
    /// @param handle Backend node returned by `node_create()`.
    explicit Node(backend::NodeHandle handle) noexcept : handle_(handle) {}

    /// @brief Release the owned handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::node_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::NodeHandle handle_{nullptr}; ///< Opaque backend node handle.
};

/// @brief Inspect an existing publish-subscribe service's static shape.
///
/// Transport-neutral service-inspection entry point implemented by the
/// selected backend. Cold path only: used at startup by the logging
/// service-shape check and diagnostics.
///
/// @param node Node used for the transport query.
/// @param service_name NUL-terminated service name.
/// @param max_subscribers Receives the service subscriber limit.
/// @param max_publishers Receives the service publisher limit.
/// @param max_nodes Receives the service node limit.
/// @param buffer_depth Receives the subscriber maximum buffer depth.
/// @param history Receives the publisher history size.
/// @param safe_overflow Receives the safe-overflow flag.
/// @return `true` when the service exists and every output was written.
[[nodiscard]] inline bool
query_pub_sub_service_shape(const Node& node, const char* service_name,
                            std::uint64_t* max_subscribers, std::uint64_t* max_publishers,
                            std::uint64_t* max_nodes, std::uint64_t* buffer_depth,
                            std::uint64_t* history, bool* safe_overflow) noexcept {
    if (service_name == nullptr || max_subscribers == nullptr || max_publishers == nullptr ||
        max_nodes == nullptr || buffer_depth == nullptr || history == nullptr ||
        safe_overflow == nullptr) {
        return false;
    }
    return backend::query_pub_sub_service_shape(node.backend_handle(), service_name,
                                                max_subscribers, max_publishers, max_nodes,
                                                buffer_depth, history, safe_overflow);
}

/// @brief Free helper mirroring `Node::to_string()`.
///
/// @param node Node to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
[[nodiscard]] inline std::string to_string(const Node& node) {
    return node.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `Node` as its diagnostic string.
///
/// @note Mandate 11 (universal `std::formatter`); delegates to
///       `Node::to_string()`, which allocates, so cold path only.
template <> struct std::formatter<nexigen::com::Node> : std::formatter<std::string_view> {
    /// @brief Write the node's diagnostic text into the format context.
    ///
    /// @tparam Ctx `std::format` context type.
    /// @param node Node to format.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx> auto format(const nexigen::com::Node& node, Ctx& ctx) const {
        const std::string text = node.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
