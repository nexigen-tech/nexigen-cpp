// nexigen::com — typed event consumer.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_consumer_stats.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/loss_reason.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/null_meter.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace nexigen::com::detail {

/// @brief One sequence-tracker decision for the current sample.
struct SequenceObservation {
    bool has_loss{false};                        ///< Whether a loss callback is required.
    LossReason reason{LossReason::TransportGap}; ///< Loss classification.
    std::uint64_t expected_sequence{0};          ///< Expected transport sequence before the sample.
    std::uint64_t lost_count{0};                 ///< Exact lost count for `TransportGap`.
    std::uint64_t old_epoch{0};                  ///< Epoch before the observation.
    std::uint64_t new_epoch{0};                  ///< Epoch after the observation.
    bool deliver{true};                          ///< Whether the sample should be delivered.
};

/// @brief Pure transport-sequence state machine used by `EventConsumer`.
///
/// Keeping the policy in one value object makes gap, duplicate, restart, and
/// unexpected-reset branches testable without a live transport.
///
/// A single-publisher channel keeps one sequence/epoch state, so any epoch
/// change is a producer restart. A multi-publisher channel (for example the CAN
/// status service, where the receiver and the transmitter both publish) keeps
/// one state per application code: interleaved publishers do not look like a
/// restart, while a restart of one publisher is still reported against that
/// publisher.
///
/// @note Spec `com/event-system`, requirements "Transport loss detection and
///       callbacks" and "Multi-publisher sequence tracking".
class EventSequenceTracker {
public:
    /// @brief Hard upper bound on independently tracked publishers.
    static constexpr std::size_t max_tracked_publishers = 16U;

    /// @brief Construct a tracker for a channel limit.
    /// @param max_publishers Channel `max_publishers`; values above one enable
    ///        per-application tracking, values at or below one keep the
    ///        single-publisher behaviour.
    explicit EventSequenceTracker(std::uint64_t max_publishers = 1U) noexcept
        : publisher_count_(max_publishers > 1U ? (max_publishers < max_tracked_publishers
                                                      ? static_cast<std::size_t>(max_publishers)
                                                      : max_tracked_publishers)
                                               : 1U) {}

    /// @brief Observe one header and update counters.
    /// @param header Received event header.
    /// @return The decision for this sample.
    /// @note Defined in `src/com/event_sequence_tracker.cpp`.
    [[nodiscard]] SequenceObservation observe(const EventHeader& header) noexcept;

    /// @brief Current statistics.
    /// @return Counters and state.
    [[nodiscard]] const EventConsumerStats& stats() const noexcept { return stats_; }

private:
    struct PublisherState {
        std::array<char, sizeof(EventHeader::app_id)> app_id{};
        std::uint64_t epoch{0};
        std::uint64_t expected{0};
        bool tracked{false};
    };

    [[nodiscard]] static bool same_application(const PublisherState& state,
                                               const EventHeader& header) noexcept;

    [[nodiscard]] SequenceObservation observe_publisher(const EventHeader& header,
                                                        PublisherState& state) noexcept;

    void record_delivery(const EventHeader& header) noexcept;

    std::array<PublisherState, max_tracked_publishers> publishers_{};
    PublisherState overflow_{};
    std::size_t publisher_count_{1U};
    EventConsumerStats stats_{};
};

} // namespace nexigen::com::detail

