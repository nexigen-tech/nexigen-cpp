// nexigen::com — pending response handle (change add-com-module;
// change com-transport-backend-seam; spec com/request-response "Asynchronous
// pending responses").
#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

namespace detail {

/// @brief Shared counter block of a client and its outstanding handles.
struct ClientTelemetry {
    std::atomic<std::uint64_t> outstanding_{0}; ///< Sent, not yet completed requests.
    std::atomic<std::uint64_t> correlation_{0}; ///< Source of unique correlation ids.
};

} // namespace detail

/// @brief Forward declaration of the client that produces pending handles.
template <concepts::Message Req, concepts::Message Resp> class Client;

/// @brief Outstanding asynchronous request handle.
///
/// @tparam Req Request payload type; constrained by `com::concepts::Message`.
/// @tparam Resp Response payload type; constrained by `com::concepts::Message`.
/// @note Spec `com/request-response`, requirement "Asynchronous pending
///       responses".
template <concepts::Message Req, concepts::Message Resp> class PendingResponse {
public:
    /// @brief Abandon the outstanding request and release its slot.
    ~PendingResponse() noexcept { release(); }

    /// @brief Copying is disabled: one handle owns one outstanding request.
    PendingResponse(const PendingResponse&) = delete;

    /// @brief Copy assignment is disabled: one handle owns one request.
    PendingResponse& operator=(const PendingResponse&) = delete;

    /// @brief Move-construct a handle, transferring the outstanding request.
    PendingResponse(PendingResponse&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)), correlation_id_(other.correlation_id_),
          telemetry_(std::move(other.telemetry_)) {}

    /// @brief Move-assign a handle, transferring the outstanding request.
    PendingResponse& operator=(PendingResponse&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
            correlation_id_ = other.correlation_id_;
            telemetry_ = std::move(other.telemetry_);
        }
        return *this;
    }

    /// @brief The unique id the client generated for this request.
    [[nodiscard]] std::uint64_t correlation_id() const noexcept { return correlation_id_; }

    /// @brief Harvest one response without blocking.
    [[nodiscard]] Result<std::optional<Resp>> receive() noexcept {
        std::array<std::byte, sizeof(Resp)> buffer{};
        bool has_response = false;
        const Error error =
            backend::pending_response_receive(handle_, buffer.data(), sizeof(Resp), &has_response);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        if (!has_response) {
            return std::nullopt;
        }
        return std::optional<Resp>{std::bit_cast<Resp>(buffer)};
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("PendingResponse(correlation_id={})", correlation_id_);
    }

private:
    friend class Client<Req, Resp>;

    PendingResponse(backend::PendingResponseHandle handle, std::uint64_t correlation_id,
                    std::shared_ptr<detail::ClientTelemetry> telemetry) noexcept
        : handle_(handle), correlation_id_(correlation_id), telemetry_(std::move(telemetry)) {}

    void release() noexcept {
        if (telemetry_) {
            telemetry_->outstanding_.fetch_sub(1, std::memory_order_relaxed);
            telemetry_.reset();
        }
        if (handle_ != nullptr) {
            backend::pending_response_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::PendingResponseHandle handle_{nullptr};
    std::uint64_t correlation_id_{0};
    std::shared_ptr<detail::ClientTelemetry> telemetry_;
};

/// @brief Free helper mirroring `PendingResponse::to_string()`.
template <concepts::Message Req, concepts::Message Resp>
[[nodiscard]] inline std::string to_string(const PendingResponse<Req, Resp>& pending) {
    return pending.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `PendingResponse` as its diagnostic string.
template <nexigen::com::concepts::Message Req, nexigen::com::concepts::Message Resp>
struct std::formatter<nexigen::com::PendingResponse<Req, Resp>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::PendingResponse<Req, Resp>& pending, Ctx& ctx) const {
        const std::string text = pending.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
