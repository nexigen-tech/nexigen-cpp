#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;

namespace {

using Policy = app::policies::ConsolePolicy;
using Runtime = app::Application<Policy>;

struct VirtualChannel {
    std::string name;
    std::uint16_t channel_id{0};
    std::uint64_t heartbeat_interval_ns{1'000'000'000ULL};
    nexigen::com::EventProducer<wire::CanMessageBatch>* rx{nullptr};
    std::atomic<std::uint64_t> sequence{0};
    std::atomic<std::uint64_t> batch_sequence{0};
    std::atomic<std::uint64_t> last_activity_ns{0};
    std::uint64_t last_heartbeat_ns{0};
    std::optional<wire::CanMessage> reorder_pending{};
};

using ChannelList = std::vector<std::unique_ptr<VirtualChannel>>;

std::uint64_t now_ns() {
    const auto now = nexigen::chrono::Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}

void publish_batch(VirtualChannel& channel, wire::CanMessageBatch batch) {
    if (batch.count == 0U) {
        return;
    }
    batch.channel_id = channel.channel_id;
    batch.first_sequence = channel.batch_sequence.fetch_add(batch.count);
    for (std::size_t index = 0; index < batch.count; ++index) {
        wire::CanMessage& message = batch.messages[index];
        message.channel_id = channel.channel_id;
        message.timestamp_source = wire::CanTimestampSource::Simulated;
        if (message.hardware_timestamp_ns == 0U) {
            message.hardware_timestamp_ns = now_ns();
        }
        message.hardware_sequence = channel.sequence.fetch_add(1U) + 1U;
        message.frame_flags.bits |= wire::CanFrameFlags::has_hardware_timestamp |
                                    wire::CanFrameFlags::has_hardware_sequence;
        if (message.kind != wire::CanMessageKind::BusIdle) {
            channel.last_activity_ns.store(message.hardware_timestamp_ns);
        }
    }
    const wire::CanMessage& first = batch.messages[0];
    static_cast<void>(channel.rx->publish(batch, wire::event_rx, can::event_time(first),
                                          can::hardware_metadata(first)));
}

void publish(VirtualChannel& channel, wire::CanMessage message) {
    wire::CanMessageBatch batch{};
    batch.channel_id = channel.channel_id;
    batch.count = 1U;
    batch.messages[0] = message;
    publish_batch(channel, batch);
}

void append_message(VirtualChannel& channel, wire::CanMessageBatch& batch,
                    wire::CanMessage message) {
    if (batch.count == wire::CanMessageBatch::max_messages) {
        publish_batch(channel, batch);
        batch.clear();
        batch.channel_id = channel.channel_id;
    }
    batch.messages[batch.count++] = message;
}

void publish_faults(VirtualChannel& channel, const tools_can::CanToolOptions& options,
                    wire::CanMessageBatch& batch) {
    const auto add = [&](std::uint32_t flags) {
        wire::CanMessage error{};
        error.kind = wire::CanMessageKind::Error;
        error.error_flags.bits = flags;
        error.origin = wire::CanMessageOrigin::LocalTransmit;
        append_message(channel, batch, error);
    };
    if (options.inject_errors) {
        add(wire::CanErrorFlags::bit_error);
    }
    if (options.inject_overload) {
        wire::CanMessage overload{};
        overload.kind = wire::CanMessageKind::Overload;
        overload.origin = wire::CanMessageOrigin::LocalTransmit;
        append_message(channel, batch, overload);
    }
    if (options.inject_bus_off) {
        add(wire::CanErrorFlags::bus_off);
    }
    if (options.inject_warning) {
        add(wire::CanErrorFlags::error_warning);
    }
    if (options.inject_passive) {
        add(wire::CanErrorFlags::error_passive);
    }
}

void loopback(VirtualChannel& channel, const tools_can::CanToolOptions& options,
              std::mt19937_64& rng, const wire::CanMessageBatch& input) {
    if (input.count == 0U) {
        return;
    }
    if (options.latency_ns != 0U || options.jitter_ns != 0U) {
        const std::uint64_t jitter = options.jitter_ns == 0U ? 0U : rng() % options.jitter_ns;
        std::this_thread::sleep_for(std::chrono::nanoseconds{options.latency_ns + jitter});
    }
    wire::CanMessageBatch output{};
    output.channel_id = channel.channel_id;
    for (std::size_t index = 0; index < input.count; ++index) {
        if (options.inject_drop && (rng() % 10U) == 0U) {
            continue;
        }
        publish_faults(channel, options, output);
        wire::CanMessage echo = input.messages[index];
        echo.origin = wire::CanMessageOrigin::LocalTransmit;
        if (options.inject_reorder) {
            if (!channel.reorder_pending.has_value()) {
                channel.reorder_pending = echo;
                continue;
            }
            append_message(channel, output, echo);
            append_message(channel, output, *channel.reorder_pending);
            channel.reorder_pending.reset();
            continue;
        }
        if (options.inject_burst) {
            append_message(channel, output, echo);
            append_message(channel, output, echo);
            append_message(channel, output, echo);
            continue;
        }
        append_message(channel, output, echo);
        if (options.inject_duplicate && (rng() % 10U) == 0U) {
            append_message(channel, output, echo);
        }
    }
    publish_batch(channel, output);
}

bool setup_channels(Runtime& runtime, const tools_can::CanToolOptions& options,
                    ChannelList& channels, std::mt19937_64& rng) {
    for (const auto& config : options.channels) {
        auto vbus_rx = can::vbus_rx_service(config.name);
        auto vbus_tx = can::vbus_tx_service(config.name);
        if (!vbus_rx || !vbus_tx) {
            return false;
        }
        auto channel = std::make_unique<VirtualChannel>();
        channel->name = config.name;
        channel->channel_id = config.channel_id;
        channel->heartbeat_interval_ns = config.heartbeat_interval_ns;
        channel->last_activity_ns.store(now_ns());
        const auto batch_config = can::batch_channel_config();
        auto* rx = runtime.publish<wire::CanMessageBatch>(*vbus_rx, batch_config);
        channel->rx = rx;
        if (channel->rx == nullptr) {
            return false;
        }
        auto* raw = channel.get();
        const bool attached = runtime.subscribe_with_config<wire::CanMessageBatch>(
            *vbus_tx,
            [raw, &options, &rng](const wire::CanMessageBatch& batch) {
                loopback(*raw, options, rng, batch);
            },
            batch_config);
        if (!attached) {
            return false;
        }
        channels.push_back(std::move(channel));
    }
    return true;
}

void heartbeat_loop(ChannelList& channels, const tools_can::CanToolOptions& options,
                    std::stop_token token) {
    std::uint64_t last_external_ns = 0;
    while (!token.stop_requested()) {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        const std::uint64_t now = now_ns();
        const bool external_due = options.external && now - last_external_ns >= 500'000'000ULL;
        for (auto& channel : channels) {
            const std::uint64_t last = channel->last_activity_ns.load();
            if (channel->heartbeat_interval_ns != 0U &&
                now - last >= channel->heartbeat_interval_ns &&
                now - channel->last_heartbeat_ns >= channel->heartbeat_interval_ns) {
                wire::CanMessage idle{};
                idle.kind = wire::CanMessageKind::BusIdle;
                idle.origin = wire::CanMessageOrigin::ExternalDevice;
                idle.idle_duration_ns = now - last;
                publish(*channel, idle);
                channel->last_heartbeat_ns = now;
            }
            if (external_due) {
                wire::CanMessage external{};
                external.kind = wire::CanMessageKind::ClassicData;
                external.can_id = 0x200U;
                external.dlc = 2;
                external.data[0] = 0xE0;
                external.data[1] = 0x01;
                external.origin = wire::CanMessageOrigin::ExternalDevice;
                publish(*channel, external);
            }
        }
        if (external_due) {
            last_external_ns = now;
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    auto parsed = tools_can::parse_tool_options(argc, argv);
    if (!parsed) {
        std::fprintf(stderr, "%s", std::string(tools_can::can_tool_usage()).c_str());
        return 1;
    }
    if (parsed->help) {
        std::fputs(std::string(tools_can::can_tool_usage()).c_str(), stdout);
        return 0;
    }
    std::vector<const char*> app_argv{"nexigen-canvbus", "--app-id", parsed->app_id.c_str()};
    if (!parsed->app_name.empty()) {
        app_argv.push_back("--app-name");
        app_argv.push_back(parsed->app_name.c_str());
    }
    auto created = Runtime::create(
        static_cast<int>(app_argv.size()), app_argv.data(), "nexigen-canvbus",
        parsed->embedded ? app::TimeBaseMode::Embedded : app::TimeBaseMode::External);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    std::mt19937_64 rng{parsed->seed};
    ChannelList channels;
    if (!setup_channels(*runtime, *parsed, channels, rng)) {
        return 1;
    }
    // Announce the simulated payload schema on the run-scoped schema channel so
    // a recorder can decode the batches. A no-op when NEXIGEN_RUN_ID is unset.
    nexigen::com::SchemaAnnouncer schema_announcer{runtime->node(),
                                                   can::can_message_batch_schema()};
    std::jthread heartbeat{
        [&channels, &parsed](std::stop_token token) { heartbeat_loop(channels, *parsed, token); }};
    std::jthread duration{[&parsed](std::stop_token token) {
        if (parsed->duration_ms == 0U) {
            return;
        }
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds{parsed->duration_ms};
        while (!token.stop_requested() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds{50});
        }
        if (!token.stop_requested()) {
            static_cast<void>(::kill(::getpid(), SIGTERM));
        }
    }};
    const auto reason = runtime->run();
    heartbeat.request_stop();
    duration.request_stop();
    heartbeat.join();
    duration.join();
    const auto status = runtime->shutdown();
    return reason && status ? app::exit_code(*reason) : 1;
}
