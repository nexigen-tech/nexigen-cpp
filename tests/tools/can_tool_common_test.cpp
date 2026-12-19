// nexigen tools CAN helpers (change raise-aggregate-coverage, task 5.2):
// producer creation and transmitter subscription against a live app runtime.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/application_create_error.hpp>
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/com/event/event_producer.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/can_channel_config.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>

#include "../../tools/detail/can_hw_tool.hpp"
#include "../../tools/detail/can_tool_common.hpp"
#include "../hw/can/fake_can_driver.hpp"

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

struct FakeHwControl {
    nexigen::core::Result<app::StopReason> run_outcome{app::StopReason::None};
    nexigen::core::Status shutdown_status{};
    bool publish_ok{true};
    bool subscribe_ok{true};
    bool deliver_subscribe_batch{false};
};

class FakeCanHwRuntime {
public:
    explicit FakeCanHwRuntime(FakeHwControl& control) noexcept : control_(&control) {
        auto created = com::Node::create();
        if (created.has_value()) {
            node_.emplace(std::move(*created));
        }
    }

    [[nodiscard]] com::Node& node() noexcept { return *node_; }

    [[nodiscard]] nexigen::core::Result<app::StopReason> run() noexcept {
        return control_->run_outcome;
    }

    [[nodiscard]] nexigen::core::Status shutdown() noexcept { return control_->shutdown_status; }

    template <class Message, class Service, class Config>
    com::EventProducer<Message>* publish(Service& service, const Config& config) noexcept {
        if (!control_->publish_ok || !node_.has_value()) {
            return nullptr;
        }
        auto name = com::ServiceName::create(service.c_str());
        if (!name.has_value()) {
            return nullptr;
        }
        auto created = com::EventProducer<Message>::create(*node_, *name, config);
        if (!created.has_value()) {
            return nullptr;
        }
        auto holder = std::make_shared<com::EventProducer<Message>>(std::move(*created));
        auto* raw = holder.get();
        owned_.push_back(std::move(holder));
        return raw;
    }

    template <class Message, class Callback, class Config>
    bool subscribe_with_config(std::string_view, Callback&& callback, const Config&) noexcept {
        if (!control_->subscribe_ok) {
            return false;
        }
        if constexpr (std::is_same_v<Message, wire::CanMessageBatch>) {
            if (control_->deliver_subscribe_batch) {
                wire::CanMessageBatch batch{};
                batch.channel_id = 1U;
                batch.count = 1U;
                batch.messages[0].kind = wire::CanMessageKind::ClassicData;
                batch.messages[0].channel_id = 1U;
                batch.messages[0].hardware_timestamp_ns = 100U;
                callback(batch);
            }
        }
        return true;
    }

private:
    FakeHwControl* control_{nullptr};
    std::optional<com::Node> node_{};
    std::vector<std::shared_ptr<void>> owned_{};
};

using FakeRuntimePtr = std::unique_ptr<FakeCanHwRuntime>;
using FakeCreateResult = nexigen::core::Result<FakeRuntimePtr, app::ApplicationCreateError>;

FakeCreateResult create_fake_runtime(FakeHwControl& control, bool null_runtime) {
    if (null_runtime) {
        return FakeRuntimePtr{};
    }
    return std::make_unique<FakeCanHwRuntime>(control);
}

FakeCreateResult fail_fake_runtime() {
    return std::unexpected(
        app::ApplicationCreateError{nexigen::core::ErrorCode::SystemError, "boom"});
}

void expect_code(int actual, int expected) {
    NX_CHECK(actual == expected);
}

int run_rx_fake(FakeHwControl& control, can::test::FakeCanDriver& driver,
                std::vector<const char*>& args, bool null_runtime = false) {
    return tools_can::run_rx_hw<FakeCanHwRuntime>(
        static_cast<int>(args.size()), const_cast<char**>(args.data()),
        [&](int, const char* const*, bool) { return create_fake_runtime(control, null_runtime); },
        driver);
}

