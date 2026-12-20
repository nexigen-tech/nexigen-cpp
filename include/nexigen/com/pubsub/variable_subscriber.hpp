// nexigen::com — bounded variable-size subscriber (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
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

#include <iox2/iceoryx2.hpp>

#include <nexigen/com/concepts/bounded_payload_concept.hpp>
#include <nexigen/com/error_mapping.hpp>
#include <nexigen/com/variable_payload_type.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/variable_payload_options.hpp>
#include <nexigen/com/pubsub/variable_sample.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy subscriber for a bounded variable-size payload.
///
/// Opens the service with the same runtime payload type name and bound as the
/// publisher. `receive()` returns a `VariableSample` whose span is the exact
/// length the publisher loaned, never the declared maximum.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication". `receive()` is a non-blocking poll for one thread.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M = core::NullMeter>
class VariableSubscriber {
public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create a variable-size service and create the subscriber.
    ///
    /// @param node Node that owns this process's transport membership.
    /// @param name Valid service name shared with the publisher.
    /// @param options Payload bound and runtime type name; must match the
    ///        publisher's declaration.
    /// @param service_options Optional service-level and subscriber settings.
    /// @param meter Optional borrowed meter for subscriber counters.
    /// @return The constructed subscriber, or a mapped `com::Error`.
    /// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
    ///       publication".
    [[nodiscard]] static Result<VariableSubscriber>
    create(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
           const PublishSubscribeOptions& service_options = {}, M* meter = nullptr) noexcept {
        if (options.max_payload_bytes < sizeof(T) || options.type_name.empty()) {
            return std::unexpected(Error::InvalidArgument);
        }
        auto builder = node.handle()
                           .service_builder(name.handle())
                           .publish_subscribe<detail::VariablePayloadSlice>();
        detail::apply_variable_payload_type(builder, options.type_name);
        auto&& with_subscribers =
            service_options.max_subscribers > 0U
                ? std::move(builder).max_subscribers(service_options.max_subscribers)
                : std::move(builder);
        auto&& with_publishers =
            service_options.max_publishers > 0U
                ? std::move(with_subscribers).max_publishers(service_options.max_publishers)
                : std::move(with_subscribers);
        auto&& with_nodes = service_options.max_nodes > 0U
                                ? std::move(with_publishers).max_nodes(service_options.max_nodes)
                                : std::move(with_publishers);
        auto&& with_buffer =
            service_options.subscriber_max_buffer_size > 0U
                ? std::move(with_nodes)
                      .subscriber_max_buffer_size(service_options.subscriber_max_buffer_size)
                : std::move(with_nodes);
        auto&& with_history =
            service_options.history_size > 0U
                ? std::move(with_buffer).history_size(service_options.history_size)
                : std::move(with_buffer);
        auto service = std::move(with_history)
                           .enable_safe_overflow(service_options.enable_safe_overflow)
                           .open_or_create();
        if (!service) {
            return std::unexpected(detail::map_error(service.error()));
        }
        auto subscriber_builder = service->subscriber_builder();
        auto&& with_buffer_size =
            service_options.subscriber_buffer_size > 0U
                ? std::move(subscriber_builder).buffer_size(service_options.subscriber_buffer_size)
                : std::move(subscriber_builder);
        auto&& with_history_request =
            service_options.subscriber_history_request > 0U
                ? std::move(with_buffer_size)
                      .history_request(service_options.subscriber_history_request)
                : std::move(with_buffer_size);
        auto subscriber = std::move(with_history_request).create();
        if (!subscriber) {
            return std::unexpected(detail::map_error(subscriber.error()));
        }
        VariableSubscriber result{name, std::move(*subscriber)};
        result.bind_counters(meter);
        return result;
    }

    VariableSubscriber(const VariableSubscriber&) = delete;
    VariableSubscriber& operator=(const VariableSubscriber&) = delete;

    /// @brief Move-construct a subscriber, transferring the transport handle.
    ///
    /// `std::atomic` is not movable, so the receive counter is copied from
    /// `other`; the transport handle itself is moved.
    ///
    /// @param other Source subscriber; left without a transport handle.
    VariableSubscriber(VariableSubscriber&& other) noexcept
        : service_name_(std::move(other.service_name_)), meter_(other.meter_),
          received_(other.received_), inner_(std::move(other.inner_)) {
        telemetry_.received_.store(other.telemetry_.received_.load(std::memory_order_relaxed),
                                   std::memory_order_relaxed);
    }

