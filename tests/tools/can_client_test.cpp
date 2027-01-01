// COM-gated CanClient: mixed multi-channel receive/publish and diagnostics.
#include <array>
#include <atomic>
#include <span>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/app/application_events.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/tools/can/can_client.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>

#include <nexigen/com/pubsub/timestamp_domain.hpp>
namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;
namespace com = nexigen::com;

namespace {
std::atomic<int> checks{0};
std::atomic<int> failures{0};

void check(bool condition, const char* text) {
    checks.fetch_add(1, std::memory_order_relaxed);
    if (!condition) {
        failures.fetch_add(1, std::memory_order_relaxed);
        std::fprintf(stderr, "FAIL %s\n", text);
    }
}

std::vector<const char*> args() {
    static std::vector<const char*> value{"can-client-test", "--app-id", "CLIENT"};
    return value;
}

can::CanChannelConfig channel(std::string name, std::uint16_t id) {
    can::CanChannelConfig config{};
    config.name = std::move(name);
    config.channel_id = id;
    config.driver_channel = config.name;
    config.bit_rate = 500'000;
    return config;
}

bool send_status(const can::CanChannelConfig& config,
                 wire::CanChannelState state = wire::CanChannelState::Active) {
    auto node = com::Node::create();
    auto name = com::ServiceName::create(can::status_service(config.name)->c_str());
    if (!node || !name) {
        return false;
    }
    auto channel = com::EventChannel<wire::CanChannelStatus>::create(*node, *name,
                                                                     can::status_channel_config());
    if (!channel) {
        return false;
    }
    auto producer = channel->producer("RAW");
    if (!producer) {
        return false;
    }
    wire::CanChannelStatus status{};
    status.state = state;
    const auto now = nexigen::chrono::Timestamp::now();
    status.timestamp_ns = now ? now->nanoseconds() : 0U;
    return producer
        ->publish(status, wire::event_status,
                  com::EventTime{status.timestamp_ns, com::TimestampDomain::Hardware},
                  com::HardwareMetadata{})
        .has_value();
}

using RxProducer = com::EventProducer<wire::CanMessageBatch>;

struct RawRxEndpoints {
    com::Node node;
    std::array<std::optional<com::EventChannel<wire::CanMessageBatch>>, 2> channels{};
    std::array<std::optional<RxProducer>, 2> producers{};

