// nexigen::exec — machine capacity model (change resource-admission-control).
#include <nexigen/exec/machine_capacity.hpp>

#include <cstdint>
#include <format>

#include <unistd.h>

#include <nexigen/exec/detail/cpu_validation.hpp>

namespace nexigen::exec {

MachineCapacity MachineCapacity::host() noexcept {
    MachineCapacity capacity{};
    const long cpus = detail::online_cpu_count();
    capacity.cpu_count = cpus > 0 ? static_cast<std::uint32_t>(cpus) : 0U;

    const long pages = ::sysconf(_SC_PHYS_PAGES);
    const long page_size = ::sysconf(_SC_PAGESIZE);
    if (pages > 0 && page_size > 0) {
        const auto page_count = static_cast<std::uint64_t>(pages);
        const auto bytes_per_page = static_cast<std::uint64_t>(page_size);
        if (page_count <= UINT64_MAX / bytes_per_page) {
            capacity.memory_bytes = page_count * bytes_per_page;
        }
    }
    return capacity;
}

std::string MachineCapacity::to_string() const {
    return std::format("MachineCapacity(cpu_count={}, memory_bytes={})", cpu_count, memory_bytes);
}

} // namespace nexigen::exec