    /// @brief Move-assign a subscriber, transferring the transport handle.
    ///
    /// @param other Source subscriber; left without a transport handle.
    /// @return This subscriber.
    VariableSubscriber& operator=(VariableSubscriber&& other) noexcept {
        if (this != &other) {
            service_name_ = std::move(other.service_name_);
            meter_ = other.meter_;
            received_ = other.received_;
            inner_ = std::move(other.inner_);
            telemetry_.received_.store(other.telemetry_.received_.load(std::memory_order_relaxed),
                                       std::memory_order_relaxed);
        }
        return *this;
    }

    /// @brief Receive the next available sample.
    /// @return The sample view, an empty optional when the queue is empty, or a
    ///         mapped `com::Error`.
    /// @note The returned view borrows the producer's slot until it drops.
    [[nodiscard]] Result<std::optional<VariableSample<T>>> receive() noexcept {
        auto received = inner_.receive();
        if (!received) {
            return std::unexpected(detail::map_error(received.error()));
        }
        if (!received->has_value()) {
            return std::nullopt;
        }
        if (received_ != nullptr) {
            received_->add(1U);
        }
        return VariableSample<T>{std::move(**received)};
    }

    /// @brief Render the cold-path diagnostic string.
    /// @return `VariableSubscriber(service=..., received=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format("VariableSubscriber(service={}, received={})", service_name_.to_string(),
                           telemetry_.received_.load(std::memory_order_relaxed));
    }

private:
    /// @brief Per-subscriber receive counter.
    struct alignas(64) Telemetry {
        std::atomic<std::uint64_t> received_{0}; ///< Successfully received samples.
    };

    /// @brief Create this subscriber's counter from the supplied meter.
    /// @param meter Borrowed meter; may be `nullptr`.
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

    /// @brief Adopt an already-created transport subscriber.
    /// @param name Service name retained for `to_string()`.
    /// @param inner Transport subscriber returned by the builder.
    VariableSubscriber(
        ServiceName name,
        iox2::Subscriber<iox2::ServiceType::Ipc, detail::VariablePayloadSlice, void> inner) noexcept
        : service_name_(std::move(name)), inner_(std::move(inner)) {}

    ServiceName service_name_;        ///< Service identity rendered by `to_string()`.
    M* meter_{nullptr};               ///< Borrowed meter; outlives the subscriber.
    MeterCounter* received_{nullptr}; ///< Successfully received samples.
    iox2::Subscriber<iox2::ServiceType::Ipc, detail::VariablePayloadSlice, void>
        inner_;             ///< Owned transport handle.
    Telemetry telemetry_{}; ///< Receive counter.
};

/// @brief Create a variable-size subscriber and deduce the meter type.
/// @tparam T Element type.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`.
/// @return The subscriber, or a mapped `com::Error`.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M>
[[nodiscard]] Result<VariableSubscriber<T, M>>
make_variable_subscriber(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
                         const PublishSubscribeOptions& service_options, M& meter) noexcept {
    return VariableSubscriber<T, M>::create(node, name, options, service_options, &meter);
}

/// @brief Free helper mirroring `VariableSubscriber::to_string()`.
/// @tparam T Element type.
/// @tparam M Meter type.
/// @param subscriber Subscriber to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
template <concepts::BoundedPayload T, core::concepts::MeterLike M>
[[nodiscard]] inline std::string to_string(const VariableSubscriber<T, M>& subscriber) {
    return subscriber.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable-size subscriber as its diagnostic string.
/// @tparam T Element type.
/// @tparam M Meter type.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <nexigen::com::concepts::BoundedPayload T, nexigen::core::concepts::MeterLike M>
struct std::formatter<nexigen::com::VariableSubscriber<T, M>> : std::formatter<std::string_view> {
    /// @brief Write the subscriber diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param subscriber Subscriber to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::VariableSubscriber<T, M>& subscriber, Ctx& ctx) const {
        const std::string text = subscriber.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