    [[nodiscard]] std::array<RxProducer*, 2> producer_pointers() noexcept {
        return {&*producers[0], &*producers[1]};
    }
};

[[nodiscard]] std::optional<RawRxEndpoints>
make_raw_rx(const std::vector<can::CanChannelConfig>& configs);

bool make_rx_producer(com::Node& node, const can::CanChannelConfig& config,
                      std::optional<com::EventChannel<wire::CanMessageBatch>>& channel,
                      std::optional<RxProducer>& producer) {
    auto name = com::ServiceName::create(can::rx_service(config.name)->c_str());
    if (!name) {
        return false;
    }
    auto created =
        com::EventChannel<wire::CanMessageBatch>::create(node, *name, can::batch_channel_config());
    if (!created) {
        return false;
    }
    channel.emplace(std::move(*created));
    auto endpoint = channel->producer("RAW");
    if (!endpoint) {
        return false;
    }
    producer.emplace(std::move(*endpoint));
    return true;
}

[[nodiscard]] std::optional<RawRxEndpoints>
make_raw_rx(const std::vector<can::CanChannelConfig>& configs) {
    auto node = com::Node::create();
    if (!node) {
        return std::nullopt;
    }
    RawRxEndpoints endpoints{std::move(*node), {}, {}};
    for (std::size_t index = 0; index < endpoints.producers.size(); ++index) {
        if (!make_rx_producer(endpoints.node, configs[index], endpoints.channels[index],
                              endpoints.producers[index])) {
            return std::nullopt;
        }
    }
    return endpoints;
}

bool send_rx(RxProducer& producer, const can::CanChannelConfig& config,
             std::uint16_t message_channel_id) {
    wire::CanMessageBatch packet{};
    packet.channel_id = config.channel_id;
    packet.count = 1U;
    packet.messages[0].kind = wire::CanMessageKind::ClassicData;
    packet.messages[0].channel_id = message_channel_id;
    packet.messages[0].can_id = 0x100U + config.channel_id;
    packet.messages[0].dlc = 1;
    packet.messages[0].data[0] = 0x5A;
    packet.messages[0].timestamp_source = wire::CanTimestampSource::Simulated;
    const auto now = nexigen::chrono::Timestamp::now();
    packet.messages[0].hardware_timestamp_ns = now ? now->nanoseconds() : 0U;
    const wire::CanMessage& first = packet.messages[0];
    return producer
        .publish(packet, wire::event_rx, can::event_time(first), can::hardware_metadata(first))
        .has_value();
}

void feed_tx(std::span<can::CanPublisher*> publishers, std::span<RxProducer*> rx_producers,
             const std::vector<can::CanChannelConfig>& configs) {
    std::this_thread::sleep_for(std::chrono::milliseconds{1000});
    for (std::size_t index = 0; index < configs.size(); ++index) {
        const auto& config = configs[index];
        wire::CanMessage message{};
        message.kind = wire::CanMessageKind::ClassicData;
        message.channel_id = config.channel_id;
        message.can_id = 0x200U + config.channel_id;
        message.dlc = 1;
        message.data[0] = 0x11;
        check(publishers[index]->send(message).has_value(), "send tx");
        check(send_rx(*rx_producers[index], config, config.channel_id), "raw rx publish");
        check(send_rx(*rx_producers[index], config,
                      static_cast<std::uint16_t>(config.channel_id + 100U)),
              "raw rx wrong channel publish");
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        check(send_rx(*rx_producers[index], config, config.channel_id), "raw rx publish 2");
        check(send_status(config), "raw status publish");
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
    }
}

void check_runtime(const std::atomic<int>& rx0, const std::atomic<int>& rx1,
                   const std::atomic<std::thread::id>& callback_thread,
                   const std::thread::id& caller, const std::atomic<int>& tx_count) {
    check(rx0.load() >= 1 && rx1.load() >= 1, "two rx callbacks");
    // @scenario hw/can/client#Callback never runs on a transport worker
    check(callback_thread.load() == caller, "callbacks on run thread");
    check(tx_count.load() >= 1, "tx publication observed");
}

void check_stats(tools_can::CanClient<app::policies::ConsolePolicy>& client,
                 can::CanPublisher* publisher0, can::CanPublisher* publisher1) {
    const auto stats0 = client.stats("can0");
    const auto stats1 = client.stats("can1");
    // @scenario tools/can-support#Client behavior and diagnostics stay unchanged
    check(stats0.has_value() && stats0->sent >= 1U && stats0->received >= 1U, "can0 stats");
    check(stats1.has_value() && stats1->sent >= 1U && stats1->received >= 1U, "can1 stats");
    check(stats0.has_value() && stats0->dropped >= 1U, "wrong-channel drop counter");
    if (publisher0 != nullptr) {
        wire::CanMessage invalid{};
        invalid.kind = wire::CanMessageKind::Error;
        check(!publisher0->send(invalid).has_value(), "invalid send rejected");
        const auto failed = client.stats("can0");
        check(failed.has_value() && failed->failed >= 1U, "failed counter");
    }
    auto burst = client.publish("can0");
    if (burst.has_value()) {
        wire::CanMessage message{};
        message.kind = wire::CanMessageKind::ClassicData;
        message.channel_id = 1;
        message.can_id = 0x321;
        message.dlc = 1;
        int backpressure = 0;
        for (int i = 0; i < 5000; ++i) {
            if (!(*burst)->send(message).has_value()) {
                ++backpressure;
            }
        }
        check(backpressure > 0, "publisher backpressure");
    }
    check(!client.subscribe("can0", [](const wire::CanMessage&) {}), "late subscribe rejected");
    check(!client.publish("can0").has_value(), "late publish rejected");
    check(!client.channels().empty(), "configured channels");
    check(!client.to_string().empty(), "client to_string");
    std::atomic<int> concurrent{0};
    std::jthread first{[&] {
        wire::CanMessage message{};
        message.kind = wire::CanMessageKind::ClassicData;
        message.channel_id = 1;
        message.can_id = 0x1;
        message.dlc = 1;
        for (int i = 0; i < 50; ++i) {
            if (publisher0->send(message).has_value()) {
                concurrent.fetch_add(1);
            }
        }
    }};
    std::jthread second{[&] {
        wire::CanMessage message{};
        message.kind = wire::CanMessageKind::ClassicData;
        message.channel_id = 2;
        message.can_id = 0x2;
        message.dlc = 1;
        for (int i = 0; i < 50; ++i) {
            if (publisher1->send(message).has_value()) {
                concurrent.fetch_add(1);
            }
        }
    }};
    first.join();
    second.join();
    check(concurrent.load() > 0, "concurrent publishers");
    check(!client.subscribe_status("can0", [](const wire::CanChannelStatus&) {}),
          "late status subscribe rejected");
    check(!client.subscribe_with_loss(
              "can0", [](const wire::CanMessage&) {}, [](const com::LossInfo&) {}),
          "late loss subscribe rejected");
    check(!client.run().has_value(), "late run rejected");
    check(client.shutdown().has_value(), "shutdown");
    // @scenario hw/can/client#Shutdown is idempotent
    check(client.shutdown().has_value(), "idempotent shutdown");
}

bool setup_client(tools_can::CanClient<app::policies::ConsolePolicy>& client, std::atomic<int>& rx0,
                  std::atomic<int>& rx1, std::atomic<int>& status_seen,
                  std::atomic<std::thread::id>& callback_thread, can::CanPublisher*& publisher0,
                  can::CanPublisher*& publisher1) {
    check(client.subscribe("can0",
                           [&](const wire::CanMessage&) {
                               rx0.fetch_add(1);
                               callback_thread.store(std::this_thread::get_id());
                           }),
          "subscribe can0");
    check(client.subscribe_with_loss(
              "can1",
              [&](const com::EventHeader&, const wire::CanMessage&) {
                  rx1.fetch_add(1);
                  callback_thread.store(std::this_thread::get_id());
              },
              [](const com::LossInfo&) {}),
          "subscribe can1");
    check(client.subscribe_status("can0",
                                  [&](const wire::CanChannelStatus&) { status_seen.fetch_add(1); }),
          "subscribe status can0");
    auto first = client.publish("can0");
    auto second = client.publish("can1");
    check(first.has_value() && second.has_value(), "publish channels");
    if (!first.has_value() || !second.has_value()) {
        return false;
    }
    publisher0 = *first;
    publisher1 = *second;
    auto cached = client.publish("can0");
    check(cached.has_value() && *cached == publisher0, "publish cached");
    return true;
}

void receive_tx(std::atomic<int>& tx_count, std::stop_token token) {
    auto node = com::Node::create();
    auto name0 = com::ServiceName::create(can::tx_service("can0")->c_str());
    auto name1 = com::ServiceName::create(can::tx_service("can1")->c_str());
    if (!node || !name0 || !name1) {
        return;
    }
    com::ChannelConfig config = can::batch_channel_config();
    auto sub0 = com::Subscriber<wire::CanMessageBatch, com::EventHeader>::create(
        *node, *name0, config.publish_subscribe_options());
    auto sub1 = com::Subscriber<wire::CanMessageBatch, com::EventHeader>::create(
        *node, *name1, config.publish_subscribe_options());
    if (!sub0 || !sub1) {
        return;
    }
    while (!token.stop_requested() && tx_count.load() < 2) {
        for (auto* subscriber : {&*sub0, &*sub1}) {
            auto received = subscriber->receive();
            if (received && received->has_value()) {
                tx_count.fetch_add(1);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
}

void run_client_test() {
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1), channel("can1", 2)};
    auto created = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", configs,
        app::TimeBaseMode::Embedded);
    check(created.has_value() && *created != nullptr, "client create");
    if (!created.has_value() || !*created) {
        return;
    }
    auto& client = **created;
    std::atomic<int> rx0{0};
    std::atomic<int> rx1{0};
    std::atomic<int> status_seen{0};
    std::atomic<std::thread::id> callback_thread{};
    const auto caller = std::this_thread::get_id();
    can::CanPublisher* publisher0 = nullptr;
    can::CanPublisher* publisher1 = nullptr;
    if (!setup_client(client, rx0, rx1, status_seen, callback_thread, publisher0, publisher1)) {
        return;
    }
    check(!client.subscribe("missing", [](const wire::CanMessage&) {}), "unknown subscribe");
    check(!client.subscribe_with_loss(
              "missing", [](const wire::CanMessage&) {}, [](const com::LossInfo&) {}),
          "unknown loss subscribe");
    check(!client.subscribe_status("missing", [](const wire::CanChannelStatus&) {}),
          "unknown status subscribe");
    check(!client.publish("missing").has_value(), "unknown publish");
    check(!client.stats("missing").has_value(), "unknown stats");
    std::array<can::CanPublisher*, 2> publishers{publisher0, publisher1};

    auto raw_rx = make_raw_rx(configs);
    check(raw_rx.has_value(), "raw rx producers created");
    if (!raw_rx) {
        return;
    }
    std::array<RxProducer*, 2> rx_producers = raw_rx->producer_pointers();

    std::atomic<int> tx_count{0};
    std::jthread raw_receiver{[&](std::stop_token token) { receive_tx(tx_count, token); }};
    std::jthread feeder{[&] { feed_tx(publishers, rx_producers, configs); }};
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{2000});
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    check(client.run().has_value(), "client run");
    feeder.join();
    raw_receiver.request_stop();
    raw_receiver.join();
    stopper.join();
    check_runtime(rx0, rx1, callback_thread, caller, tx_count);
    check_stats(client, publisher0, publisher1);
}

