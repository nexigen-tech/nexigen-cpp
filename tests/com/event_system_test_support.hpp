#pragma once
// Tests nexigen::com event system — only built with NEXIGEN_ENABLE_COM=ON.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <format>
#include <functional>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/spsc_ring_buffer.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/concepts/event_payload_concept.hpp>
#include <nexigen/com/event_sequence_tracker.hpp>
#include <nexigen/com/pubsub/empty_payload.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_consumer.hpp>
#include <nexigen/com/event/event_consumer_set.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/event/event_options.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/event/event_time.hpp>
#include <nexigen/com/pubsub/hardware_metadata.hpp>
#include <nexigen/com/event/hardware_event.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/loss_reason.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_outcome.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/timestamp_domain.hpp>
#include <nexigen/com/pubsub/wait_outcome.hpp>

namespace com = nexigen::com;

extern std::atomic<bool> g_count_allocations;
extern std::atomic<std::size_t> g_allocation_count;
extern int g_checks;
extern int g_failures;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] inline std::string unique_name(std::string_view suffix) {
    static std::atomic<std::uint64_t> counter{0};
    return std::format("Nexigen/EventTest/{}/{}", suffix,
                       counter.fetch_add(1U, std::memory_order_relaxed));
}

[[nodiscard]] inline com::Result<com::ServiceName> make_name(std::string_view suffix) {
    return com::ServiceName::create(unique_name(suffix).c_str());
}

[[nodiscard]] inline std::uint64_t thread_cpu_time_ns() noexcept {
    timespec ts{};
    if (::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

class FailingActivationConsumer final : public com::IEventConsumer {
public:
    explicit FailingActivationConsumer(com::EventListener listener) noexcept
        : listener_(std::move(listener)) {}

    [[nodiscard]] com::Status drain() noexcept override { return {}; }

    [[nodiscard]] com::Status consume_activation() noexcept override {
        return std::unexpected(com::Error::ConnectionFailure);
    }

    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }

    [[nodiscard]] bool attached_to_set() const noexcept override { return attached_; }

    void set_attached_to_set(bool attached) noexcept override { attached_ = attached; }

    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }

    [[nodiscard]] std::string to_string() const override { return "FailingActivationConsumer()"; }

private:
    com::EventListener listener_;
    bool attached_{false};
};

struct Pod {
    std::uint64_t value{0};
    std::uint32_t code{0};
};

struct Other {
    std::uint64_t value{0};
};

// @scenario com/event-system#POD payload is accepted
static_assert(com::concepts::EventPayload<Pod>);
static_assert(com::concepts::EventPayload<com::EmptyPayload>);
static_assert(!com::concepts::EventPayload<std::string>);
static_assert(!com::concepts::EventPayload<std::vector<int>>);
static_assert(!com::concepts::EventPayload<int&>);
static_assert(!com::concepts::EventPayload<void>);
// @scenario com/event-system#Header layout is pinned
static_assert(sizeof(com::EventHeader) == 80U);
static_assert(alignof(com::EventHeader) == 8U);
static_assert(std::is_trivially_copyable_v<com::EventHeader>);

struct ChannelPair {
    com::EventChannel<Pod> data;
    com::EventChannel<Other> other;
};

[[nodiscard]] inline std::optional<ChannelPair> make_channel_pair(com::Node& node) {
    auto name_a = make_name("set-a");
    auto name_b = make_name("set-b");
    if (!name_a.has_value() || !name_b.has_value()) {
        return std::nullopt;
    }
    com::ChannelConfig config{};
    config.max_consumers = 2U;
    config.queue_size = 4U;
    config.history_size = 1U;
    auto data = com::EventChannel<Pod>::create(node, *name_a, config);
    auto other = com::EventChannel<Other>::create(node, *name_b, config);
    if (!data.has_value() || !other.has_value()) {
        return std::nullopt;
    }
    return ChannelPair{std::move(*data), std::move(*other)};
}
/// @brief Clears injected producer faults on construction and destruction.
/// @brief Clears injected producer faults on construction and destruction.
struct FaultGuard {
    FaultGuard() noexcept { com::detail::EventProducerFaults::reset(); }
    ~FaultGuard() { com::detail::EventProducerFaults::reset(); }
    FaultGuard(const FaultGuard&) = delete;
    FaultGuard& operator=(const FaultGuard&) = delete;
};

class FailingDrainConsumer final : public com::IEventConsumer {
public:
    explicit FailingDrainConsumer(com::EventListener listener) noexcept
        : listener_(std::move(listener)) {}

    [[nodiscard]] com::Status drain() noexcept override {
        return std::unexpected(com::Error::ConnectionFailure);
    }

    [[nodiscard]] com::Status consume_activation() noexcept override { return {}; }

    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }

    [[nodiscard]] bool attached_to_set() const noexcept override { return attached_; }

    void set_attached_to_set(bool attached) noexcept override { attached_ = attached; }

    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }

    [[nodiscard]] std::string to_string() const override { return "FailingDrainConsumer()"; }

private:
    com::EventListener listener_;
    bool attached_{false};
};

struct EventTestMeter {
    struct Counter {
        std::uint64_t value{0};
        void add(std::uint64_t delta) noexcept { value += delta; }
        void inc() noexcept { ++value; }
    };

    Counter published{};
    Counter publish_failed{};
    Counter received{};
    Counter lost{};
    Counter duplicates{};

    template <auto... Policies>
    [[nodiscard]] nexigen::core::Result<Counter*> create_counter(std::string_view name,
                                                                 std::string_view = {}) noexcept {
        if (name == "published") return &published;
        if (name == "publish_failed") return &publish_failed;
        if (name == "received") return &received;
        if (name == "lost") return &lost;
        if (name == "duplicates") return &duplicates;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
};

static_assert(nexigen::core::concepts::MeterLike<EventTestMeter>);

class FailingDrainAfterActivationConsumer final : public com::IEventConsumer {
public:
    explicit FailingDrainAfterActivationConsumer(com::EventListener listener) noexcept
        : listener_(std::move(listener)) {}

    [[nodiscard]] com::Status drain() noexcept override {
        if (armed_) {
            return std::unexpected(com::Error::ConnectionFailure);
        }
        return {};
    }

    [[nodiscard]] com::Status consume_activation() noexcept override {
        armed_ = true;
        return {};
    }

    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }
    [[nodiscard]] bool attached_to_set() const noexcept override { return attached_; }
    void set_attached_to_set(bool attached) noexcept override { attached_ = attached; }
    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }
    [[nodiscard]] std::string to_string() const override {
        return "FailingDrainAfterActivationConsumer()";
    }

private:
    com::EventListener listener_;
    bool attached_{false};
    bool armed_{false};
};

class ListenerAliasConsumer final : public com::IEventConsumer {
public:
    explicit ListenerAliasConsumer(const com::EventListener& listener) noexcept
        : listener_(listener) {}

    [[nodiscard]] com::Status drain() noexcept override { return {}; }
    [[nodiscard]] com::Status consume_activation() noexcept override { return {}; }
    [[nodiscard]] const com::EventListener& listener() const noexcept override { return listener_; }
    [[nodiscard]] bool attached_to_set() const noexcept override { return false; }
    void set_attached_to_set(bool) noexcept override {}
    [[nodiscard]] std::uint64_t received() const noexcept override { return 0U; }
    [[nodiscard]] std::string to_string() const override { return "ListenerAliasConsumer()"; }

private:
    const com::EventListener& listener_;
};
