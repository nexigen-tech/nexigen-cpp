// Shared COM failure-test support types and helpers for the split TUs.
#pragma once

#include "com_test_support.hpp"

#include <nexigen/com/event/event_header.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>

struct ComTestMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter publish_failed{};
    Counter evicted{};
    Counter received{};
    Counter lost{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "publish_failed") return &publish_failed;
        if (name == "evicted") return &evicted;
        if (name == "received") return &received;
        if (name == "lost") return &lost;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<ComTestMeter>);

struct PartialMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter received{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "received") return &received;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<PartialMeter>);

struct EmptyMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view,
                                                                 std::string_view = {}) noexcept {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
};

static_assert(nexigen::core::concepts::MeterLike<EmptyMeter>);

template <class Endpoint> struct EndpointMeter;
template <class T, class H, class M> struct EndpointMeter<com::Publisher<T, H, M>> {
    using type = M;
};
template <class T, class H, class M> struct EndpointMeter<com::Subscriber<T, H, M>> {
    using type = M;
};
template <class T, class M> struct EndpointMeter<com::EventProducer<T, M>> {
    using type = M;
};
template <class T, class OnEvent, class OnLoss, class M>
struct EndpointMeter<com::EventConsumer<T, OnEvent, OnLoss, M>> {
    using type = M;
};
using EventCallback = void (*)(const com::EventHeader&, const PodPayload&);
using LossCallback = void (*)(const com::LossInfo&);

// @scenario com/publish-subscribe#Default meter disables counters
static_assert(
    std::is_same_v<EndpointMeter<com::Publisher<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::Subscriber<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::EventProducer<PodPayload>>::type, nexigen::core::NullMeter>);
static_assert(
    std::is_same_v<EndpointMeter<com::EventConsumer<PodPayload, EventCallback, LossCallback>>::type,
                   nexigen::core::NullMeter>);
// @scenario com/publish-subscribe#Meter is the last template argument
static_assert(std::is_same_v<
              EndpointMeter<com::Publisher<PodPayload, com::TransportHeader, ComTestMeter>>::type,
              ComTestMeter>);
static_assert(std::is_same_v<
              EndpointMeter<com::Subscriber<PodPayload, com::TransportHeader, ComTestMeter>>::type,
              ComTestMeter>);
static_assert(std::is_same_v<EndpointMeter<com::EventProducer<PodPayload, ComTestMeter>>::type,
                             ComTestMeter>);
static_assert(std::is_same_v<EndpointMeter<com::EventConsumer<PodPayload, EventCallback,
                                                              LossCallback, ComTestMeter>>::type,
                             ComTestMeter>);

inline bool receive_pod_with_retry(com::Subscriber<PodPayload, void, ComTestMeter>& subscriber) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        const auto got = subscriber.receive();
        NX_CHECK(got.has_value());
        if (got.has_value() && got->has_value()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return false;
}

struct Wave1EventMeter {
    struct Counter {
        std::uint64_t value{0};
        std::uint64_t calls{0};
        void add(std::uint64_t delta) noexcept {
            value += delta;
            ++calls;
        }
        void inc() noexcept {
            value += 1U;
            ++calls;
        }
    };
    Counter published{};
    Counter publish_failed{};
    Counter received{};
    Counter lost{};
    Counter duplicates{};
    std::uint64_t create_calls{0};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        ++create_calls;
        if (name == "published") {
            return &published;
        }
        if (name == "publish_failed") {
            return &publish_failed;
        }
        if (name == "received") {
            return &received;
        }
        if (name == "lost") {
            return &lost;
        }
        if (name == "duplicates") {
            return &duplicates;
        }
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};
static_assert(nexigen::core::concepts::MeterLike<Wave1EventMeter>);

template <class Fn> bool wave1_spin(Fn&& fn) {
    for (int attempt = 0; attempt < 2'000'000; ++attempt) {
        if (fn()) {
            return true;
        }
        std::this_thread::yield();
    }
    return false;
}

using Wave1HeaderPublisher = com::Publisher<int, com::TransportHeader>;
using Wave1HeaderSubscriber = com::Subscriber<int, com::TransportHeader>;

inline bool wave1_receive_loss(Wave1HeaderSubscriber& subscriber, std::uint64_t& lost) {
    bool got = false;
    const bool delivered = wave1_spin([&]() {
        auto result = subscriber.receive();
        if (!result.has_value()) {
            return false;
        }
        if (!result->has_value()) {
            return false;
        }
        lost = (*result)->lost_before();
        got = true;
        return true;
    });
    return delivered && got;
}

inline bool wave1_send_header(Wave1HeaderPublisher& publisher, int value,
                              std::uint64_t publisher_id, std::uint64_t sequence) {
    com::TransportHeader header{};
    std::memcpy(header.app_id, "WAVE", 4U);
    header.publisher_id = publisher_id;
    header.sequence = sequence;
    return publisher.send_copy(value, header).has_value();
}
