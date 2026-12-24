// nexigen::exec — COM-free control-host factory slot
// (change unify-exec-suite-control-path).
#include <nexigen/exec/control/control_host.hpp>

#include <atomic>
#include <cstdint>

namespace nexigen::exec {

namespace {

ControlHostFactory g_control_host_factory{nullptr};
std::atomic<std::uint64_t> g_suite_status_failures{0};

} // namespace

void set_control_host_factory(ControlHostFactory factory) noexcept {
    g_control_host_factory = factory;
}

ControlHostFactory control_host_factory() noexcept {
    return g_control_host_factory;
}

void record_suite_status_failure() noexcept {
    g_suite_status_failures.fetch_add(1U, std::memory_order_relaxed);
}

std::uint64_t take_suite_status_failures() noexcept {
    return g_suite_status_failures.exchange(0U, std::memory_order_acq_rel);
}

std::uint64_t suite_status_failures_total() noexcept {
    return g_suite_status_failures.load(std::memory_order_relaxed);
}

} // namespace nexigen::exec
