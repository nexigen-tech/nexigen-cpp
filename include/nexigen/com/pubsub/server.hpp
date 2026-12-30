// nexigen::com — the Method (request-response) server (change add-com-module;
// change com-transport-backend-seam; spec com/request-response "Typed client
// and server").
//
// Transport-neutral facade over the private compiled backend: receive()
// harvests the next request as a zero-copy ServerRequest view; the request
// handle routes the answer back to the issuing client.
#pragma once

#include <atomic>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Forward declaration of the server that produces request handles.
template <concepts::Message Req, concepts::Message Resp> class Server;

/// @brief One active request: a zero-copy view plus response routing.
///
/// @tparam Req Request payload type; constrained by `com::concepts::Message`.
/// @tparam Resp Response payload type; constrained by `com::concepts::Message`.
/// @note Spec `com/request-response`, requirements "Typed client and server"
///       and "Method zero-copy and non-POD rejection".
template <concepts::Message Req, concepts::Message Resp> class ServerRequest {
public:
    /// @brief Copying is disabled: the handle owns the active request.
    ServerRequest(const ServerRequest&) = delete;

    /// @brief Copy assignment is disabled: the handle owns the active request.
    ServerRequest& operator=(const ServerRequest&) = delete;

    /// @brief Move-construct a handle, transferring the active request.
    ServerRequest(ServerRequest&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)),
          payload_(std::exchange(other.payload_, nullptr)), answered_(std::move(other.answered_)) {}

    /// @brief Move-assign a handle, transferring the active request.
    ServerRequest& operator=(ServerRequest&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            payload_ = std::exchange(other.payload_, nullptr);
            answered_ = std::move(other.answered_);
        }
        return *this;
    }

    /// @brief Release the active request.
    ~ServerRequest() { release(); }

    /// @brief The exact bytes the client wrote.
    [[nodiscard]] const Req& payload() const noexcept { return *static_cast<const Req*>(payload_); }

    /// @brief Answer this request.
    [[nodiscard]] Status send_copy(const Resp& response) noexcept {
        const Error error = backend::active_request_send_copy(handle_, &response, sizeof(Resp));
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        if (answered_) {
            answered_->fetch_add(1, std::memory_order_relaxed);
        }
        return {};
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const { return "ServerRequest()"; }

private:
    friend class Server<Req, Resp>;

    ServerRequest(backend::ActiveRequestHandle handle, const void* payload,
                  std::shared_ptr<std::atomic<std::uint64_t>> answered) noexcept
        : handle_(handle), payload_(payload), answered_(std::move(answered)) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::active_request_drop(handle_);
            handle_ = nullptr;
        }
        payload_ = nullptr;
    }

    backend::ActiveRequestHandle handle_{nullptr};
    const void* payload_{nullptr};
    std::shared_ptr<std::atomic<std::uint64_t>> answered_;
};

/// @brief Free helper mirroring `ServerRequest::to_string()`.
template <concepts::Message Req, concepts::Message Resp>
[[nodiscard]] inline std::string to_string(const ServerRequest<Req, Resp>& request) {
    return request.to_string();
}

/// @brief Server side of one request-response service.
///
/// @tparam Req Request payload type; constrained by `com::concepts::Message`.
/// @tparam Resp Response payload type; constrained by `com::concepts::Message`.
/// @note Implements `com/request-response`: "Typed client and server",
///       "Correlation of requests", "Method zero-copy and non-POD rejection",
///       and "Method port diagnostics".
template <concepts::Message Req, concepts::Message Resp> class Server {
public:
    /// @brief Open or create the service on `node` and create the server.
    [[nodiscard]] static Result<Server> create(Node& node, const ServiceName& name) noexcept {
        backend::ServerHandle handle = nullptr;
        const Error error = backend::request_response_server_create(
            node.backend_handle(), name.backend_handle(), backend::wire_type_name<Req>(),
            sizeof(Req), alignof(Req), backend::wire_type_name<Resp>(), sizeof(Resp), alignof(Resp),
            &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return Server{name, handle};
    }

    /// @brief Copying is disabled: the server owns the transport handle.
    Server(const Server&) = delete;

    /// @brief Copy assignment is disabled: the server owns the transport
    ///        handle.
    Server& operator=(const Server&) = delete;

    /// @brief Move-construct a server, transferring the transport handle.
    Server(Server&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          handle_(std::exchange(other.handle_, nullptr)), telemetry_(std::move(other.telemetry_)) {}

    /// @brief Move-assign a server, transferring the transport handle.
    Server& operator=(Server&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            handle_ = std::exchange(other.handle_, nullptr);
            telemetry_ = std::move(other.telemetry_);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~Server() { release(); }

    /// @brief Harvest the next request.
    [[nodiscard]] Result<std::optional<ServerRequest<Req, Resp>>> receive() noexcept {
        backend::ActiveRequestHandle active = nullptr;
        const void* payload = nullptr;
        const Error error = backend::server_receive(handle_, &active, &payload);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        if (active == nullptr) {
            return std::nullopt;
        }
        telemetry_->received_.fetch_add(1, std::memory_order_relaxed);
        return ServerRequest<Req, Resp>{active, payload, telemetry_->answered_};
    }

    /// @brief Number of requests received and not yet answered.
    [[nodiscard]] std::uint64_t pending_count() const noexcept {
        const std::uint64_t received = telemetry_->received_.load(std::memory_order_relaxed);
        const std::uint64_t answered = telemetry_->answered_->load(std::memory_order_relaxed);
        return received > answered ? received - answered : 0U;
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("Server(service={}, pending={})", service_name_.to_string(),
                           pending_count());
    }

private:
    struct Telemetry {
        std::atomic<std::uint64_t> received_{0};
        std::shared_ptr<std::atomic<std::uint64_t>> answered_{
            std::make_shared<std::atomic<std::uint64_t>>(0)};
    };

    Server(ServiceName name, backend::ServerHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle),
          telemetry_(std::make_shared<Telemetry>()) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::server_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    backend::ServerHandle handle_{nullptr};
    std::shared_ptr<Telemetry> telemetry_;
};

/// @brief Free helper mirroring `Server::to_string()`.
template <concepts::Message Req, concepts::Message Resp>
[[nodiscard]] inline std::string to_string(const Server<Req, Resp>& server) {
    return server.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `ServerRequest` as its diagnostic string.
template <nexigen::com::concepts::Message Req, nexigen::com::concepts::Message Resp>
struct std::formatter<nexigen::com::ServerRequest<Req, Resp>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::ServerRequest<Req, Resp>& request, Ctx& ctx) const {
        const std::string text = request.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};

/// @brief Formats a `Server` as its diagnostic string.
template <nexigen::com::concepts::Message Req, nexigen::com::concepts::Message Resp>
struct std::formatter<nexigen::com::Server<Req, Resp>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::Server<Req, Resp>& server, Ctx& ctx) const {
        const std::string text = server.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
