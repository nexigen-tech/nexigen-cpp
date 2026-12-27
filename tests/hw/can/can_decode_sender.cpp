// Test-only control app for the canmon decode smoke (change canmon-decode):
// publishes a fixed CANopen sequence for fixture node 5 on every channel.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <thread>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;

namespace {

using Runtime = app::Application<app::policies::ConsolePolicy>;

std::uint64_t env_u64(const char* name, std::uint64_t fallback) {
    const char* value = std::getenv(name);
    return value != nullptr ? std::strtoull(value, nullptr, 0) : fallback;
}

wire::CanMessage make_message(std::uint16_t channel_id, std::uint32_t can_id,
                              std::initializer_list<std::uint8_t> data,
                              std::uint64_t hardware_timestamp_ns) {
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.channel_id = channel_id;
    message.can_id = can_id;
    message.dlc = static_cast<std::uint8_t>(data.size());
    std::size_t index = 0U;
    for (const std::uint8_t byte : data) {
        if (index < message.data.size()) {
            message.data[index++] = byte;
        }
    }
    message.timestamp_source = wire::CanTimestampSource::Simulated;
    message.hardware_timestamp_ns = hardware_timestamp_ns;
    message.frame_flags.bits = wire::CanFrameFlags::has_hardware_timestamp;
    return message;
}

bool send_channel(Runtime& runtime, const can::CanChannelConfig& channel, std::uint64_t count,
                  std::uint64_t period_us) {
    auto service = can::tx_service(channel.name);
    if (!service) {
        return false;
    }
    auto* producer = runtime.publish<wire::CanMessageBatch>(*service, can::batch_channel_config());
    if (producer == nullptr) {
        return false;
    }
    auto next = std::chrono::steady_clock::now();
    for (std::uint64_t index = 0U; index < count; ++index) {
        const auto now = nexigen::chrono::Timestamp::now();
        const std::uint64_t base_ns = now ? now->nanoseconds() : 0U;
        wire::CanMessageBatch packet{};
        packet.channel_id = channel.channel_id;
        packet.first_sequence = index;
        packet.count = 6U;
        packet.messages[0] = make_message(channel.channel_id, 0x000U, {0x01U, 0x05U}, base_ns);
        packet.messages[1] =
            make_message(channel.channel_id, 0x085U,
                         {0x00U, 0x10U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}, base_ns + 1U);
        packet.messages[2] =
            make_message(channel.channel_id, 0x585U,
                         {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U}, base_ns + 2U);
        packet.messages[3] = make_message(channel.channel_id, 0x185U,
                                          {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU}, base_ns + 3U);
        packet.messages[4] = make_message(channel.channel_id, 0x705U, {0x05U}, base_ns + 4U);
        packet.messages[5] = make_message(channel.channel_id, 0x321U, {0x11U, 0x22U}, base_ns + 5U);
        const wire::CanMessage& first = packet.messages[0];
        static_cast<void>(producer->publish(packet, wire::event_tx, can::event_time(first),
                                            can::hardware_metadata(first)));
        if (period_us != 0U) {
            next += std::chrono::microseconds{period_us};
            std::this_thread::sleep_until(next);
        }
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    auto parsed = tools_can::parse_tool_options(argc, argv);
    if (!parsed || parsed->help) {
        return 1;
    }
    std::vector<const char*> app_argv{"can-decode-sender", "--app-id", parsed->app_id.c_str()};
    auto created = app::Application<app::policies::ConsolePolicy>::create(
        static_cast<int>(app_argv.size()), app_argv.data(), "can-decode-sender",
        parsed->embedded ? app::TimeBaseMode::Embedded : app::TimeBaseMode::External);
    if (!created || !*created) {
        return 1;
    }
    auto runtime = std::move(*created);
    const std::uint64_t count = env_u64("NEXIGEN_CAN_DECODE_SENDER_COUNT", 100U);
    const std::uint64_t period_us = env_u64("NEXIGEN_CAN_DECODE_SENDER_PERIOD_US", 20'000U);
    for (const auto& channel : parsed->channels) {
        if (!send_channel(*runtime, channel, count, period_us)) {
            return 1;
        }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds{300});
    return runtime->shutdown().has_value() ? 0 : 1;
}
