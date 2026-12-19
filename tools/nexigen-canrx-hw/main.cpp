// Hardware receiver skeleton: vendor driver stream -> iceoryx2.
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/hw/can/com/vendor_can_driver.hpp>

#include "detail/can_hw_tool.hpp"

namespace app = nexigen::app;
namespace can = nexigen::hw::can;
namespace tools_can = nexigen::tools::can;

using Runtime = app::Application<app::policies::ConsolePolicy>;

int main(int argc, char** argv) {
    return tools_can::run_rx_hw<Runtime>(
        argc, argv,
        [](int count, const char* const* args, bool embedded) {
            return Runtime::create(count, args, "nexigen-canrx-hw",
                                   embedded ? app::TimeBaseMode::Embedded
                                            : app::TimeBaseMode::External);
        },
        can::VendorCanDriver{});
}
