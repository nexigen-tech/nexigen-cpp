#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/hw/can/can_monitor_filter.hpp>
#include <nexigen/tools/can/can_client.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/hw/can/can_message_ring.hpp>

#include "decode_output.hpp"

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;
namespace decode = nexigen::canopen::decode;
namespace canmon = nexigen::tools::canmon;

namespace {

using Policy = app::policies::ConsolePolicy;
using Runtime = tools_can::CanClient<Policy>;
using MessageRing = can::detail::SpscRing<wire::CanMessage, 8192>;
using StatusRing = can::detail::SpscRing<wire::CanChannelStatus, 1024>;

using MonitorFilter = can::CanMonitorFilter;

std::string channel_name(std::span<const can::CanChannelConfig> channels, std::uint16_t id) {
    for (const auto& channel : channels) {
        if (channel.channel_id == id) {
            return channel.name;
        }
    }
    return "?";
}

void print_message(const MonitorFilter& filter, const wire::CanMessage& message,
                   const std::string& channel) {
    if (filter.json) {
        nlohmann::json json;
        wire::to_json(json, message);
        std::printf("%s\n", json.dump().c_str());
        std::fflush(stdout);
        return;
    }
    std::printf("[%s] %s\n", channel.c_str(), message.to_string().c_str());
}

void print_status(const MonitorFilter& filter, const wire::CanChannelStatus& status,
                  const std::string& channel) {
    if (filter.json) {
        nlohmann::json json;
        wire::to_json(json, status);
        std::printf("%s\n", json.dump().c_str());
        std::fflush(stdout);
        return;
    }
    std::printf("[%s] %s\n", channel.c_str(), status.to_string().c_str());
}

void print_decoded(const MonitorFilter& filter, const decode::CoDecoded& decoded,
                   const std::string& channel) {
    std::printf("%s\n", canmon::render(decoded, channel, filter.json).c_str());
    std::fflush(stdout);
}

const can::CanChannelConfig* find_channel(std::span<const can::CanChannelConfig> channels,
                                          std::string_view name) {
    const auto it =
        std::find_if(channels.begin(), channels.end(),
                     [name](const can::CanChannelConfig& channel) { return channel.name == name; });
    return it != channels.end() ? &*it : nullptr;
}

bool prepare_decode(const tools_can::CanToolOptions& options, decode::EdsLibrary& library,
                    decode::CanOpenRegistry& registry) {
    if (!options.decode && options.eds.empty()) {
        return true;
    }
    if (!options.decode) {
        std::fprintf(stderr, "canmon: --eds requires --decode\n%s",
                     std::string(tools_can::can_tool_usage()).c_str());
        return false;
    }
    if (options.eds.empty()) {
        std::fprintf(stderr, "canmon: --decode requires at least one --eds\n%s",
                     std::string(tools_can::can_tool_usage()).c_str());
        return false;
    }
    for (const tools_can::EdsBinding& binding : options.eds) {
        const std::string label = binding.to_string();
        if (binding.node < 1U || binding.node > 127U) {
            std::fprintf(stderr, "canmon: --eds %s: node %u outside 1..127\n", label.c_str(),
                         static_cast<unsigned>(binding.node));
            return false;
        }
        const can::CanChannelConfig* channel = find_channel(options.channels, binding.channel);
        if (channel == nullptr) {
            std::fprintf(stderr, "canmon: --eds %s: unknown channel '%s'\n", label.c_str(),
                         binding.channel.c_str());
            return false;
        }
        const decode::EdsLoadResult loaded = library.load(binding.path);
        if (loaded.failed || loaded.dictionary == nullptr) {
            const std::string reason = loaded.diagnostics.empty()
                                           ? "EDS load failed"
                                           : loaded.diagnostics.front().to_string();
            std::fprintf(stderr, "canmon: --eds %s: %s\n", label.c_str(), reason.c_str());
            return false;
        }
        const std::string alias = binding.channel + ":" + std::to_string(binding.node);
        const auto slot =
            registry.bind(channel->channel_id, static_cast<std::uint8_t>(binding.node), alias,
                          0xFF4FC3F7U, loaded.dictionary, binding.path);
        if (!slot) {
            const char* reason = "invalid binding";
            if (slot.error() == nexigen::core::ErrorCode::Conflict) {
                reason = "duplicate binding";
            } else if (slot.error() == nexigen::core::ErrorCode::ResourceExhausted) {
                reason = "registry capacity (128) reached";
            }
            std::fprintf(stderr, "canmon: --eds %s: %s\n", label.c_str(), reason);
            return false;
        }
    }
    return true;
}

struct DecodePipeline {
    decode::EdsLibrary library{};
    decode::CanOpenRegistry registry{};
    std::optional<decode::CanOpenDecoder> decoder{};

    bool prepare(const tools_can::CanToolOptions& options) {
        if (!prepare_decode(options, library, registry)) {
            return false;
        }
        if (options.decode) {
            decoder.emplace(registry);
            decoder->rebuild();
        }
        return true;
    }

