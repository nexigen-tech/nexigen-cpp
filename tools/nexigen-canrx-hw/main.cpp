// Hardware receiver skeleton: vendor driver stream -> iceoryx2.
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/hw/can/can_service_names.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>
#include <nexigen/hw/can/com/can_receiver.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>

#include "detail/can_tool_common.hpp"

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;
namespace wire = nexigen::wire::can;

using Runtime = app::Application<app::policies::ConsolePolicy>;

int main(int argc, char** argv) {
    auto parsed = tools_can::parse_tool_options(argc, argv);
    if (!parsed || parsed->help) {
        std::fputs(std::string(tools_can::can_tool_usage()).c_str(), stdout);
        return parsed ? 0 : 1;
    }
    std::vector<const char*> app_argv{"nexigen-canrx-hw", "--app-id", parsed->app_id.c_str()};
    auto created = Runtime::create(
        static_cast<int>(app_argv.size()), app_argv.data(), "nexigen-canrx-hw",
        parsed->embedded ? app::TimeBaseMode::Embedded : app::TimeBaseMode::External);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    auto producers = nexigen::tools::can::make_rx_producers(*runtime, parsed->channels);
    auto status_producers = nexigen::tools::can::make_status_producers(*runtime, parsed->channels);
    if (!producers || !status_producers) {
        return 1;
    }
    can::VendorCanDriver driver{};
    can::CanReceiver receiver{driver, runtime->node(), parsed->channels, *producers,
                              *status_producers};
    if (auto started = receiver.start(); !started) {
        std::fprintf(stderr, "canrx-hw: %s (fill VendorCanDriver)\n",
                     std::string(nexigen::core::to_string(started.error())).c_str());
        return 1;
    }
    const auto reason = runtime->run();
    receiver.stop();
    const auto status = runtime->shutdown();
    return reason && status ? app::exit_code(*reason) : 1;
}
