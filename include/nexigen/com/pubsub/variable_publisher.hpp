// nexigen::com — bounded variable-size publisher (change
// video-as-com-stream; spec com/publish-subscribe "Variable-size payload
// publication").
//
// A VariablePublisher loans a shared-memory slot with an explicit element
// count up to `max_payload_bytes` and sends it with the caller's data. The
// transport delivers the exact sample length: no fixed-size padding and no
// compile-time worst-case payload.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string>
#include <string_view>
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
#include <nexigen/com/pubsub/variable_sample_mut.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy publisher of a bounded variable-size payload.
///
/// The producing endpoint of a service whose samples have a runtime length.
/// The publisher declares `max_payload_bytes`; each sample carries its explicit
/// length and the subscriber receives exactly those bytes. Delivery is always
/// non-blocking with the discard policy, matching the fixed-size `Publisher`.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication". All publication calls must come from one thread.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M = core::NullMeter>
class VariablePublisher {
public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create a variable-size service and create the publisher.
    ///
    /// The publisher declares the largest sample it may loan and the runtime
    /// payload type name shared with the subscriber. A zero or too-small
    /// `max_payload_bytes` is rejected before any transport state is created.
    ///
    /// @param node Node that owns this process's transport membership.
    /// @param name Valid service name shared with the subscriber.
    /// @param options Payload bound and runtime type name.
    /// @param service_options Optional service-level settings.
    /// @param meter Optional borrowed meter for publisher counters.
    /// @return The constructed publisher, or a mapped `com::Error`.
    /// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
    ///       publication".
    [[nodiscard]] static Result<VariablePublisher>
    create(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
           const PublishSubscribeOptions& service_options = {}, M* meter = nullptr) noexcept {
        if (options.max_payload_bytes < sizeof(T) || options.type_name.empty()) {
            return std::unexpected(Error::InvalidArgument);
        }
        const std::uint64_t max_elements = options.max_payload_bytes / sizeof(T);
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
        auto publisher = service->publisher_builder()
                             .initial_max_slice_len(max_elements)
                             .backpressure_strategy(iox2::BackpressureStrategy::DiscardData)
                             .create();
        if (!publisher) {
            return std::unexpected(detail::map_error(publisher.error()));
        }
        VariablePublisher result{name, max_elements, std::move(*publisher)};
        result.bind_counters(meter);
        return result;
    }

    VariablePublisher(const VariablePublisher&) = delete;
    VariablePublisher& operator=(const VariablePublisher&) = delete;

    /// @brief Move-construct a publisher, transferring the transport handle.
    ///
    /// `std::atomic` is not movable, so the telemetry counters are copied from
    /// `other` instead of moved; the transport handle itself is moved.
    ///
    /// @param other Source publisher; left without a transport handle.
    VariablePublisher(VariablePublisher&& other) noexcept
        : service_name_(std::move(other.service_name_)), max_elements_(other.max_elements_),
          meter_(other.meter_), published_(other.published_),
          publish_failed_(other.publish_failed_), evicted_(other.evicted_),
          inner_(std::move(other.inner_)) {
        telemetry_.queued_samples_.store(
            other.telemetry_.queued_samples_.load(std::memory_order_relaxed),
            std::memory_order_relaxed);
        telemetry_.lost_samples_.store(
            other.telemetry_.lost_samples_.load(std::memory_order_relaxed),
            std::memory_order_relaxed);
        telemetry_.send_count_.store(other.telemetry_.send_count_.load(std::memory_order_relaxed),
                                     std::memory_order_relaxed);
        telemetry_.peak_recipients_.store(
            other.telemetry_.peak_recipients_.load(std::memory_order_relaxed),
            std::memory_order_relaxed);
    }