bool receive_one_batch(com::Subscriber<wire::CanMessageBatch, com::EventHeader>& subscriber,
                       wire::CanMessageBatch& output) {
    for (int attempt = 0; attempt < 400; ++attempt) {
        auto received = subscriber.receive();
        if (received && received->has_value()) {
            output = (*received)->payload();
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    return false;
}

template <class PubResult>
bool separate_publishers_ok(const PubResult& first, const PubResult& second) {
    return first.has_value() && second.has_value() && *first != nullptr && *second != nullptr &&
           *first != *second;
}

template <class RunResult> bool sigterm_run_ok(const RunResult& result) {
    return result.has_value() && *result == app::StopReason::Sigterm &&
           app::exit_code(*result) == 0;
}

template <class StatsResult>
bool per_channel_counters_ok(const StatsResult& stats0, const StatsResult& stats1) {
    return stats0.has_value() && stats0->dropped >= 1U && stats1.has_value() &&
           stats1->dropped == 0U && stats1->received >= 1U;
}

template <class StatsResult> bool status_loss_ok(const StatsResult& stats) {
    return stats.has_value() && stats->status_received >= 2U && stats->losses >= 1U;
}

bool both_send_counts_ok(const std::atomic<int>& first, const std::atomic<int>& second) {
    return first.load() == 50 && second.load() == 50;
}

void send_repeated(can::CanPublisher* publisher, std::uint16_t channel_id, std::uint32_t can_id,
                   std::atomic<int>& success) {
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.channel_id = channel_id;
    message.can_id = can_id;
    message.dlc = 1U;
    for (int index = 0; index < 50; ++index) {
        if (publisher->send(message).has_value()) {
            success.fetch_add(1);
        }
    }
}

struct CallbackCapture {
    std::atomic<int> active_callbacks{0};
    std::atomic<int> max_active_callbacks{0};
    std::atomic<int> rx0_count{0};
    std::atomic<int> rx1_count{0};
    std::atomic<int> status_count{0};
    std::atomic<int> status_busoff{0};
    std::atomic<bool> saw_classic{false};
    std::atomic<bool> saw_error{false};
    std::atomic<bool> saw_busidle{false};
    std::atomic<std::uint32_t> classic_id{0};
    std::atomic<std::uint32_t> error_id{0};
    std::atomic<std::uint32_t> error_flags_seen{0};
    std::atomic<std::uint8_t> classic_dlc{0};
    std::atomic<std::uint8_t> classic_data0{0};
    std::atomic<std::uint8_t> classic_data1{0};
    std::atomic<std::uint64_t> busidle_duration{0};
    std::atomic<std::uint64_t> busidle_timestamp{0};
    std::atomic<std::uint32_t> rx1_can_id{0};
    std::atomic<std::uint32_t> rx1_header_code{0};
    std::atomic<std::uint32_t> rx1_header_hw_seq{0};
    std::atomic<bool> rx1_header_hw_flag{false};
    std::atomic<bool> rx1_header_app{false};
    std::atomic<bool> registration_checked{false};
    std::atomic<bool> registration_result{false};
    std::atomic<std::thread::id> callback_thread{};

    void mark_active() {
        const int now = active_callbacks.fetch_add(1, std::memory_order_acq_rel) + 1;
        int previous = max_active_callbacks.load(std::memory_order_relaxed);
        while (now > previous && !max_active_callbacks.compare_exchange_weak(
                                     previous, now, std::memory_order_relaxed)) {}
    }

    void mark_inactive() { active_callbacks.fetch_sub(1, std::memory_order_acq_rel); }

    template <class Client> void on_can0(const wire::CanMessage& message, Client& client) {
        mark_active();
        rx0_count.fetch_add(1);
        callback_thread.store(std::this_thread::get_id());
        if (message.kind == wire::CanMessageKind::ClassicData) {
            saw_classic.store(true);
            classic_id.store(message.can_id);
            classic_dlc.store(message.dlc);
            classic_data0.store(message.dlc > 0U ? message.data[0] : 0U);
            classic_data1.store(message.dlc > 1U ? message.data[1] : 0U);
            if (!registration_checked.exchange(true)) {
                const bool sub_ok = client.subscribe("c0", [](const wire::CanMessage&) {});
                const auto pub = client.publish("c0");
                registration_result.store(!sub_ok && !pub.has_value() &&
                                          pub.error() == nexigen::core::ErrorCode::Conflict);
            }
        } else if (message.kind == wire::CanMessageKind::Error) {
            saw_error.store(true);
            error_id.store(message.can_id);
            error_flags_seen.store(message.error_flags.bits);
        } else if (message.kind == wire::CanMessageKind::BusIdle) {
            saw_busidle.store(true);
            busidle_duration.store(message.idle_duration_ns);
            busidle_timestamp.store(message.hardware_timestamp_ns);
        }
        mark_inactive();
    }

    void on_can1(const com::EventHeader& header, const wire::CanMessage& message) {
        mark_active();
        rx1_count.fetch_add(1);
        callback_thread.store(std::this_thread::get_id());
        rx1_can_id.store(message.can_id);
        rx1_header_code.store(header.event_code);
        rx1_header_hw_seq.store(header.hardware_sequence);
        rx1_header_hw_flag.store(header.has_hardware_sequence());
        rx1_header_app.store(header.app_id_text() == "RAW");
        mark_inactive();
    }

    void on_status(const wire::CanChannelStatus& status) {
        mark_active();
        status_count.fetch_add(1);
        if (status.state == wire::CanChannelState::BusOff) {
            status_busoff.fetch_add(1);
        }
        callback_thread.store(std::this_thread::get_id());
        mark_inactive();
    }

    bool classic_payload_ok() const {
        return saw_classic.load() && classic_id.load() == 0x321U && classic_dlc.load() == 2U &&
               classic_data0.load() == 0x5AU && classic_data1.load() == 0x66U;
    }

    bool header_payload_ok() const {
        return rx1_count.load() >= 1 && rx1_can_id.load() == 0x111U &&
               rx1_header_code.load() == wire::event_rx && rx1_header_hw_flag.load() &&
               rx1_header_hw_seq.load() == 55U && rx1_header_app.load();
    }

    bool error_heartbeat_ok() const {
        return saw_error.load() && error_id.load() == 0x101U &&
               error_flags_seen.load() == wire::CanErrorFlags::bit_error && saw_busidle.load() &&
               busidle_duration.load() == 4242U && busidle_timestamp.load() == 1113U;
    }

    template <class PubResult> bool mixed_ok(const PubResult& pub1, const PubResult& pub2) const {
        return rx0_count.load() >= 3 && rx1_count.load() >= 1 && pub1.has_value() &&
               pub2.has_value() && *pub1 != *pub2;
    }
};

wire::CanMessageBatch make_callback_stream_batch() {
    wire::CanMessageBatch stream{};
    stream.channel_id = 1U;
    stream.count = 3U;
    wire::CanMessage& classic = stream.messages[0];
    classic.kind = wire::CanMessageKind::ClassicData;
    classic.channel_id = 1U;
    classic.can_id = 0x321U;
    classic.dlc = 2U;
    classic.data[0] = 0x5AU;
    classic.data[1] = 0x66U;
    classic.hardware_timestamp_ns = 1111U;
    classic.hardware_sequence = 7U;
    classic.timestamp_source = wire::CanTimestampSource::Simulated;
    classic.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    wire::CanMessage& error = stream.messages[1];
    error.kind = wire::CanMessageKind::Error;
    error.channel_id = 1U;
    error.can_id = 0x101U;
    error.dlc = 0U;
    error.error_flags.bits = wire::CanErrorFlags::bit_error;
    error.hardware_timestamp_ns = 1112U;
    error.hardware_sequence = 8U;
    error.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    wire::CanMessage& idle = stream.messages[2];
    idle.kind = wire::CanMessageKind::BusIdle;
    idle.channel_id = 1U;
    idle.can_id = 0U;
    idle.dlc = 0U;
    idle.idle_duration_ns = 4242U;
    idle.hardware_timestamp_ns = 1113U;
    idle.hardware_sequence = 9U;
    idle.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    return stream;
}

wire::CanMessageBatch make_wrong_channel_batch() {
    wire::CanMessageBatch wrong{};
    wrong.channel_id = 1U;
    wrong.count = 1U;
    wrong.messages[0].kind = wire::CanMessageKind::ClassicData;
    wrong.messages[0].channel_id = 99U;
    wrong.messages[0].can_id = 0x777U;
    wrong.messages[0].dlc = 1U;
    wrong.messages[0].hardware_timestamp_ns = 1500U;
    return wrong;
}

wire::CanMessageBatch make_can1_header_batch() {
    wire::CanMessageBatch other{};
    other.channel_id = 2U;
    other.count = 1U;
    other.messages[0].kind = wire::CanMessageKind::ClassicData;
    other.messages[0].channel_id = 2U;
    other.messages[0].can_id = 0x111U;
    other.messages[0].dlc = 1U;
    other.messages[0].data[0] = 0x11U;
    other.messages[0].hardware_timestamp_ns = 2222U;
    other.messages[0].hardware_sequence = 55U;
    other.messages[0].timestamp_source = wire::CanTimestampSource::Simulated;
    other.messages[0].frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    return other;
}

struct StatusPublisher {
    std::optional<com::Node> node{};
    std::optional<com::ServiceName> name{};
    std::optional<com::EventChannel<wire::CanChannelStatus>> channel{};
    std::optional<com::EventProducer<wire::CanChannelStatus>> producer{};

    bool setup(const can::CanChannelConfig& config) {
        auto created_node = com::Node::create();
        auto created_name = com::ServiceName::create(can::status_service(config.name)->c_str());
        if (!created_node.has_value() || !created_name.has_value()) {
            return false;
        }
        node.emplace(std::move(*created_node));
        name.emplace(std::move(*created_name));
        auto created_channel = com::EventChannel<wire::CanChannelStatus>::create(
            *node, *name, can::status_channel_config());
        if (!created_channel.has_value()) {
            return false;
        }
        channel.emplace(std::move(*created_channel));
        auto created_producer = channel->producer("RAW");
        if (!created_producer.has_value()) {
            return false;
        }
        producer.emplace(std::move(*created_producer));
        return true;
    }

    bool publish_bus_off() {
        wire::CanChannelStatus status{};
        status.state = wire::CanChannelState::BusOff;
        const auto now = nexigen::chrono::Timestamp::now();
        status.timestamp_ns = now ? now->nanoseconds() : 0U;
        return producer
            ->publish(status, wire::event_status,
                      com::EventTime{status.timestamp_ns, com::TimestampDomain::Hardware},
                      com::HardwareMetadata{})
            .has_value();
    }

    void reset_source() { producer->on_source_reset(); }
};

void test_client_callbacks_and_status() {
    const std::vector<can::CanChannelConfig> configs{channel("c0", 1), channel("c1", 2),
                                                     channel("c2", 3)};
    const char* client_args[] = {"can-client-test", "--app-id", "CLNT2"};
    auto created = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        3, client_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(created.has_value() && *created != nullptr, "callback client create");
    if (!created.has_value() || !*created) {
        return;
    }
    auto& client = **created;

    CallbackCapture capture{};
    check(client.subscribe(
              "c0", [&](const wire::CanMessage& message) { capture.on_can0(message, client); }),
          "mixed subscribe c0");
    check(client.subscribe_with_loss(
              "c1",
              [&](const com::EventHeader& header, const wire::CanMessage& message) {
                  capture.on_can1(header, message);
              },
              [](const com::LossInfo&) {}),
          "mixed subscribe c1");
    check(client.subscribe_status(
              "c2", [&](const wire::CanChannelStatus& status) { capture.on_status(status); }),
          "status subscribe c2");

    auto pub1 = client.publish("c1");
    auto pub2 = client.publish("c2");
    check(separate_publishers_ok(pub1, pub2), "mixed separate publishers c1/c2");
    if (!pub1.has_value() || !pub2.has_value()) {
        return;
    }

    std::atomic<int> concurrent1{0};
    std::atomic<int> concurrent2{0};
    std::jthread sender1{[&] { send_repeated(*pub1, 2U, 0x201U, concurrent1); }};
    std::jthread sender2{[&] { send_repeated(*pub2, 3U, 0x202U, concurrent2); }};
    sender1.join();
    sender2.join();
    // @scenario hw/can/client#Separate publishers are concurrent
    check(both_send_counts_ok(concurrent1, concurrent2),
          "two channel publishers complete concurrently");

    auto raw_rx = make_raw_rx(std::vector<can::CanChannelConfig>{configs[0], configs[1]});
    check(raw_rx.has_value(), "callback raw rx producers created");
    if (!raw_rx.has_value()) {
        return;
    }
    std::array<RxProducer*, 2> rx_producers = raw_rx->producer_pointers();

    StatusPublisher status_publisher{};
    check(status_publisher.setup(configs[2]), "callback status endpoint");
    if (!status_publisher.producer.has_value()) {
        return;
    }
    std::atomic<bool> feeder_done{false};
    const auto caller = std::this_thread::get_id();
    std::jthread feeder{[&] {
        std::this_thread::sleep_for(std::chrono::milliseconds{200});
        const wire::CanMessageBatch stream = make_callback_stream_batch();
        check(rx_producers[0]
                  ->publish(stream, wire::event_rx, can::event_time(stream.messages[0]),
                            can::hardware_metadata(stream.messages[0]))
                  .has_value(),
              "c0 stream publish");

        const wire::CanMessageBatch wrong = make_wrong_channel_batch();
        check(rx_producers[0]
                  ->publish(wrong, wire::event_rx, can::event_time(wrong.messages[0]),
                            can::hardware_metadata(wrong.messages[0]))
                  .has_value(),
              "c0 wrong channel publish");

        const wire::CanMessageBatch other = make_can1_header_batch();
        check(rx_producers[1]
                  ->publish(other, wire::event_rx, can::event_time(other.messages[0]),
                            can::hardware_metadata(other.messages[0]))
                  .has_value(),
              "c1 header publish");

        check(status_publisher.publish_bus_off(), "status bus-off publish 1");
        std::this_thread::sleep_for(std::chrono::milliseconds{250});
        status_publisher.reset_source();
        check(status_publisher.publish_bus_off(), "status bus-off publish 2");
        std::this_thread::sleep_for(std::chrono::milliseconds{250});
        feeder_done.store(true);
    }};
    std::jthread stopper{[&] {
        while (!feeder_done.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        static_cast<void>(::kill(::getpid(), SIGTERM));
    }};
    const auto run_result = client.run();
    feeder.join();
    stopper.join();

    // @scenario hw/can/client#Signal stops every channel
    check(sigterm_run_ok(run_result), "SIGTERM stops every channel with exit code 0");
    const bool mixed_ok = capture.mixed_ok(pub1, pub2);
    // @scenario hw/can/client#Mixed consume and produce in one process
    check(mixed_ok, "client receives on c0/c1 and publishes on c1/c2");
    const bool payload_header_ok = capture.classic_payload_ok() && capture.header_payload_ok();
    // @scenario hw/can/client#Callback receives payload and header
    check(payload_header_ok, "callbacks receive full message and requested header");
    // @scenario hw/can/client#Callbacks are serialized
    check(capture.max_active_callbacks.load() == 1, "callbacks execute one at a time");
    check(capture.callback_thread.load() == caller, "callbacks execute on the run thread");
    const bool error_heartbeat_ok = capture.error_heartbeat_ok();
    // @scenario hw/can/client#Error and heartbeat callbacks are delivered
    check(error_heartbeat_ok, "error and heartbeat callbacks keep kind and metadata");
    // @scenario hw/can/client#Status is delivered separately
    check(capture.status_count.load() >= 2 && capture.status_busoff.load() >= 2,
          "bus-off status delivered without a data frame on the channel");
    const auto stats0 = client.stats("c0");
    const auto stats1 = client.stats("c1");
    const auto stats2 = client.stats("c2");
    // @scenario hw/can/client#Per-channel counters are independent
    check(per_channel_counters_ok(stats0, stats1), "c0 drops while c1 stays healthy");
    // @scenario hw/can/client#Status loss is reported
    check(status_loss_ok(stats2), "status consumer loss count is exposed");
    // @scenario hw/can/client#Registration before run
    check(capture.registration_checked.load() && capture.registration_result.load(),
          "subscription and publisher registration after run started are rejected");
    check(client.shutdown().has_value(), "callback client shutdown");
}

struct PublisherTxFixture {
    std::optional<com::Node> node{};
    std::optional<com::ServiceName> name0{};
    std::optional<com::ServiceName> name1{};
    std::optional<com::Subscriber<wire::CanMessageBatch, com::EventHeader>> sub0{};
    std::optional<com::Subscriber<wire::CanMessageBatch, com::EventHeader>> sub1{};

    bool setup() {
        auto created_node = com::Node::create();
        auto created_name0 = com::ServiceName::create(can::tx_service("p0")->c_str());
        auto created_name1 = com::ServiceName::create(can::tx_service("p1")->c_str());
        if (!created_node.has_value() || !created_name0.has_value() || !created_name1.has_value()) {
            check(false, "publisher tx subscriber setup");
            return false;
        }
        node.emplace(std::move(*created_node));
        name0.emplace(std::move(*created_name0));
        name1.emplace(std::move(*created_name1));
        const auto options = can::batch_channel_config().publish_subscribe_options();
        auto created_sub0 = com::Subscriber<wire::CanMessageBatch, com::EventHeader>::create(
            *node, *name0, options);
        auto created_sub1 = com::Subscriber<wire::CanMessageBatch, com::EventHeader>::create(
            *node, *name1, options);
        if (!created_sub0.has_value() || !created_sub1.has_value()) {
            check(false, "publisher tx subscribers created");
            return false;
        }
        sub0.emplace(std::move(*created_sub0));
        sub1.emplace(std::move(*created_sub1));
        return true;
    }
};

wire::CanMessage make_stamped_publisher_message() {
    wire::CanMessage stamped{};
    stamped.kind = wire::CanMessageKind::ClassicData;
    stamped.channel_id = 1U;
    stamped.can_id = 0x321U;
    stamped.dlc = 2U;
    stamped.data[0] = 0xAAU;
    stamped.data[1] = 0x55U;
    stamped.hardware_timestamp_ns = 0x12345678ULL;
    stamped.hardware_sequence = 77U;
    stamped.origin = wire::CanMessageOrigin::ExternalDevice;
    stamped.frame_flags.bits =
        wire::CanFrameFlags::has_hardware_timestamp | wire::CanFrameFlags::has_hardware_sequence;
    return stamped;
}

wire::CanMessage make_local_publisher_message() {
    wire::CanMessage local{};
    local.kind = wire::CanMessageKind::ClassicData;
    local.channel_id = 2U;
    local.can_id = 0x222U;
    local.dlc = 1U;
    local.data[0] = 0x42U;
    local.origin = wire::CanMessageOrigin::Unknown;
    local.hardware_timestamp_ns = 0U;
    return local;
}

wire::CanMessage make_invalid_publisher_message() {
    wire::CanMessage invalid{};
    invalid.kind = wire::CanMessageKind::Error;
    invalid.channel_id = 2U;
    invalid.dlc = 0U;
    return invalid;
}

wire::CanMessage make_flood_publisher_message() {
    wire::CanMessage flood{};
    flood.kind = wire::CanMessageKind::ClassicData;
    flood.channel_id = 2U;
    flood.can_id = 0x223U;
    flood.dlc = 1U;
    flood.hardware_timestamp_ns = 200U;
    return flood;
}

bool stamped_batch_matches(const wire::CanMessageBatch& got, const wire::CanMessage& stamped) {
    return got.messages[0].hardware_timestamp_ns == stamped.hardware_timestamp_ns &&
           got.messages[0].hardware_sequence == 77U && got.messages[0].can_id == 0x321U;
}

bool local_batch_matches(const wire::CanMessageBatch& got) {
    return got.messages[0].hardware_timestamp_ns != 0U &&
           got.messages[0].timestamp_source == wire::CanTimestampSource::Simulated &&
           got.messages[0].origin == wire::CanMessageOrigin::LocalTransmit;
}

template <class StatsResult, class SendResult>
bool invalid_send_reported(const StatsResult& before, const StatsResult& after,
                           const SendResult& result) {
    return before.has_value() && after.has_value() && !result.has_value() &&
           result.error() == nexigen::core::ErrorCode::InvalidArgument &&
           after->failed == before->failed + 1U;
}

bool send_until_buffer_full(can::CanPublisher* publisher, const wire::CanMessage& flood) {
    // The publisher worker drains the 1024-entry ring concurrently; allow
    // enough enqueue attempts to outrun it under sanitizers and parallel load.
    for (int index = 0; index < 200000; ++index) {
        const auto outcome = publisher->send(flood);
        if (!outcome.has_value() && outcome.error() == nexigen::core::ErrorCode::BufferFull) {
            return true;
        }
    }
    return false;
}

template <class StatsResult>
bool full_queue_reported(bool saw_buffer_full, const StatsResult& before,
                         const StatsResult& after) {
    return saw_buffer_full && before.has_value() && after.has_value() &&
           after->failed > before->failed;
}

void test_client_publishers() {
    const std::vector<can::CanChannelConfig> configs{channel("p0", 1), channel("p1", 2)};
    const char* client_args[] = {"can-client-test", "--app-id", "CLNT3"};
    auto created = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        3, client_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(created.has_value() && *created != nullptr, "publisher client create");
    if (!created.has_value() || !*created) {
        return;
    }
    auto& client = **created;
    auto first = client.publish("p0");
    auto second = client.publish("p1");
    check(separate_publishers_ok(first, second), "publisher channels expose separate publishers");
    if (!first.has_value() || !second.has_value()) {
        return;
    }
    PublisherTxFixture fixture{};
    if (!fixture.setup()) {
        return;
    }

    const wire::CanMessage stamped = make_stamped_publisher_message();
    check((*first)->send(stamped).has_value(), "publisher stamped send");
    wire::CanMessageBatch got_stamped{};
    check(receive_one_batch(*fixture.sub0, got_stamped), "publisher stamped batch received");
    if (got_stamped.count >= 1U) {
        // @scenario hw/can/client#Publisher preserves a supplied timestamp
        check(stamped_batch_matches(got_stamped, stamped),
              "publisher keeps supplied timestamp and metadata");
    }

    const wire::CanMessage local = make_local_publisher_message();
    check((*second)->send(local).has_value(), "publisher local send");
    wire::CanMessageBatch got_local{};
    check(receive_one_batch(*fixture.sub1, got_local), "publisher local batch received");
    if (got_local.count >= 1U) {
        // @scenario hw/can/client#Publisher fills time for locally generated frames
        check(local_batch_matches(got_local), "publisher fills local timestamp and origin");
    }

    const auto before_invalid = client.stats("p1");
    const wire::CanMessage invalid = make_invalid_publisher_message();
    const auto invalid_result = (*second)->send(invalid);
    const auto after_invalid = client.stats("p1");
    // @scenario hw/can/client#Invalid kind is rejected
    check(invalid_send_reported(before_invalid, after_invalid, invalid_result),
          "error frame is rejected with InvalidArgument and counted");

    const auto before_full = client.stats("p1");
    const bool saw_buffer_full = send_until_buffer_full(*second, make_flood_publisher_message());
    const auto after_full = client.stats("p1");
    // @scenario hw/can/client#Full queue is reported
    check(full_queue_reported(saw_buffer_full, before_full, after_full),
          "full publisher queue reports BufferFull and increments failed count");
    static_cast<void>(client.shutdown());
}

void test_failed_publisher_blocks_run() {
    auto blocker_node = com::Node::create();
    auto blocker_name = com::ServiceName::create(can::tx_service("f0")->c_str());
    if (!blocker_node.has_value() || !blocker_name.has_value()) {
        check(false, "failed publisher blocker setup");
        return;
    }
    auto blocker_channel = com::EventChannel<wire::CanMessageBatch>::create(
        *blocker_node, *blocker_name, can::batch_channel_config());
    if (!blocker_channel.has_value()) {
        check(false, "failed publisher blocker channel");
        return;
    }
    auto blocker = blocker_channel->producer("BLOCK");
    if (!blocker.has_value()) {
        check(false, "failed publisher blocker producer");
        return;
    }

    const std::vector<can::CanChannelConfig> configs{channel("f0", 1)};
    const char* client_args[] = {"can-client-test", "--app-id", "CLNT5"};
    auto created = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        3, client_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(created.has_value() && *created != nullptr, "failed publisher client create");
    if (!created.has_value() || !*created) {
        return;
    }
    auto& client = **created;
    std::atomic<int> callbacks{0};
    check(client.subscribe("f0", [&](const wire::CanMessage&) { callbacks.fetch_add(1); }),
          "failed publisher subscribe");
    const auto publisher = client.publish("f0");
    check(!publisher.has_value(), "blocked publisher cannot be created");
    bool diagnosed_name = false;
    bool diagnosed_reason = false;
    for (const auto& diagnostic : client.diagnostics()) {
        diagnosed_name = diagnosed_name || diagnostic.field.find("f0") != std::string::npos;
        diagnosed_reason = diagnosed_reason || !diagnostic.message.empty();
    }
    // @scenario hw/can/client#Diagnostics name the failing declaration
    check(diagnosed_name && diagnosed_reason,
          "diagnostics name the failing channel and failure reason");
    const auto reason = client.run();
    // @scenario hw/can/client#Failed publisher blocks run
    check(!reason.has_value() && reason.error() == nexigen::core::ErrorCode::InvalidArgument,
          "failed publisher blocks run with InvalidArgument");
    check(callbacks.load() == 0, "no callback invoked after failed publisher");
    check(client.shutdown().has_value(), "failed publisher client shutdown");
}

void test_client_sighup_stop_reason() {
    const std::vector<can::CanChannelConfig> configs{channel("h0", 1)};
    const char* client_args[] = {"can-client-test", "--app-id", "CLNT4"};
    auto created = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        3, client_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(created.has_value() && *created != nullptr, "sighup client create");
    if (!created.has_value() || !*created) {
        return;
    }
    auto& client = **created;
    std::jthread stopper{[] {
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        static_cast<void>(::kill(::getpid(), SIGHUP));
    }};
    const auto reason = client.run();
    stopper.join();
    // @scenario hw/can/client#Stop reason is returned
    check(reason.has_value() && *reason == app::StopReason::Sighup &&
              app::to_string(*reason) == "sighup",
          "SIGHUP returns Sighup with the sighup name");
    check(client.shutdown().has_value(), "sighup client shutdown");
}

void test_rejections() {
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    const char* no_id[] = {"can-client-test"};
    auto missing = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        1, no_id, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(!missing.has_value(), "missing app-id rejected");
    // @scenario hw/can/client#Missing application identity fails create
    check(!missing.has_value() &&
              missing.error().code == nexigen::core::ErrorCode::InvalidArgument &&
              missing.error().message.find("--app-id") != std::string::npos,
          "missing identity reports InvalidArgument naming --app-id");

    const char* help_args[] = {"can-client-test", "--help"};
    auto help = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        2, help_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(help.has_value() && *help == nullptr, "help returns null client");

    const std::vector<can::CanChannelConfig> duplicate{channel("dup", 1), channel("dup", 2)};
    auto bad = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", duplicate,
        app::TimeBaseMode::Embedded);
    check(!bad.has_value(), "duplicate channels rejected");
    // @scenario hw/can/client#Duplicate channel declaration is rejected
    check(!bad.has_value() && bad.error().code == nexigen::core::ErrorCode::InvalidArgument,
          "duplicate channel declaration reports InvalidArgument");

    const std::vector<can::CanChannelConfig> excessive(17, channel("can0", 1));
    auto many = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", excessive,
        app::TimeBaseMode::Embedded);
    check(!many.has_value(), "excessive channels rejected");
    std::vector<can::CanChannelConfig> unique_excess;
    for (std::uint16_t index = 0U; index < 17U; ++index) {
        unique_excess.push_back(
            channel("uc" + std::to_string(index), static_cast<std::uint16_t>(index + 1U)));
    }
    auto unique_many = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", unique_excess,
        app::TimeBaseMode::Embedded);
    // @scenario hw/can/client#More than sixteen channels is rejected
    // @scenario hw/can/bus#More than sixteen channels is rejected
    check(!unique_many.has_value() &&
              unique_many.error().code == nexigen::core::ErrorCode::InvalidArgument,
          "seventeen unique channels are rejected before creation");
}

