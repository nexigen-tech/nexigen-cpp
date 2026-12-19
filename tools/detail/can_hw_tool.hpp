#pragma once

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <nexigen/app/application_events.hpp>
#include <nexigen/app/stop_reason.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/hw/can/com/can_receiver.hpp>
#include <nexigen/hw/can/com/can_transmitter.hpp>
#include <nexigen/tools/can/can_tool_options.hpp>

#include "can_tool_common.hpp"

namespace nexigen::tools::can {

/// @brief Shared hardware receiver orchestration, templated on runtime/driver.
/// @param argc Argument count from `main`.
/// @param argv Argument vector from `main`.
/// @param create_runtime Callable creating the runtime for the parsed options.
/// @param driver Driver implementation handed to the receiver.
/// @return Process exit code.
template <class Runtime, class CreateRuntime, class Driver>
int run_rx_hw(int argc, char** argv, CreateRuntime&& create_runtime, Driver&& driver) {
    auto parsed = parse_tool_options(argc, argv);
    if (!parsed || parsed->help) {
        std::fputs(std::string(can_tool_usage()).c_str(), stdout);
        return parsed ? 0 : 1;
    }
    std::vector<const char*> app_argv{"nexigen-canrx-hw", "--app-id", parsed->app_id.c_str()};
    auto created =
        create_runtime(static_cast<int>(app_argv.size()), app_argv.data(), parsed->embedded);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    auto producers = make_rx_producers(*runtime, parsed->channels);
    auto status_producers = make_status_producers(*runtime, parsed->channels);
    if (!producers || !status_producers) {
        return 1;
    }
    hw::can::CanReceiver receiver{driver, runtime->node(), parsed->channels, *producers,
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

/// @brief Shared hardware transmitter orchestration, templated on runtime/driver.
/// @param argc Argument count from `main`.
/// @param argv Argument vector from `main`.
/// @param create_runtime Callable creating the runtime for the parsed options.
/// @param driver Driver implementation handed to the transmitter.
/// @return Process exit code.
template <class Runtime, class CreateRuntime, class Driver>
int run_tx_hw(int argc, char** argv, CreateRuntime&& create_runtime, Driver&& driver) {
    auto parsed = parse_tool_options(argc, argv);
    if (!parsed || parsed->help) {
        std::fputs(std::string(can_tool_usage()).c_str(), stdout);
        return parsed ? 0 : 1;
    }
    std::vector<const char*> app_argv{"nexigen-cantx-hw", "--app-id", parsed->app_id.c_str()};
    auto created =
        create_runtime(static_cast<int>(app_argv.size()), app_argv.data(), parsed->embedded);
    if (!created) {
        std::fprintf(stderr, "%s\n", created.error().user_message().c_str());
        return 1;
    }
    if (!*created) {
        return 0;
    }
    auto runtime = std::move(*created);
    auto status_producers = make_status_producers(*runtime, parsed->channels);
    if (!status_producers) {
        return 1;
    }
    hw::can::CanTransmitter transmitter{driver, runtime->node(), parsed->channels,
                                        *status_producers};
    if (!subscribe_tx(*runtime, parsed->channels, transmitter)) {
        return 1;
    }
    if (auto started = transmitter.start(); !started) {
        std::fprintf(stderr, "cantx-hw: %s (fill VendorCanDriver)\n",
                     std::string(nexigen::core::to_string(started.error())).c_str());
        return 1;
    }
    const auto reason = runtime->run();
    transmitter.stop();
    const auto status = runtime->shutdown();
    return reason && status ? app::exit_code(*reason) : 1;
}

} // namespace nexigen::tools::can
