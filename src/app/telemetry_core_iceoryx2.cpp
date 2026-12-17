// Explicit instantiation of the COM-gated canonical Iceoryx2 telemetry policy.
#include <nexigen/app/detail/iceoryx2_policy_impl.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>

#include <nexigen/app/policies/iceoryx2_policy.hpp>

namespace nexigen::app {

using CanonicalIceoryx2Policy = policies::Iceoryx2Policy<>;

template class TelemetryCore<CanonicalIceoryx2Policy, 256, 8>;
template core::Result<std::unique_ptr<TelemetryCore<CanonicalIceoryx2Policy, 256, 8>>>
make_telemetry_core<CanonicalIceoryx2Policy, 256, 8>() noexcept;

} // namespace nexigen::app
