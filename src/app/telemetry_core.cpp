// Explicit instantiations of the COM-free built-in TelemetryCore policies.
// The definitions-support header holds the templates; the library compiles
// one instantiation per built-in policy so consumers link without instantiating.
#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/detail/telemetry_core_impl.hpp>

#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>

namespace nexigen::app {

template class TelemetryCore<policies::ConsolePolicy, 256, 8>;
template class TelemetryCore<policies::FilePolicy, 256, 8>;
template class TelemetryCore<policies::NullPolicy, 256, 8>;

template core::Result<std::unique_ptr<TelemetryCore<policies::ConsolePolicy, 256, 8>>>
make_telemetry_core<policies::ConsolePolicy, 256, 8>() noexcept;
template core::Result<std::unique_ptr<TelemetryCore<policies::FilePolicy, 256, 8>>>
make_telemetry_core<policies::FilePolicy, 256, 8>() noexcept;
template core::Result<std::unique_ptr<TelemetryCore<policies::NullPolicy, 256, 8>>>
make_telemetry_core<policies::NullPolicy, 256, 8>() noexcept;

} // namespace nexigen::app
