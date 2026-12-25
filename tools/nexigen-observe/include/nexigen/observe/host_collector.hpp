// nexigen::observe — read-only L1 host/hardware collector over procfs/sysfs.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <nexigen/observe/host_collector_options.hpp>
#include <nexigen/observe/host_snapshot.hpp>
#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::observe {

/// @brief Bounded read-only host collector; no writes or privilege elevation.
class HostCollector {
public:
    explicit HostCollector(HostCollectorOptions options = {});
    ~HostCollector();
    HostCollector(const HostCollector&) = delete;
    HostCollector& operator=(const HostCollector&) = delete;
    HostCollector(HostCollector&&) noexcept;
    HostCollector& operator=(HostCollector&&) noexcept;

    /// @brief Collect one host snapshot (cached slow sources inside the collector).
    [[nodiscard]] HostSnapshot collect(std::uint64_t now_mono_ns = 0U);
    /// @brief Current options (fixtures/tests).
    [[nodiscard]] const HostCollectorOptions& options() const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::observe
