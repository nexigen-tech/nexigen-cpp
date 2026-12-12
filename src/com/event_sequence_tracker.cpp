// nexigen::com::detail — compiled transport-sequence state machine (change
// com-compiled-units, task 3.3). The policy stays one value object; only its
// body moved out of the header.
#include <nexigen/com/event_sequence_tracker.hpp>

#include <cstring>

namespace nexigen::com::detail {

SequenceObservation EventSequenceTracker::observe(const EventHeader& header) noexcept {
    if (publisher_count_ == 1U) {
        return observe_publisher(header, publishers_[0]);
    }
    for (std::size_t index = 0U; index < publisher_count_; ++index) {
        if (publishers_[index].tracked && same_application(publishers_[index], header)) {
            return observe_publisher(header, publishers_[index]);
        }
    }
    for (std::size_t index = 0U; index < publisher_count_; ++index) {
        if (!publishers_[index].tracked) {
            std::memcpy(publishers_[index].app_id.data(), header.app_id, sizeof(header.app_id));
            return observe_publisher(header, publishers_[index]);
        }
    }
    return observe_publisher(header, overflow_);
}

bool EventSequenceTracker::same_application(const PublisherState& state,
                                            const EventHeader& header) noexcept {
    return std::memcmp(state.app_id.data(), header.app_id, sizeof(header.app_id)) == 0;
}

SequenceObservation EventSequenceTracker::observe_publisher(const EventHeader& header,
                                                            PublisherState& state) noexcept {
    SequenceObservation observation{};
    observation.expected_sequence = state.expected;
    observation.old_epoch = state.epoch;
    observation.new_epoch = header.producer_epoch;

    if (!state.tracked) {
        state.tracked = true;
        state.epoch = header.producer_epoch;
        state.expected = header.sequence_id + 1U;
        if (!stats_.has_received) {
            stats_.has_received = true;
            stats_.first_sequence = header.sequence_id;
            stats_.history_skipped = header.sequence_id;
        }
        record_delivery(header);
        return observation;
    }

    if (header.producer_epoch != state.epoch) {
        observation.has_loss = true;
        observation.reason = LossReason::ProducerRestart;
        ++stats_.restarts;
        state.epoch = header.producer_epoch;
        state.expected = header.sequence_id + 1U;
        record_delivery(header);
        return observation;
    }

    if (header.sequence_id == state.expected) {
        ++state.expected;
        record_delivery(header);
        return observation;
    }

    if (header.sequence_id > state.expected) {
        observation.has_loss = true;
        observation.reason = LossReason::TransportGap;
        observation.lost_count = header.sequence_id - state.expected;
        stats_.transport_lost += observation.lost_count;
        state.expected = header.sequence_id + 1U;
        record_delivery(header);
        return observation;
    }

    if (header.sequence_id == 0U && state.expected > 1U) {
        observation.has_loss = true;
        observation.reason = LossReason::UnexpectedSequenceReset;
        ++stats_.unexpected_resets;
        state.expected = 1U;
        record_delivery(header);
        return observation;
    }

    observation.has_loss = true;
    observation.reason = LossReason::Duplicate;
    observation.deliver = false;
    ++stats_.duplicates;
    return observation;
}

void EventSequenceTracker::record_delivery(const EventHeader& header) noexcept {
    ++stats_.received;
    stats_.last_sequence = header.sequence_id;
    stats_.current_epoch = header.producer_epoch;
}

} // namespace nexigen::com::detail