namespace nexigen::com {

/// @brief Typed consumer of one event channel.
///
/// Tracks the transport sequence, invokes the event callback for delivered
/// samples, and invokes the loss callback for gaps, duplicates, unexpected
/// resets, and producer restarts. The payload reference is valid only during
/// the callback. On channels created with `max_publishers` greater than one,
/// sequence and epoch are tracked per application code so interleaved
/// publishers are not reported as restarts.
///
/// @tparam T Event payload; constrained by `concepts::EventPayload`.
/// @tparam OnEvent Callable invoked as `(const EventHeader&, const T&)`.
/// @tparam OnLoss Callable invoked as `(const LossInfo&)`.
/// @tparam M Meter type satisfying `core::concepts::MeterLike`; defaults to
///         `core::NullMeter`, which creates no counters.
/// @note Spec `com/event-system`, requirements "Transport loss detection and
///       callbacks" and "Consumer waiting and multiplexing".
template <concepts::EventPayload T, class OnEvent, class OnLoss,
          core::concepts::MeterLike M = core::NullMeter>
class EventConsumer final : public IEventConsumer {
public:
    /// @brief Create the subscriber and listener for one channel.
    /// @param node Node that owns the transport membership.
    /// @param name Service name shared with the producer.
    /// @param config Channel limits; must match the producer's configuration.
    /// @param on_event Event callback.
    /// @param on_loss Loss callback.
    /// @param meter Optional borrowed meter for consumer counters; `nullptr`
    ///        (the default) disables counter creation.
    /// @return Consumer, or a mapped `com::Error`/`InvalidArgument`.
    [[nodiscard]] static Result<EventConsumer> create(Node& node, ServiceName name,
                                                      const ChannelConfig& config, OnEvent on_event,
                                                      OnLoss on_loss, M* meter = nullptr) noexcept {
        const Status valid = config.validate();
        if (!valid.has_value()) {
            return std::unexpected(valid.error());
        }
        auto subscriber =
            Subscriber<T, EventHeader>::create(node, name, config.publish_subscribe_options());
        if (!subscriber.has_value()) {
            return std::unexpected(subscriber.error());
        }
        auto listener = EventListener::create(node, name, config.event_options());
        if (!listener.has_value()) {
            return std::unexpected(listener.error());
        }
        EventConsumer result{std::move(name),     std::move(*subscriber), std::move(*listener),
                             std::move(on_event), std::move(on_loss),     config.max_publishers};
        result.bind_counters(meter);
        return result;
    }

    EventConsumer(const EventConsumer&) = delete;
    EventConsumer& operator=(const EventConsumer&) = delete;
    /// @brief Move-construct a consumer, transferring the transport handles.
    EventConsumer(EventConsumer&&) noexcept = default;
    /// @brief Move-assign a consumer, transferring the transport handles.
    /// @return This consumer.
    EventConsumer& operator=(EventConsumer&&) noexcept = default;
    ~EventConsumer() override = default;

    /// @brief Drain every currently queued event.
    /// @return Empty status, or the first receive/callback failure.
    [[nodiscard]] Status drain() noexcept override {
        while (true) {
            auto received = subscriber_.receive();
            if (!received.has_value()) {
                return std::unexpected(received.error());
            }
            auto& pending = *received;
            if (!pending.has_value()) {
                return {};
            }
            auto sample = std::move(*pending);
            handle(sample.user_header(), sample.payload());
        }
    }

    /// @brief Consume pending listener activations without blocking.
    /// @return Empty status, or the mapped listener error.
    [[nodiscard]] Status consume_activation() noexcept override {
        auto consumed = listener_.try_wait([](EventId) {});
        if (!consumed.has_value()) {
            return std::unexpected(consumed.error());
        }
        return {};
    }

    /// @brief Block until one notification batch arrives, then drain.
    ///
    /// There is no timeout and no programmatic wake; use `EventConsumerSet`
    /// for managed stop, timeout, or multiplexing.
    /// @return Empty status, or a wait/receive failure.
    [[nodiscard]] Status wait() noexcept {
        if (attached_to_set_) {
            return std::unexpected(Error::InvalidState);
        }
        const std::uint64_t before = tracker_.stats().received;
        const auto drained = drain();
        if (!drained.has_value()) {
            return drained;
        }
        if (tracker_.stats().received != before) {
            return {};
        }
        Status drain_status{};
        auto callback = [this, &drain_status](EventId /*id*/) {
            if (drain_status.has_value()) {
                drain_status = drain();
            }
        };
        auto waited = listener_.blocking_wait(callback);
        if (!waited.has_value()) {
            return waited;
        }
        return drain_status;
    }

    /// @brief The listener used for multiplexing.
    /// @return Borrowed listener.
    [[nodiscard]] const EventListener& listener() const noexcept override { return listener_; }

