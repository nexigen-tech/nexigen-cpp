// nexigen::com — the Method (request-response) client (change add-com-module;
// change com-transport-backend-seam; spec com/request-response "Typed client
// and server" / "Synchronous call with timeout").
//
// Transport-neutral facade over the private compiled backend: send() issues an
// asynchronous request and returns a PendingResponse tagged with a fresh
// correlation id; call() blocks until the response arrives or the timeout
// elapses.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/pending_response.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Client side of one request-response service.
///
/// @tparam Req Request payload type; constrained by `com::concepts::Message`.
/// @tparam Resp Response payload type; constrained by `com::concepts::Message`.
/// @note Implements `com/request-response`: "Typed client and server",
///       "Correlation of requests", "Synchronous call with timeout",
///       "Asynchronous pending responses", and "Method port diagnostics".
template <concepts::Message Req, concepts::Message Resp> class Client {
public:
    /// @brief Open or create the service on `node` and create the client.
    [[nodiscard]] static Result<Client> create(Node& node, const ServiceName& name) noexcept {
        backend::ClientHandle handle = nullptr;
        const Error error = backend::request_response_client_create(
            node.backend_handle(), name.backend_handle(), backend::wire_type_name<Req>(),
            sizeof(Req), alignof(Req), backend::wire_type_name<Resp>(), sizeof(Resp), alignof(Resp),
            &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return Client{name, handle};
    }

    /// @brief Copying is disabled: the client owns the transport handle.
    Client(const Client&) = delete;

    /// @brief Copy assignment is disabled: the client owns the transport
    ///        handle.
    Client& operator=(const Client&) = delete;

    /// @brief Move-construct a client, transferring the transport handle.
    Client(Client&& other) noexcept
        : service_name_(std::move(other.service_name_)),
          handle_(std::exchange(other.handle_, nullptr)), telemetry_(std::move(other.telemetry_)) {}

    /// @brief Move-assign a client, transferring the transport handle.
    Client& operator=(Client&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            handle_ = std::exchange(other.handle_, nullptr);
            telemetry_ = std::move(other.telemetry_);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~Client() { release(); }

    /// @brief Send an asynchronous request.
    [[nodiscard]] Result<PendingResponse<Req, Resp>> send(const Req& request) noexcept {
        backend::PendingResponseHandle pending = nullptr;
        const Error error = backend::client_send_copy(handle_, &request, sizeof(Req), &pending);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        const std::uint64_t correlation_id =
            telemetry_->correlation_.fetch_add(1, std::memory_order_relaxed);
        telemetry_->outstanding_.fetch_add(1, std::memory_order_relaxed);
        return PendingResponse<Req, Resp>{pending, correlation_id, telemetry_};
    }

    /// @brief Block until the response arrives or the timeout elapses.
    [[nodiscard]] Result<Resp> call(const Req& request,
                                    std::chrono::milliseconds timeout) noexcept {
        auto pending = send(request);
        if (!pending) {
            return std::unexpected(pending.error());
        }
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (true) {
            auto response = pending->receive();
            if (!response) {
                return std::unexpected(response.error());
            }
            auto& response_value = *response;
            if (response_value.has_value()) {
                return *response_value;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                return std::unexpected(Error::Timeout);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    /// @brief Number of requests sent and not yet completed.
    [[nodiscard]] std::uint64_t pending_count() const noexcept {
        return telemetry_->outstanding_.load(std::memory_order_relaxed);
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("Client(service={}, pending={})", service_name_.to_string(),
                           pending_count());
    }

private:
    Client(ServiceName name, backend::ClientHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle),
          telemetry_(std::make_shared<detail::ClientTelemetry>()) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::client_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    backend::ClientHandle handle_{nullptr};
    std::shared_ptr<detail::ClientTelemetry> telemetry_;
};

/// @brief Free helper mirroring `Client::to_string()`.
template <concepts::Message Req, concepts::Message Resp>
[[nodiscard]] inline std::string to_string(const Client<Req, Resp>& client) {
    return client.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `Client` as its diagnostic string.
template <nexigen::com::concepts::Message Req, nexigen::com::concepts::Message Resp>
struct std::formatter<nexigen::com::Client<Req, Resp>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::Client<Req, Resp>& client, Ctx& ctx) const {
        const std::string text = client.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
