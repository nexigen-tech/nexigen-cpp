// nexigen::runtime — compiled affinity definitions (change split-core-runtime,
// design D3). The header declares the two operations; consumer translation
// units no longer parse the `cpu_set_t` conversion or the pthread calls.
#include <nexigen/runtime/thread_management.hpp>

#include <cstddef>
#include <cstdint>

#if !defined(_GNU_SOURCE) && defined(__linux__)
#error "nexigen::runtime::affinity requires _GNU_SOURCE (pthread_*affinity_np are glibc extensions)"
#endif

#include <pthread.h>
#include <sched.h>

#include <nexigen/runtime/thread_management.hpp>

namespace nexigen::runtime::affinity {

namespace {

/// @brief Number of cores representable by the legacy uint64 mask (64).
constexpr std::size_t mask_bits = 8U * sizeof(std::uint64_t);

/// @brief Convert a native CPU set into the 64-bit legacy mask.
///
/// @param set Native `cpu_set_t` to read.
/// @return Mask with bit `i` set when CPU `i` belongs to `set`; CPUs above 63
///         are outside the uint64 domain and silently dropped.
std::uint64_t cpuset_to_mask(const cpu_set_t& set) noexcept {
    std::uint64_t mask = 0ULL;
    for (std::size_t bit = 0; bit < mask_bits; ++bit) {
        if (CPU_ISSET(bit, &set)) {
            mask |= (1ULL << bit);
        }
    }
    return mask;
}

} // namespace

core::Status pin_self(std::uint64_t core_mask) noexcept {
    if (core_mask == 0ULL) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    cpu_set_t set{};
    thread_management_detail::fill_native_cpu_set(CpuSet::from_core_mask(core_mask), set);
    if (::pthread_setaffinity_np(::pthread_self(), sizeof(set), &set) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

core::Status self_affinity(std::uint64_t& core_mask_out) noexcept {
    cpu_set_t set{};
    if (::pthread_getaffinity_np(::pthread_self(), sizeof(set), &set) != 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    core_mask_out = cpuset_to_mask(set);
    return {};
}

} // namespace nexigen::runtime::affinity
