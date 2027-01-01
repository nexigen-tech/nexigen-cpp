// nexigen::tools::probe — local IPC service entry glue.
#include "probe_service_impl.hpp"

namespace nexigen::tools::probe {

// ---------------- ProbeService public API ----------------------------------

ProbeService::ProbeService() : impl_(std::make_unique<Impl>()) {}
ProbeService::~ProbeService() {
    stop_and_join();
}

} // namespace nexigen::tools::probe