    [[nodiscard]] decode::CanOpenDecoder* active() noexcept {
        return decoder.has_value() ? &*decoder : nullptr;
    }
};

bool setup_filter(const tools_can::CanToolOptions& options, MonitorFilter& filter) {
    filter.channel = options.filter_channel;
    filter.id = options.filter_id;
    filter.has_id = options.has_filter_id;
    filter.errors_only = options.errors_only;
    filter.json = options.json;
    if (!options.filter_kind.empty()) {
        if (!wire::from_string(options.filter_kind, filter.kind)) {
            std::fprintf(stderr, "canmon: invalid --filter-kind\n");
            return false;
        }
        filter.has_kind = true;
    }
    if (!options.filter_origin.empty()) {
        if (!wire::from_string(options.filter_origin, filter.origin)) {
            std::fprintf(stderr, "canmon: invalid --filter-origin\n");
            return false;
        }
        filter.has_origin = true;
    }
    return true;
}

bool subscribe_channels(Runtime& runtime, std::span<const can::CanChannelConfig> channels,
                        MessageRing& messages, StatusRing& statuses,
                        std::atomic<std::uint64_t>& dropped) {
    for (const auto& channel : channels) {
        const bool rx_ok = runtime.subscribe_with_loss(
            channel.name,
            [&messages, &dropped](const wire::CanMessage& message) {
                if (!messages.try_push(message)) {
                    dropped.fetch_add(1U, std::memory_order_relaxed);
                }
            },
            [](const nexigen::com::LossInfo&) {});
        const bool status_ok = runtime.subscribe_status(
            channel.name, [&statuses, &dropped](const wire::CanChannelStatus& value) {
                if (!statuses.try_push(value)) {
                    dropped.fetch_add(1U, std::memory_order_relaxed);
                }
            });
        if (!rx_ok || !status_ok) {
            return false;
        }
    }
    return true;
}

void render_loop(MessageRing& messages, StatusRing& statuses, const MonitorFilter& filter,
                 std::span<const can::CanChannelConfig> channels,
                 std::atomic<std::uint64_t>& dropped, decode::CanOpenDecoder* decoder,
                 std::stop_token token) {
    wire::CanMessage message{};
    wire::CanChannelStatus status{};
    while (!token.stop_requested() || messages.size() > 0U || statuses.size() > 0U) {
        while (messages.try_pop(message)) {
            const std::string name = channel_name(channels, message.channel_id);
            if (matches(filter, message, name)) {
                if (decoder != nullptr && message.kind == wire::CanMessageKind::ClassicData) {
                    const std::uint64_t now_ns = static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count());
                    const decode::CoDecoded decoded = decoder->decode(message, 0U, now_ns);
                    if (decoded.status != decode::CoDecodeStatus::Unavailable) {
                        print_decoded(filter, decoded, name);
                        continue;
                    }
                }
                print_message(filter, message, name);
            }
        }
        while (statuses.try_pop(status)) {
            print_status(filter, status, "status");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    if (dropped.load() > 0U) {
        std::fprintf(stderr, "canmon: display dropped=%llu\n",
                     static_cast<unsigned long long>(dropped.load()));
    }
}

} // namespace

int run_monitor(const tools_can::CanToolOptions& options, const MonitorFilter& filter,
                decode::CanOpenDecoder* decoder) {
    std::vector<const char*> app_argv{"nexigen-canmon", "--app-id", options.app_id.c_str()};
    if (!options.app_name.empty()) {
        app_argv.push_back("--app-name");
        app_argv.push_back(options.app_name.c_str());
    }
    auto created = Runtime::create(
        static_cast<int>(app_argv.size()), app_argv.data(), "nexigen-canmon", options.channels,
        options.embedded ? app::TimeBaseMode::Embedded : app::TimeBaseMode::External);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    MessageRing messages{};
    StatusRing statuses{};
    std::atomic<std::uint64_t> dropped{0};
    if (!subscribe_channels(*runtime, options.channels, messages, statuses, dropped)) {
        return 1;
    }
    std::jthread renderer{[&](std::stop_token token) {
        render_loop(messages, statuses, filter, options.channels, dropped, decoder, token);
    }};
    const auto reason = runtime->run();
    renderer.request_stop();
    renderer.join();
    std::uint64_t transport_losses = 0;
    for (const auto& channel : options.channels) {
        if (const auto stats = runtime->stats(channel.name); stats.has_value()) {
            transport_losses += stats->losses;
        }
    }
    if (transport_losses > 0U) {
        std::fprintf(stderr, "canmon: transport losses=%llu\n",
                     static_cast<unsigned long long>(transport_losses));
    }
    const auto status = runtime->shutdown();
    return reason && status ? app::exit_code(*reason) : 1;
}

int main(int argc, char** argv) {
    auto parsed = tools_can::parse_tool_options(argc, argv, true);
    if (!parsed) {
        std::fprintf(stderr, "%s", std::string(tools_can::can_tool_usage()).c_str());
        return 1;
    }
    if (parsed->help) {
        std::fputs(std::string(tools_can::can_tool_usage()).c_str(), stdout);
        return 0;
    }
    DecodePipeline pipeline{};
    if (!pipeline.prepare(*parsed)) {
        return 1;
    }
    MonitorFilter filter{};
    if (!setup_filter(*parsed, filter)) {
        return 1;
    }
    return run_monitor(*parsed, filter, pipeline.active());
}