    /// @brief Move-assign a publisher, transferring the transport handle.
    ///
    /// The destination's current transport handle is released and its telemetry
    /// counters are replaced by `other`'s. Self-assignment is a no-op.
    ///
    /// @param other Source publisher; left without a transport handle.
    /// @return This publisher.
    VariablePublisher& operator=(VariablePublisher&& other) noexcept {
        if (this != &other) {
            service_name_ = std::move(other.service_name_);
            max_elements_ = other.max_elements_;
            meter_ = other.meter_;
            published_ = other.published_;
            publish_failed_ = other.publish_failed_;
            evicted_ = other.evicted_;
            inner_ = std::move(other.inner_);
            telemetry_.queued_samples_.store(
                other.telemetry_.queued_samples_.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            telemetry_.lost_samples_.store(
                other.telemetry_.lost_samples_.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            telemetry_.send_count_.store(
                other.telemetry_.send_count_.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            telemetry_.peak_recipients_.store(
                other.telemetry_.peak_recipients_.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
        }
        return *this;
    }

    /// @brief Borrow an uninitialized slot with an explicit element count.
    ///
    /// @param elements Number of elements the sample will carry; must not
    ///        exceed the declared maximum.
    /// @return The borrowed slot, or `InvalidArgument` when oversized, or a
    ///         mapped loan error.
    /// @note The slot is returned to the pool when dropped without sending.
    [[nodiscard]] Result<VariableSampleMut<T>> loan(std::uint64_t elements) noexcept {
        if (elements > max_elements_) {
            return std::unexpected(Error::InvalidArgument);
        }
        auto loaned = inner_.loan_slice_uninit(elements);
        if (!loaned) {
            return std::unexpected(detail::map_error(loaned.error()));
        }
        return VariableSampleMut<T>{std::move(*loaned)};
    }

    /// @brief Hand an initialized variable-size sample to every subscriber.
    ///
    /// @param sample Sample produced by `loan()` and filled in place.
    /// @return Empty `Status` on success, or a mapped `com::Error`.
    /// @note Delivery is non-blocking with the discard policy.
    [[nodiscard]] Status send(VariableSampleMut<T> sample) noexcept {
        auto initialized = iox2::assume_init(std::move(sample.handle()));
        auto sent = iox2::send(std::move(initialized));
        if (!sent) {
            if (publish_failed_ != nullptr) {
                publish_failed_->add(1U);
            }
            return std::unexpected(detail::map_error(sent.error()));
        }
        record_delivery(*sent);
        return {};
    }

    /// @brief Publish a caller-owned payload in one call.
    ///
    /// The transport loans a slot of exactly `payload.size()` elements, copies
    /// the caller's bytes once, and sends. An oversized payload is rejected
    /// before any transport state changes.
    ///
    /// @param payload Exact sample elements.
    /// @return Empty `Status` on success, or `InvalidArgument`/a mapped error.
    /// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
    ///       publication": allocation-free and non-blocking.
    [[nodiscard]] Status send_copy(std::span<const T> payload) noexcept {
        if (payload.size() > max_elements_) {
            return std::unexpected(Error::InvalidArgument);
        }
        auto loaned = loan(static_cast<std::uint64_t>(payload.size()));
        if (!loaned) {
            return std::unexpected(loaned.error());
        }
        auto destination = loaned->payload();
        if (!payload.empty()) {
            std::memcpy(destination.data(), payload.data(), payload.size_bytes());
        }
        return send(std::move(*loaned));
    }

    /// @brief Largest sample this publisher may loan.
    /// @return The declared maximum in bytes.
    [[nodiscard]] std::uint64_t max_payload_bytes() const noexcept {
        return max_elements_ * sizeof(T);
    }

    /// @brief Cumulative number of samples evicted by the discard policy.
    /// @return Monotonic total of evicted samples.
    [[nodiscard]] std::uint64_t lost_samples() const noexcept {
        return telemetry_.lost_samples_.load(std::memory_order_relaxed);
    }

    /// @brief Render the cold-path diagnostic string.
    /// @return `VariablePublisher(service=..., sent=..., max_payload_bytes=...)`.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        return std::format(
            "VariablePublisher(service={}, sent={}, queued={}, lost={}, max_payload_bytes={})",
            service_name_.to_string(), telemetry_.send_count_.load(std::memory_order_relaxed),
            telemetry_.queued_samples_.load(std::memory_order_relaxed),
            telemetry_.lost_samples_.load(std::memory_order_relaxed), max_payload_bytes());
    }

private:
    /// @brief Per-publisher publication and lag counters.
    struct alignas(64) Telemetry {
        std::atomic<std::uint64_t> queued_samples_{0};  ///< Full-queue events.
        std::atomic<std::uint64_t> lost_samples_{0};    ///< Samples evicted.
        std::atomic<std::uint64_t> send_count_{0};      ///< Successful publications.
        std::atomic<std::uint64_t> peak_recipients_{0}; ///< Highest delivery count.
    };

    /// @brief Update the publication and eviction telemetry after a delivery.
    /// @param delivered Number of subscribers that received the sample.
    void record_delivery(std::uint64_t delivered) noexcept {
        telemetry_.send_count_.fetch_add(1, std::memory_order_relaxed);
        if (published_ != nullptr) {
            published_->add(1U);
        }
        const std::uint64_t peak = telemetry_.peak_recipients_.load(std::memory_order_relaxed);
        if (delivered < peak) {
            telemetry_.lost_samples_.fetch_add(peak - delivered, std::memory_order_relaxed);
            telemetry_.queued_samples_.fetch_add(1, std::memory_order_relaxed);
            if (evicted_ != nullptr) {
                evicted_->add(peak - delivered);
            }
        } else if (delivered > peak) {
            telemetry_.peak_recipients_.store(delivered, std::memory_order_relaxed);
        }
    }

    /// @brief Create this publisher's counters from the supplied meter.
    /// @param meter Borrowed meter; may be `nullptr`.
    void bind_counters(M* meter) noexcept {
        meter_ = meter;
        if (meter_ == nullptr) {
            return;
        }
        if (auto created = meter_->template create_counter<>("published", "1");
            created.has_value()) {
            published_ = *created;
        }
        if (auto created = meter_->template create_counter<>("publish_failed", "1");
            created.has_value()) {
            publish_failed_ = *created;
        }
        if (auto created = meter_->template create_counter<>("evicted", "1"); created.has_value()) {
            evicted_ = *created;
        }
    }

    /// @brief Adopt an already-created transport publisher.
    /// @param name Service name retained for `to_string()`.
    /// @param max_elements Declared maximum element count.
    /// @param inner Transport publisher returned by the builder.
    VariablePublisher(
        ServiceName name, std::uint64_t max_elements,
        iox2::Publisher<iox2::ServiceType::Ipc, detail::VariablePayloadSlice, void> inner) noexcept
        : service_name_(std::move(name)), max_elements_(max_elements), inner_(std::move(inner)) {}

    ServiceName service_name_;              ///< Service identity rendered by `to_string()`.
    std::uint64_t max_elements_{0};         ///< Declared maximum element count.
    M* meter_{nullptr};                     ///< Borrowed meter; outlives the publisher.
    MeterCounter* published_{nullptr};      ///< Successful publications.
    MeterCounter* publish_failed_{nullptr}; ///< Failed publications.
    MeterCounter* evicted_{nullptr};        ///< Evicted samples.
    iox2::Publisher<iox2::ServiceType::Ipc, detail::VariablePayloadSlice, void>
        inner_;             ///< Owned transport handle.
    Telemetry telemetry_{}; ///< Publication and lag counters.
};

/// @brief Create a variable-size publisher and deduce the meter type.
/// @tparam T Element type.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`.
/// @return The publisher, or a mapped `com::Error`.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M>
[[nodiscard]] Result<VariablePublisher<T, M>>
make_variable_publisher(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
                        const PublishSubscribeOptions& service_options, M& meter) noexcept {
    return VariablePublisher<T, M>::create(node, name, options, service_options, &meter);
}

/// @brief Free helper mirroring `VariablePublisher::to_string()`.
/// @tparam T Element type.
/// @tparam M Meter type.
/// @param publisher Publisher to render.
/// @return The diagnostic string.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
template <concepts::BoundedPayload T, core::concepts::MeterLike M>
[[nodiscard]] inline std::string to_string(const VariablePublisher<T, M>& publisher) {
    return publisher.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable-size publisher as its diagnostic string.
/// @tparam T Element type.
/// @tparam M Meter type.
/// @note Mandate 11 (universal `std::formatter`); allocates, so cold path only.
template <nexigen::com::concepts::BoundedPayload T, nexigen::core::concepts::MeterLike M>
struct std::formatter<nexigen::com::VariablePublisher<T, M>> : std::formatter<std::string_view> {
    /// @brief Write the publisher diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param publisher Publisher to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::VariablePublisher<T, M>& publisher, Ctx& ctx) const {
        const std::string text = publisher.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