    /// @brief Whether this consumer is attached to a set.
    /// @return `true` while set-attached.
    [[nodiscard]] bool attached_to_set() const noexcept override { return attached_to_set_; }

    /// @brief Set or clear the set-attached state.
    /// @param attached New state.
    void set_attached_to_set(bool attached) noexcept override { attached_to_set_ = attached; }

    /// @brief Consumer statistics.
    /// @return Current counters.
    [[nodiscard]] const EventConsumerStats& stats() const noexcept { return tracker_.stats(); }

    /// @brief Number of delivered events.
    /// @return Cumulative delivered count.
    [[nodiscard]] std::uint64_t received() const noexcept override {
        return tracker_.stats().received;
    }

    /// @brief Render the cold-path diagnostic string.
    /// @return Human-readable consumer state.
    [[nodiscard]] std::string to_string() const override {
        return std::format("EventConsumer(service={}, received={}, lost={}, duplicates={}, "
                           "resets={}, restarts={})",
                           service_name_.to_string(), tracker_.stats().received,
                           tracker_.stats().transport_lost, tracker_.stats().duplicates,
                           tracker_.stats().unexpected_resets, tracker_.stats().restarts);
    }

private:
    EventConsumer(ServiceName name, Subscriber<T, EventHeader> subscriber, EventListener listener,
                  OnEvent on_event, OnLoss on_loss, std::uint64_t max_publishers) noexcept
        : service_name_(std::move(name)), subscriber_(std::move(subscriber)),
          listener_(std::move(listener)), on_event_(std::move(on_event)),
          on_loss_(std::move(on_loss)), tracker_(max_publishers) {}

    void handle(const EventHeader& header, const T& payload) {
        const auto observation = tracker_.observe(header);
        if (observation.has_loss) {
            if (lost_ != nullptr && observation.lost_count > 0U) {
                lost_->add(observation.lost_count);
            }
            if (duplicates_ != nullptr && observation.reason == LossReason::Duplicate) {
                duplicates_->add(1U);
            }
            LossInfo info{};
            info.reason = observation.reason;
            info.expected_sequence = observation.expected_sequence;
            info.actual_sequence = header.sequence_id;
            info.lost_count = observation.lost_count;
            info.old_epoch = observation.old_epoch;
            info.new_epoch = observation.new_epoch;
            info.actual_timestamp_ns = header.timestamp_ns;
            info.actual_timestamp_domain =
                header.domain_id == 0U ? TimestampDomain::MonotonicRaw : TimestampDomain::Hardware;
            on_loss_(info);
        }
        if (observation.deliver) {
            if (received_ != nullptr) {
                received_->add(1U);
            }
            on_event_(header, payload);
        }
    }

    /// @brief Create this consumer's counters from the supplied meter.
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
        if (auto created = meter_->template create_counter<>("duplicates", "1");
            created.has_value()) {
            duplicates_ = *created;
        }
    }

    using MeterCounter =
        std::remove_cvref_t<decltype(**std::declval<M&>().template create_counter<>("", ""))>;
    M* meter_{nullptr};
    MeterCounter* received_{nullptr};
    MeterCounter* lost_{nullptr};
    MeterCounter* duplicates_{nullptr};
    ServiceName service_name_;
    Subscriber<T, EventHeader> subscriber_;
    EventListener listener_;
    OnEvent on_event_;
    OnLoss on_loss_;
    detail::EventSequenceTracker tracker_{};
    bool attached_to_set_{false};
};

} // namespace nexigen::com

/// @brief Formats an event consumer as its diagnostic string.
template <nexigen::com::concepts::EventPayload T, class OnEvent, class OnLoss>
struct std::formatter<nexigen::com::EventConsumer<T, OnEvent, OnLoss>>
    : std::formatter<std::string_view> {
    /// @brief Write the consumer diagnostic into the format context.
    /// @tparam Ctx Format context type.
    /// @param consumer Consumer to format.
    /// @param ctx Output context.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::com::EventConsumer<T, OnEvent, OnLoss>& consumer, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(consumer.to_string(), ctx);
    }
};
