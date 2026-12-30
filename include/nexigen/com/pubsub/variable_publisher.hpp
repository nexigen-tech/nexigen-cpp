// nexigen::com — bounded variable-size publisher (change
// video-as-com-stream; change com-transport-backend-seam; spec
// com/publish-subscribe "Variable-size payload publication").
//
// A VariablePublisher loans a transport slot with an explicit element count up
// to `max_payload_bytes` and sends it with the caller's data. The transport
// delivers the exact sample length: no fixed-size padding and no compile-time
// worst-case payload.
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

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/variable_sample_mut.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy publisher of a bounded variable-size payload.
///
/// @tparam T Trivially-copyable element type; defaults to `std::byte`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Spec `com/publish-subscribe`, requirement "Variable-size payload
///       publication".
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M = core::NullMeter>
class VariablePublisher {
public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create a variable-size service and create the publisher.
    [[nodiscard]] static Result<VariablePublisher>
    create(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
           const PublishSubscribeOptions& service_options = {}, M* meter = nullptr) noexcept {
        if (options.max_payload_bytes < sizeof(T) || options.type_name.empty()) {
            return std::unexpected(Error::InvalidArgument);
        }
        const std::uint64_t max_elements = options.max_payload_bytes / sizeof(T);
        const std::string type_name(options.type_name);
        backend::PublisherHandle handle = nullptr;
        const Error error = backend::pub_sub_publisher_create(
            node.backend_handle(), name.backend_handle(), true, type_name.c_str(), 1U, 1U,
            backend::wire_type_name<void>(), 0U, 1U, service_options.max_subscribers,
            service_options.max_publishers, service_options.max_nodes,
            service_options.subscriber_max_buffer_size, service_options.history_size,
            service_options.enable_safe_overflow, max_elements, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        VariablePublisher result{name, max_elements, handle};
        result.bind_counters(meter);
        return result;
    }

    VariablePublisher(const VariablePublisher&) = delete;
    VariablePublisher& operator=(const VariablePublisher&) = delete;

    /// @brief Move-construct a publisher, transferring the transport handle.
    VariablePublisher(VariablePublisher&& other) noexcept
        : service_name_(std::move(other.service_name_)), max_elements_(other.max_elements_),
          meter_(other.meter_), published_(other.published_),
          publish_failed_(other.publish_failed_), evicted_(other.evicted_),
          handle_(std::exchange(other.handle_, nullptr)) {
        copy_telemetry(other);
    }

    /// @brief Move-assign a publisher, transferring the transport handle.
    VariablePublisher& operator=(VariablePublisher&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            max_elements_ = other.max_elements_;
            meter_ = other.meter_;
            published_ = other.published_;
            publish_failed_ = other.publish_failed_;
            evicted_ = other.evicted_;
            handle_ = std::exchange(other.handle_, nullptr);
            copy_telemetry(other);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~VariablePublisher() { release(); }

    /// @brief Borrow an uninitialized slot with an explicit element count.
    [[nodiscard]] Result<VariableSampleMut<T>> loan(std::uint64_t elements) noexcept {
        if (elements > max_elements_) {
            return std::unexpected(Error::InvalidArgument);
        }
        backend::SampleMutHandle sample = nullptr;
        void* payload = nullptr;
        void* user_header = nullptr;
        std::uint64_t actual_elements = 0;
        const Error error = backend::pub_sub_loan(handle_, elements, &sample, &payload,
                                                  &user_header, &actual_elements);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return VariableSampleMut<T>{sample, payload, static_cast<std::size_t>(actual_elements)};
    }

    /// @brief Hand an initialized variable-size sample to every subscriber.
    [[nodiscard]] Status send(VariableSampleMut<T> sample) noexcept {
        backend::SampleMutHandle raw = sample.handle_;
        sample.handle_ = nullptr;
        sample.payload_ = nullptr;
        std::uint64_t delivered = 0;
        const Error error = backend::pub_sub_send(handle_, raw, &delivered);
        if (error != Error::Ok) {
            if (publish_failed_ != nullptr) {
                publish_failed_->add(1U);
            }
            return std::unexpected(error);
        }
        record_delivery(delivered);
        return {};
    }

    /// @brief Publish a caller-owned payload in one call.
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
    [[nodiscard]] std::uint64_t max_payload_bytes() const noexcept {
        return max_elements_ * sizeof(T);
    }

    /// @brief Cumulative number of samples evicted by the discard policy.
    [[nodiscard]] std::uint64_t lost_samples() const noexcept {
        return telemetry_.lost_samples_.load(std::memory_order_relaxed);
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format(
            "VariablePublisher(service={}, sent={}, queued={}, lost={}, max_payload_bytes={})",
            service_name_.to_string(), telemetry_.send_count_.load(std::memory_order_relaxed),
            telemetry_.queued_samples_.load(std::memory_order_relaxed),
            telemetry_.lost_samples_.load(std::memory_order_relaxed), max_payload_bytes());
    }

private:
    struct alignas(64) Telemetry {
        std::atomic<std::uint64_t> queued_samples_{0};
        std::atomic<std::uint64_t> lost_samples_{0};
        std::atomic<std::uint64_t> send_count_{0};
        std::atomic<std::uint64_t> peak_recipients_{0};
    };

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

    VariablePublisher(ServiceName name, std::uint64_t max_elements,
                      backend::PublisherHandle handle) noexcept
        : service_name_(std::move(name)), max_elements_(max_elements), handle_(handle) {}

    void copy_telemetry(const VariablePublisher& other) noexcept {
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

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::publisher_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    std::uint64_t max_elements_{0};
    M* meter_{nullptr};
    MeterCounter* published_{nullptr};
    MeterCounter* publish_failed_{nullptr};
    MeterCounter* evicted_{nullptr};
    backend::PublisherHandle handle_{nullptr};
    Telemetry telemetry_{};
};

/// @brief Create a variable-size publisher and deduce the meter type.
template <concepts::BoundedPayload T = std::byte, core::concepts::MeterLike M>
[[nodiscard]] Result<VariablePublisher<T, M>>
make_variable_publisher(Node& node, const ServiceName& name, const VariablePayloadOptions& options,
                        const PublishSubscribeOptions& service_options, M& meter) noexcept {
    return VariablePublisher<T, M>::create(node, name, options, service_options, &meter);
}

/// @brief Free helper mirroring `VariablePublisher::to_string()`.
template <concepts::BoundedPayload T, core::concepts::MeterLike M>
[[nodiscard]] inline std::string to_string(const VariablePublisher<T, M>& publisher) {
    return publisher.to_string();
}

} // namespace nexigen::com

/// @brief Formats a variable-size publisher as its diagnostic string.
template <nexigen::com::concepts::BoundedPayload T, nexigen::core::concepts::MeterLike M>
struct std::formatter<nexigen::com::VariablePublisher<T, M>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::VariablePublisher<T, M>& publisher, Ctx& ctx) const {
        const std::string text = publisher.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
