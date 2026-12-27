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

bool send_status(const can::CanChannelConfig& config) {
    auto node = com::Node::create();
    auto name = com::ServiceName::create(can::status_service(config.name)->c_str());
    if (!node || !name) {
        return false;
    }
    com::ChannelConfig channel_config{};
    auto channel = com::EventChannel<wire::CanChannelStatus>::create(*node, *name, channel_config);
    if (!channel) {
        return false;
    }
    auto producer = channel->producer("RAW");
    if (!producer) {
        return false;
    }
    wire::CanChannelStatus status{};
    status.state = wire::CanChannelState::Active;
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
    check(callback_thread.load() == caller, "callbacks on run thread");
    check(tx_count.load() >= 1, "tx publication observed");
}

void check_stats(tools_can::CanClient<app::policies::ConsolePolicy>& client,
                 can::CanPublisher* publisher0, can::CanPublisher* publisher1) {
    const auto stats0 = client.stats("can0");
    const auto stats1 = client.stats("can1");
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

void test_rejections() {
    const std::vector<can::CanChannelConfig> configs{channel("can0", 1)};
    const char* no_id[] = {"can-client-test"};
    auto missing = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        1, no_id, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(!missing.has_value(), "missing app-id rejected");

    const char* help_args[] = {"can-client-test", "--help"};
    auto help = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        2, help_args, "can-client-test", configs, app::TimeBaseMode::Embedded);
    check(help.has_value() && *help == nullptr, "help returns null client");

    const std::vector<can::CanChannelConfig> duplicate{channel("dup", 1), channel("dup", 2)};
    auto bad = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", duplicate,
        app::TimeBaseMode::Embedded);
    check(!bad.has_value(), "duplicate channels rejected");

    const std::vector<can::CanChannelConfig> excessive(17, channel("can0", 1));
    auto many = tools_can::CanClient<app::policies::ConsolePolicy>::create(
        static_cast<int>(args().size()), args().data(), "can-client-test", excessive,
        app::TimeBaseMode::Embedded);
    check(!many.has_value(), "excessive channels rejected");
}

/// Producer-announced `CanMessageBatch` schema (change
/// recorder-producer-schema-publication): the descriptor is generated from the
/// struct layout, so offsets, counts, and the blob size match the type.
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
    test_rejections();
    test_can_message_batch_schema();
    test_can_channel_status_schema();
    std::printf("hw can client: %d checks, %d failures\n", checks.load(std::memory_order_relaxed),
                failures.load(std::memory_order_relaxed));
    return failures.load(std::memory_order_relaxed) == 0 ? 0 : 1;
}
