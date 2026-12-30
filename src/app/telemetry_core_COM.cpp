// Explicit instantiation of the COM-gated canonical COM telemetry policy.
#include <nexigen/app/detail/com_policy_impl.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>

#include <nexigen/app/policies/com_policy.hpp>

namespace nexigen::app {

using CanonicalComPolicy = policies::ComPolicy<>;

template class TelemetryCore<CanonicalComPolicy, 256, 8>;
template core::Result<std::unique_ptr<TelemetryCore<CanonicalComPolicy, 256, 8>>>
make_telemetry_core<CanonicalComPolicy, 256, 8>() noexcept;

} // namespace nexigen::app
