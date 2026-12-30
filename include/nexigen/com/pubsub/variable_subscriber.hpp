// nexigen::com — bounded variable-size subscriber (change
// video-as-com-stream; change com-transport-backend-seam; spec
// com/publish-subscribe "Variable-size payload publication").
//
// A VariableSubscriber opens the same runtime payload identity as the
// publisher and returns each sample's exact bytes and element count.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/variable_sample.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy subscriber for a bounded variable-size payload.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M = core::NullMeter>
class VariableSubscriber {
public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create a variable-size service and create the subscriber.
    [[nodiscard]] static Result<VariableSubscriber>
    create(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
           const PublishSubscribeOptions& service_options = {}, M* meter = nullptr) noexcept {
        if (options.max_payload_bytes < sizeof(T) || options.type_name.empty()) {
            return std::unexpected(Error::InvalidArgument);
        }
        const std::string type_name(options.type_name);
        backend::SubscriberHandle handle = nullptr;
        const Error error = backend::pub_sub_subscriber_create(
            node.backend_handle(), name.backend_handle(), true, type_name.c_str(), 1U, 1U,
            backend::wire_type_name<void>(), 0U, 1U, service_options.max_subscribers,
            service_options.max_publishers, service_options.max_nodes,
            service_options.subscriber_max_buffer_size, service_options.history_size,
            service_options.enable_safe_overflow, service_options.subscriber_buffer_size,
            service_options.subscriber_history_request, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        VariableSubscriber result{name, handle};
        result.bind_counters(meter);
        return result;
    }

    VariableSubscriber(const VariableSubscriber&) = delete;
    VariableSubscriber& operator=(const VariableSubscriber&) = delete;

    /// @brief Move-construct a subscriber, transferring the transport handle.
    VariableSubscriber(VariableSubscriber&& other) noexcept
        : service_name_(std::move(other.service_name_)), meter_(other.meter_),
          received_(other.received_), handle_(std::exchange(other.handle_, nullptr)) {
        telemetry_.received_.store(other.telemetry_.received_.load(std::memory_order_relaxed),
                                   std::memory_order_relaxed);
    }

    /// @brief Move-assign a subscriber, transferring the transport handle.
    VariableSubscriber& operator=(VariableSubscriber&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            meter_ = other.meter_;
            received_ = other.received_;
            handle_ = std::exchange(other.handle_, nullptr);
            telemetry_.received_.store(other.telemetry_.received_.load(std::memory_order_relaxed),
                                       std::memory_order_relaxed);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~VariableSubscriber() { release(); }

    /// @brief Receive the next available sample.
    [[nodiscard]] Result<std::optional<VariableSample<T>>> receive() noexcept {
        backend::SampleHandle raw = nullptr;
        const void* payload = nullptr;
        const void* user_header = nullptr;
        std::uint64_t payload_bytes = 0;
        std::uint64_t elements = 0;
        const Error error = backend::pub_sub_receive(handle_, &raw, &payload, &user_header,
                                                     &payload_bytes, &elements);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        if (raw == nullptr) {
            return std::nullopt;
        }
        if (received_ != nullptr) {
            received_->add(1U);
        }
        return VariableSample<T>{raw, payload, static_cast<std::size_t>(elements)};
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("VariableSubscriber(service={}, received={})", service_name_.to_string(),
                           telemetry_.received_.load(std::memory_order_relaxed));
    }

private:
    struct alignas(64) Telemetry {
        std::atomic<std::uint64_t> received_{0};
    };

    void bind_counters(M* meter) noexcept {
        meter_ = meter;
        if (meter_ == nullptr) {
            return;
        }
        if (auto created = meter_->template create_counter<>("received", "1");
            created.has_value()) {
            received_ = *created;
        }
    }

    VariableSubscriber(ServiceName name, backend::SubscriberHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::subscriber_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    M* meter_{nullptr};
    MeterCounter* received_{nullptr};
    backend::SubscriberHandle handle_{nullptr};
    Telemetry telemetry_{};
};

/// @brief Create a variable-size subscriber and deduce the meter type.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M>
[[nodiscard]] Result<VariableSubscriber<T, M>>
make_variable_subscriber(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
                         const PublishSubscribeOptions& service_options, M& meter) noexcept {
    return VariableSubscriber<T, M>::create(node, name, options, service_options, &meter);
}

/// @brief Free helper mirroring `VariableSubscriber::to_string()`.
template <concepts::BoundedPayload T, core::concepts::MeterLike M>
[[nodiscard]] inline std::string to_string(const VariableSubscriber<T, M>& subscriber) {
    return subscriber.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable-size subscriber as its diagnostic string.
template <nexigen::com::concepts::BoundedPayload T, nexigen::core::concepts::MeterLike M>
struct std::formatter<nexigen::com::VariableSubscriber<T, M>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::VariableSubscriber<T, M>& subscriber, Ctx& ctx) const {
        const std::string text = subscriber.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