int run_tx_fake(FakeHwControl& control, can::test::FakeCanDriver& driver,
                std::vector<const char*>& args, bool null_runtime = false) {
    return tools_can::run_tx_hw<FakeCanHwRuntime>(
        static_cast<int>(args.size()), const_cast<char**>(args.data()),
        [&](int, const char* const*, bool) { return create_fake_runtime(control, null_runtime); },
        driver);
}

void test_hw_tool_orchestration() {
    std::vector<const char*> args{"hw-tool",   "--app-id",    "FAKEHW",
                                  "--channel", "edge0=vcan0", "--embedded"};
    const int success_code = app::exit_code(app::StopReason::None);

    {
        FakeHwControl control{};
        can::test::FakeCanDriver driver{};
        expect_code(run_rx_fake(control, driver, args), success_code);
        expect_code(run_tx_fake(control, driver, args), success_code);
        NX_CHECK(driver.opened.empty());
    }
    {
        FakeHwControl control{};
        can::test::FakeCanDriver driver{};
        expect_code(run_rx_fake(control, driver, args, true), 0);
        expect_code(run_tx_fake(control, driver, args, true), 0);
    }
    {
        can::test::FakeCanDriver driver{};
        auto result = tools_can::run_rx_hw<FakeCanHwRuntime>(
            static_cast<int>(args.size()), const_cast<char**>(args.data()),
            [](int, const char* const*, bool) { return fail_fake_runtime(); }, driver);
        expect_code(result, 1);
        result = tools_can::run_tx_hw<FakeCanHwRuntime>(
            static_cast<int>(args.size()), const_cast<char**>(args.data()),
            [](int, const char* const*, bool) { return fail_fake_runtime(); }, driver);
        expect_code(result, 1);
    }
    {
        FakeHwControl control{};
        control.publish_ok = false;
        can::test::FakeCanDriver driver{};
        expect_code(run_rx_fake(control, driver, args), 1);
        expect_code(run_tx_fake(control, driver, args), 1);
    }
    {
        FakeHwControl control{};
        control.subscribe_ok = false;
        can::test::FakeCanDriver driver{};
        expect_code(run_tx_fake(control, driver, args), 1);
    }
    {
        FakeHwControl control{};
        control.deliver_subscribe_batch = true;
        can::test::FakeCanDriver driver{};
        expect_code(run_tx_fake(control, driver, args), success_code);
    }
    {
        FakeHwControl control{};
        can::test::FakeCanDriver driver{};
        driver.fail_open = true;
        expect_code(run_rx_fake(control, driver, args), 1);
        expect_code(run_tx_fake(control, driver, args), 1);
        NX_CHECK(driver.opened.empty());
    }
    {
        FakeHwControl control{};
        control.run_outcome = std::unexpected(nexigen::core::ErrorCode::SystemError);
        can::test::FakeCanDriver driver{};
        expect_code(run_rx_fake(control, driver, args), 1);
        expect_code(run_tx_fake(control, driver, args), 1);
    }
    {
        FakeHwControl control{};
        control.shutdown_status = std::unexpected(nexigen::core::ErrorCode::SystemError);
        can::test::FakeCanDriver driver{};
        expect_code(run_rx_fake(control, driver, args), 1);
        expect_code(run_tx_fake(control, driver, args), 1);
    }
    {
        FakeHwControl control{};
        can::test::FakeCanDriver driver{};
        std::vector<const char*> help{"hw-tool", "--help"};
        expect_code(run_rx_fake(control, driver, help), 0);
        expect_code(run_tx_fake(control, driver, help), 0);
        std::vector<const char*> empty{"hw-tool"};
        expect_code(run_rx_fake(control, driver, empty), 1);
        expect_code(run_tx_fake(control, driver, empty), 1);
    }
}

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

    test_hw_tool_orchestration();

    NX_CHECK(runtime->shutdown().has_value());
    std::printf("can_tool_common: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
