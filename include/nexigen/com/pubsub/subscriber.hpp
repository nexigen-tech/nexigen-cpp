// nexigen::com — zero-copy subscriber (change add-com-module;
// change com-transport-backend-seam; spec com/publish-subscribe "Subscriber
// receive" / "Port diagnostics").
//
// Transport-neutral facade over the private compiled backend: receive()
// returns a read-only Sample<T> view of the same slot the publisher wrote.
#pragma once

#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

namespace nexigen::com {

/// @brief Zero-copy subscriber of payload type `T` for one service.
///
/// @tparam T Payload type; constrained by `com::concepts::Message`.
/// @tparam H Optional custom header type; `void` means no header.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`.
/// @note Implements `com/publish-subscribe`: "Subscriber receive",
///       "Non-blocking overflow", and "Port diagnostics".
template <concepts::Message T, typename H = void, core::concepts::MeterLike M = core::NullMeter>
class Subscriber {
    static_assert(std::is_void_v<H> || concepts::Message<H>,
                  "the custom header must satisfy com::concepts::Message");

public:
    /// @brief Counter type produced by the supplied meter.
    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;

    /// @brief Open or create the service with the transport-default buffer.
    [[nodiscard]] static Result<Subscriber> create(Node& node, const ServiceName& name) noexcept {
        return create(node, name, PublishSubscribeOptions{});
    }