/// Producer-announced `CanMessageBatch` schema (change
/// recorder-producer-schema-publication): the descriptor is generated from the
/// struct layout, so offsets, counts, and the blob size match the type.
// @scenario wire/schema-layout#Consumer descriptor JSON is unchanged
void test_can_message_batch_schema() {
    const com::SchemaDescriptor descriptor = can::can_message_batch_schema();
    check(descriptor.name_view() == "nexigen.hw.can.CanMessageBatch", "schema name");
    check(descriptor.encoding_view() == "nexigen.pod.v1", "schema encoding");

    const std::string text(reinterpret_cast<const char*>(descriptor.data.data()),
                           descriptor.data_size);
    const nlohmann::json document = nlohmann::json::parse(text, nullptr, false);
    check(document.is_object() && document.contains("fields"), "schema has fields");
    const auto& fields = document["fields"];
    check(fields.is_array() && fields.size() == 5U, "schema field count");

    check(fields[0]["name"] == "first_sequence", "first_sequence name");
    check(fields[0]["offset"].get<std::size_t>() == offsetof(wire::CanMessageBatch, first_sequence),
          "first_sequence offset");
    check(fields[1]["name"] == "channel_id", "channel_id name");
    check(fields[1]["offset"].get<std::size_t>() == offsetof(wire::CanMessageBatch, channel_id),
          "channel_id offset");
    check(fields[2]["name"] == "count", "count name");
    check(fields[2]["offset"].get<std::size_t>() == offsetof(wire::CanMessageBatch, count),
          "count offset");
    check(fields[3]["name"] == "reserved", "reserved name");
    check(fields[3]["offset"].get<std::size_t>() == offsetof(wire::CanMessageBatch, reserved),
          "reserved offset");
    check(fields[4]["name"] == "messages", "messages name");
    check(fields[4]["offset"].get<std::size_t>() == offsetof(wire::CanMessageBatch, messages),
          "messages offset");
    check(fields[4]["count"].get<std::size_t>() == sizeof(wire::CanMessageBatch::messages),
          "messages blob size");
    check(fields[4]["element_size"].get<std::size_t>() == 1U, "messages blob element size");
}

