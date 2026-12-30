// nexigen::com — zero-copy publisher (change add-com-module;
// change com-transport-backend-seam; spec com/publish-subscribe "Zero-copy
// publication" / "Port diagnostics").
//
// Transport-neutral facade over the private compiled backend: loan_uninit()
// borrows a slot, write_payload() constructs in place, send() hands the slot
// over. send_copy() is the single-call alternative for worker-owned,
// trivially copyable payloads.
#pragma once

#include <atomic>
#include <cstdint>
#include <format>
#include <new>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/sample_mut.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy publisher of payload type `T` for one service.
///
/// @tparam T Payload type. Must satisfy `com::concepts::Message`.
/// @tparam H Optional user-header type published alongside the payload.
///         `void` (the default) means no header; a non-void `H` must also
///         satisfy `com::concepts::Message`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Implements `com/publish-subscribe`: "Zero-copy publication",
///       "Non-blocking overflow", "Subscriber lag telemetry", and
///       "Port diagnostics".
template <concepts::Message T, typename H = void, core::concepts::MeterLike M = core::NullMeter>
class Publisher {
    static_assert(std::is_void_v<H> || concepts::Message<H>,
                  "the custom header must satisfy com::concepts::Message");

public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create the service on `node` and create the publisher.
    [[nodiscard]] static Result<Publisher> create(Node& node, const ServiceName& name) noexcept {
        return create(node, name, PublishSubscribeOptions{});
    }

