// nexigen tools CAN helpers (change raise-aggregate-coverage, task 5.2):
// producer creation and transmitter subscription against a live app runtime.
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>

#include "../../tools/detail/can_tool_common.hpp"

namespace app = nexigen::app;
namespace com = nexigen::com;
namespace can = nexigen::hw::can;
namespace wire = nexigen::wire::can;
namespace tools_can = nexigen::tools::can;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

using Runtime = app::Application<app::policies::ConsolePolicy>;

// Deterministic error path: a runtime whose publish() fails exercises the
// `producer == nullptr` returns in the shared CAN helpers. CI reaches one of
// them only when the live service happens to fail; the stub makes the
// hardware-deferred `tools-hw` floor independent of the host.
struct FailingPublishRuntime {
    template <class Message, class Service, class Config>
    com::EventProducer<Message>* publish(Service&, const Config&) noexcept {
        return nullptr;
    }
};

} // namespace

int main() {
    std::vector<const char*> argv{"can-common-test", "-aican-common"};
    auto created = Runtime::create(static_cast<int>(argv.size()), const_cast<char**>(argv.data()),
                                   "can-common-test", app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value()) {
        std::printf("can_tool_common: %d checks, %d failures\n", g_checks, g_failures);
        return 1;
    }
    if (!*created) {
        std::printf("can_tool_common: %d checks, %d failures (runtime disabled)\n", g_checks,
                    g_failures);
        return g_failures == 0 ? 0 : 1;
    }
    auto runtime = std::move(*created);

    std::vector<can::CanChannelConfig> channels(2);
    channels[0].name = "can0";
    channels[0].channel_id = 0;
    channels[1].name = "can1";
    channels[1].channel_id = 1;

    const auto rx = tools_can::make_rx_producers(*runtime, channels);
    NX_CHECK(rx.has_value());
    auto status = tools_can::make_status_producers(*runtime, channels);
    NX_CHECK(status.has_value());

    can::VendorCanDriver driver;
    std::span<com::EventProducer<wire::CanChannelStatus>*> status_span{};
    if (status.has_value()) {
        status_span =
            std::span<com::EventProducer<wire::CanChannelStatus>*>(status->data(), status->size());
    }
    can::CanTransmitter transmitter{driver, runtime->node(), channels, status_span};
    NX_CHECK(tools_can::subscribe_tx(*runtime, channels, transmitter));

    // Invalid channel names fail service-name creation in every helper.
    std::vector<can::CanChannelConfig> invalid(1);
    invalid[0].name = std::string(400, 'x');
    NX_CHECK(!tools_can::make_rx_producers(*runtime, invalid).has_value());
    NX_CHECK(!tools_can::make_status_producers(*runtime, invalid).has_value());
    NX_CHECK(!tools_can::subscribe_tx(*runtime, invalid, transmitter));

    // A runtime whose publish() returns nullptr exercises the shared helpers'
    // SystemError returns without depending on a live service.
    FailingPublishRuntime failing;
    NX_CHECK(!tools_can::make_rx_producers(failing, channels).has_value());
    NX_CHECK(!tools_can::make_status_producers(failing, channels).has_value());

    NX_CHECK(runtime->shutdown().has_value());
    std::printf("can_tool_common: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