    /// @brief Open or create the service with optional service settings.
    [[nodiscard]] static Result<Subscriber> create(Node& node, const ServiceName& name,
                                                   const PublishSubscribeOptions& options,
                                                   M* meter = nullptr) noexcept {
        backend::SubscriberHandle handle = nullptr;
        const Error error = backend::pub_sub_subscriber_create(
            node.backend_handle(), name.backend_handle(), false, backend::wire_type_name<T>(),
            sizeof(T), alignof(T), backend::wire_type_name<H>(), backend::wire_type_size<H>(),
            backend::wire_type_alignment<H>(), options.max_subscribers, options.max_publishers,
            options.max_nodes, options.subscriber_max_buffer_size, options.history_size,
            options.enable_safe_overflow, options.subscriber_buffer_size,
            options.subscriber_history_request, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        Subscriber result{name, handle};
        result.bind_counters(meter);
        return result;
    }

    /// @brief Open or create the service with an explicit receiver buffer size.
    [[nodiscard]] static Result<Subscriber> create(Node& node, const ServiceName& name,
                                                   std::uint64_t buffer_size) noexcept {
        PublishSubscribeOptions options{};
        options.subscriber_buffer_size = buffer_size;
        return create(node, name, options);
    }

    /// @brief Open or create the service with explicit service maximum and buffer.
    [[nodiscard]] static Result<Subscriber> create(Node& node, const ServiceName& name,
                                                   std::uint64_t subscriber_max_buffer_size,
                                                   std::uint64_t buffer_size) noexcept {
        PublishSubscribeOptions options{};
        options.subscriber_max_buffer_size = subscriber_max_buffer_size;
        options.subscriber_buffer_size = buffer_size;
        return create(node, name, options);
    }

    /// @brief Copying is disabled: the subscriber owns the transport handle.
    Subscriber(const Subscriber&) = delete;

    /// @brief Copy assignment is disabled: the subscriber owns the transport
    ///        handle.
    Subscriber& operator=(const Subscriber&) = delete;

    /// @brief Move-construct a subscriber, transferring the transport handle.
    Subscriber(Subscriber&& other) noexcept
        : service_name_(std::move(other.service_name_)), cursors_(other.cursors_),
          meter_(other.meter_), received_(other.received_), lost_(other.lost_),
          handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a subscriber, transferring the transport handle.
    Subscriber& operator=(Subscriber&& other) noexcept {
        if (this != &other) {
            release();
            service_name_ = std::move(other.service_name_);
            cursors_ = other.cursors_;
            meter_ = other.meter_;
            received_ = other.received_;
            lost_ = other.lost_;
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned transport handle.
    ~Subscriber() { release(); }

    /// @brief Receive the next available sample.
    [[nodiscard]] Result<std::optional<Sample<T, H>>> receive() noexcept {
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
        std::uint64_t lost = 0;
        if constexpr (std::same_as<H, TransportHeader>) {
            lost = observe_sequence(*static_cast<const TransportHeader*>(user_header));
        }
        if (received_ != nullptr) {
            received_->add(1U);
        }
        if (lost_ != nullptr && lost > 0U) {
            lost_->add(lost);
        }
        return Sample<T, H>{raw, payload, user_header, lost};
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const {
        return std::format("Subscriber(service={})", service_name_.to_string());
    }

private:
    /// @brief Per-publisher lost-sample tracking state.
    struct PublisherCursor {
        std::uint64_t publisher_id{0};
        std::uint64_t last_sequence{0};
        bool valid{false};
    };

    /// @brief Compare one header against the tracked baseline.
    [[nodiscard]] std::uint64_t observe_sequence(const TransportHeader& header) noexcept {
        PublisherCursor* free_slot = nullptr;
        for (auto& cursor : cursors_) {
            if (cursor.valid && cursor.publisher_id == header.publisher_id) {
                std::uint64_t lost = 0;
                if (header.sequence > cursor.last_sequence + 1U) {
                    lost = header.sequence - cursor.last_sequence - 1U;
                }
                if (header.sequence > cursor.last_sequence) {
                    cursor.last_sequence = header.sequence;
                }
                return lost;
            }
            if (!cursor.valid && free_slot == nullptr) {
                free_slot = &cursor;
            }
        }
        if (free_slot != nullptr) {
            free_slot->publisher_id = header.publisher_id;
            free_slot->last_sequence = header.sequence;
            free_slot->valid = true;
        }
        return 0;
    }

    /// @brief Create this subscriber's counters from the supplied meter.
    void bind_counters(M* meter) noexcept {
        meter_ = meter;
        if (meter_ == nullptr) {
            return;
        }
        if (auto created = meter_->template create_counter<>("received", "1");
            created.has_value()) {
            received_ = *created;
        }
        if (auto created = meter_->template create_counter<>("lost", "1"); created.has_value()) {
            lost_ = *created;
        }
    }

    /// @brief Adopt an already-created backend subscriber.
    Subscriber(ServiceName name, backend::SubscriberHandle handle) noexcept
        : service_name_(std::move(name)), handle_(handle) {}

    /// @brief Release the owned backend handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::subscriber_drop(handle_);
            handle_ = nullptr;
        }
    }

    ServiceName service_name_;
    std::array<PublisherCursor, 16> cursors_{};
    M* meter_{nullptr};
    MeterCounter* received_{nullptr};
    MeterCounter* lost_{nullptr};
    backend::SubscriberHandle handle_{nullptr};
};

/// @brief Create a subscriber and deduce the meter type.
template <concepts::Message T, typename H = void, core::concepts::MeterLike M>
[[nodiscard]] Result<Subscriber<T, H, M>> make_subscriber(Node& node, const ServiceName& name,
                                                          const PublishSubscribeOptions& options,
                                                          M& meter) noexcept {
    return Subscriber<T, H, M>::create(node, name, options, &meter);
}

/// @brief Free helper mirroring `Subscriber::to_string()`.
template <concepts::Message T, typename H = void>
[[nodiscard]] inline std::string to_string(const Subscriber<T, H>& subscriber) {
    return subscriber.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `Subscriber` as its diagnostic string.
template <nexigen::com::concepts::Message T, typename H>
struct std::formatter<nexigen::com::Subscriber<T, H>> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::Subscriber<T, H>& subscriber, Ctx& ctx) const {
        const std::string text = subscriber.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