    /// @brief Open or create the service with optional service settings.
    [[nodiscard]] static Result<Publisher> create(Node& node, const ServiceName& name,
                                                  const PublishSubscribeOptions& options,
                                                  M* meter = nullptr) noexcept {
        backend::PublisherHandle handle = nullptr;
        const Error error = backend::pub_sub_publisher_create(
            node.backend_handle(), name.backend_handle(), false, backend::wire_type_name<T>(),
            sizeof(T), alignof(T), backend::wire_type_name<H>(), backend::wire_type_size<H>(),
            backend::wire_type_alignment<H>(), options.max_subscribers, options.max_publishers,
            options.max_nodes, options.subscriber_max_buffer_size, options.history_size,
            options.enable_safe_overflow, 0U, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        Publisher result{name, handle};
        result.bind_counters(meter);
        return result;
    }

    /// @brief Open or create the service with an explicit subscriber buffer depth.
    [[nodiscard]] static Result<Publisher>
    create(Node& node, const ServiceName& name, std::uint64_t subscriber_max_buffer_size) noexcept {
        PublishSubscribeOptions options{};
        options.subscriber_max_buffer_size = subscriber_max_buffer_size;
        return create(node, name, options);
    }

    /// @brief Copying is disabled: the publisher owns the transport handle.
    Publisher(const Publisher&) = delete;

    /// @brief Copy assignment is disabled: the publisher owns the transport
    ///        handle.
    Publisher& operator=(const Publisher&) = delete;

    /// @brief Move-construct a publisher, transferring the transport handle.
    Publisher(Publisher&& other) noexcept
        : service_name_(std::move(other.service_name_)), meter_(other.meter_),
          published_(other.published_), publish_failed_(other.publish_failed_),
          evicted_(other.evicted_), handle_(std::exchange(other.handle_, nullptr)) {
        copy_telemetry(other);
    }

    /// @brief Move-assign a publisher, transferring the transport handle.
    Publisher& operator=(Publisher&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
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
    ~Publisher() { release(); }

    /// @brief Borrow an uninitialized slot from the shared-memory pool.
    [[nodiscard]] Result<SampleMutUninit<T, H>> loan_uninit() noexcept {
        backend::SampleMutHandle sample = nullptr;
        void* payload = nullptr;
        void* user_header = nullptr;
        std::uint64_t elements = 0;
        const Error error =
            backend::pub_sub_loan(handle_, 1U, &sample, &payload, &user_header, &elements);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        if constexpr (!std::is_void_v<H>) {
            new (user_header) H();
        }
        return SampleMutUninit<T, H>{sample, payload, user_header};
    }

    /// @brief Hand an initialized sample over to every subscriber.
    [[nodiscard]] Status send(SampleMut<T, H> sample) noexcept {
        backend::SampleMutHandle raw = sample.handle_;
        sample.handle_ = nullptr;
        sample.payload_ = nullptr;
        sample.user_header_ = nullptr;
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

    /// @brief Publish a caller-owned payload in one transport call.
    [[nodiscard]] Status send_copy(const T& payload) noexcept {
        std::uint64_t delivered = 0;
        const Error error = backend::pub_sub_send_copy(handle_, &payload, sizeof(T), &delivered);
        if (error != Error::Ok) {
            if (publish_failed_ != nullptr) {
                publish_failed_->add(1U);
            }
            return std::unexpected(error);
        }
        record_delivery(delivered);
        return {};
    }

    /// @brief Publish a caller-owned payload with an explicit user header.
    template <class Header = H>
        requires(!std::is_void_v<Header>)
    [[nodiscard]] Status send_copy(const T& payload, const Header& header) noexcept {
        auto loaned = loan_uninit();
        if (!loaned) {
            return std::unexpected(loaned.error());
        }
        auto sample = (*loaned).write_payload(payload);
        sample.template user_header_mut<Header>() = header;
        return send(std::move(sample));
    }

    /// @brief Cumulative number of samples evicted by the discard policy.
    [[nodiscard]] std::uint64_t lost_samples() const noexcept {
        return telemetry_.lost_samples_.load(std::memory_order_relaxed);
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("Publisher(service={}, sent={}, queued={}, lost={})",
                           service_name_.to_string(),
                           telemetry_.send_count_.load(std::memory_order_relaxed),
                           telemetry_.queued_samples_.load(std::memory_order_relaxed),
                           telemetry_.lost_samples_.load(std::memory_order_relaxed));
    }

private:
    /// @brief Update the publication and eviction telemetry after a delivery.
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

    /// @brief Adopt an already-created backend publisher.
    Publisher(ServiceName name, backend::PublisherHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle) {}

    /// @brief Copy telemetry atomics from a moved-from publisher.
    void copy_telemetry(const Publisher& other) noexcept {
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

    /// @brief Release the owned backend handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::publisher_drop(handle_);
            handle_ = nullptr;
        }
    }

    /// @brief Per-publisher publication and lag counters.
    struct alignas(64) Telemetry {
        std::atomic<std::uint64_t> queued_samples_{0};
        std::atomic<std::uint64_t> lost_samples_{0};
        std::atomic<std::uint64_t> send_count_{0};
        std::atomic<std::uint64_t> peak_recipients_{0};
    };

    /// @brief Create this publisher's counters from the supplied meter.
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

    ServiceName service_name_;
    M* meter_{nullptr};
    MeterCounter* published_{nullptr};
    MeterCounter* publish_failed_{nullptr};
    MeterCounter* evicted_{nullptr};
    backend::PublisherHandle handle_{nullptr};
    Telemetry telemetry_{};
};

/// @brief Create a publisher and deduce the meter type.
template <concepts::Message T, typename H = void, core::concepts::MeterLike M>
[[nodiscard]] Result<Publisher<T, H, M>> make_publisher(Node& node, const ServiceName& name,
                                                        const PublishSubscribeOptions& options,
                                                        M& meter) noexcept {
    return Publisher<T, H, M>::create(node, name, options, &meter);
}

/// @brief Free helper mirroring `Publisher::to_string()`.
template <concepts::Message T, typename H = void>
[[nodiscard]] inline std::string to_string(const Publisher<T, H>& publisher) {
    return publisher.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `Publisher` as its diagnostic string.
template <nexigen::com::concepts::Message T, typename H>
struct std::formatter<nexigen::com::Publisher<T, H>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::Publisher<T, H>& publisher, Ctx& ctx) const {
        const std::string text = publisher.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