/// Producer-announced `CanChannelStatus` schema (change
/// event-schema-announcer): the descriptor is generated from the struct layout,
/// so every field name and offset matches the type.
void test_can_channel_status_schema() {
    const com::SchemaDescriptor descriptor = can::can_channel_status_schema();
    check(descriptor.name_view() == "nexigen.hw.can.CanChannelStatus", "status schema name");
    check(descriptor.encoding_view() == "nexigen.pod.v1", "status schema encoding");

    const std::string text(reinterpret_cast<const char*>(descriptor.data.data()),
                           descriptor.data_size);
    const nlohmann::json document = nlohmann::json::parse(text, nullptr, false);
    check(document.is_object() && document.contains("fields"), "status schema has fields");
    const auto& fields = document["fields"];
    check(fields.is_array() && fields.size() == 11U, "status schema field count");

    check(fields[0]["name"] == "state", "state name");
    check(fields[0]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, state),
          "state offset");
    check(fields[1]["name"] == "tx_error_counter", "tx_error_counter name");
    check(fields[1]["offset"].get<std::size_t>() ==
              offsetof(wire::CanChannelStatus, tx_error_counter),
          "tx_error_counter offset");
    check(fields[2]["name"] == "rx_error_counter", "rx_error_counter name");
    check(fields[2]["offset"].get<std::size_t>() ==
              offsetof(wire::CanChannelStatus, rx_error_counter),
          "rx_error_counter offset");
    check(fields[3]["name"] == "bus_off_count", "bus_off_count name");
    check(fields[3]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, bus_off_count),
          "bus_off_count offset");
    check(fields[4]["name"] == "error_frame_count", "error_frame_count name");
    check(fields[4]["offset"].get<std::size_t>() ==
              offsetof(wire::CanChannelStatus, error_frame_count),
          "error_frame_count offset");
    check(fields[5]["name"] == "rx_count", "rx_count name");
    check(fields[5]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, rx_count),
          "rx_count offset");
    check(fields[6]["name"] == "tx_count", "tx_count name");
    check(fields[6]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, tx_count),
          "tx_count offset");
    check(fields[7]["name"] == "dropped_count", "dropped_count name");
    check(fields[7]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, dropped_count),
          "dropped_count offset");
    check(fields[8]["name"] == "sequence_gap_count", "sequence_gap_count name");
    check(fields[8]["offset"].get<std::size_t>() ==
              offsetof(wire::CanChannelStatus, sequence_gap_count),
          "sequence_gap_count offset");
    check(fields[9]["name"] == "last_error_flags", "last_error_flags name");
    check(fields[9]["offset"].get<std::size_t>() ==
              offsetof(wire::CanChannelStatus, last_error_flags),
          "last_error_flags offset");
    check(fields[10]["name"] == "timestamp_ns", "timestamp_ns name");
    check(fields[10]["offset"].get<std::size_t>() == offsetof(wire::CanChannelStatus, timestamp_ns),
          "timestamp_ns offset");
}

} // namespace

int main() {
    run_client_test();
    test_client_callbacks_and_status();
    test_client_publishers();
    test_failed_publisher_blocks_run();
    test_client_sighup_stop_reason();
    test_rejections();
    test_can_message_batch_schema();
    test_can_channel_status_schema();
    std::printf("hw can client: %d checks, %d failures\n", checks.load(std::memory_order_relaxed),
                failures.load(std::memory_order_relaxed));
    return failures.load(std::memory_order_relaxed) == 0 ? 0 : 1;
}
