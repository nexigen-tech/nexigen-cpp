#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/hw/can/com/can_transport.hpp>
#include <nexigen/hw/can/com/virtual_can_driver.hpp>

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;

namespace {
using Policy = app::policies::ConsolePolicy;
using Runtime = app::Application<Policy>;

nexigen::core::Result<std::vector<nexigen::com::EventProducer<wire::CanChannelStatus>*>>
make_status_producers(Runtime& runtime, std::span<const can::CanChannelConfig> channels) {
    std::vector<nexigen::com::EventProducer<wire::CanChannelStatus>*> producers;
    producers.reserve(channels.size());
    for (const auto& channel : channels) {
        auto service = can::status_service(channel.name);
        if (!service) {
            return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
        }
        auto* producer =
            runtime.publish<wire::CanChannelStatus>(*service, can::status_channel_config());
        if (producer == nullptr) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        producers.push_back(producer);
    }
    return producers;
}
bool subscribe_tx(Runtime& runtime, std::span<const can::CanChannelConfig> channels,
                  can::CanTransmitter& transmitter) {
    for (const auto& channel : channels) {
        auto service = can::tx_service(channel.name);
        if (!service) {
            return false;
        }
        const bool attached = runtime.subscribe_with_config<wire::CanMessageBatch>(
            *service,
            [&transmitter, name = channel.name](const wire::CanMessageBatch& batch) {
                static_cast<void>(transmitter.enqueue_batch(name, batch));
            },
            can::batch_channel_config());
        if (!attached) {
            return false;
        }
    }
    return true;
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
    if (parsed->backend != "virtual") {
        std::fprintf(stderr, "cantx: hardware backend is not linked in this build\n");
        return 1;
    }
    std::vector<const char*> app_argv{"nexigen-cantx", "--app-id", parsed->app_id.c_str()};
    if (!parsed->app_name.empty()) {
        app_argv.push_back("--app-name");
        app_argv.push_back(parsed->app_name.c_str());
    }
    auto created = Runtime::create(
        static_cast<int>(app_argv.size()), app_argv.data(), "nexigen-cantx",
        parsed->embedded ? app::TimeBaseMode::Embedded : app::TimeBaseMode::External);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    auto driver = std::make_unique<can::VirtualCanDriver>(parsed->app_id);
    if (!driver->usable()) {
        std::fprintf(stderr, "cantx: virtual driver could not start\n");
        return 1;
    }
    auto status_producers = make_status_producers(*runtime, parsed->channels);
    if (!status_producers) {
        return 1;
    }
    can::CanTransmitter transmitter{*driver, runtime->node(), parsed->channels, *status_producers};
    if (!subscribe_tx(*runtime, parsed->channels, transmitter)) {
        return 1;
    }
    if (auto started = transmitter.start(); !started) {
        std::fprintf(stderr, "cantx: %s\n",
                     std::string(nexigen::core::to_string(started.error())).c_str());
        return 1;
    }
    const auto reason = runtime->run();
    transmitter.stop();
    const auto status = runtime->shutdown();
    return reason && status ? app::exit_code(*reason) : 1;
}
