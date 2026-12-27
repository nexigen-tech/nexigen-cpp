// nexigen::metrics — one registry slot descriptor (detail).
#pragma once

#include <cstdint>
#include <limits>

#include <nexigen/metrics/metric_identity.hpp>
#include <nexigen/metrics/metric_record.hpp>
#include <nexigen/core/concurrency_policy.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics::detail {

/// @brief Sentinel for `SlotMeta::last_generation` before the first publish.
///
/// A freshly published instrument must be delivered once even when it has not
/// recorded anything; this value can never equal a real 64-bit generation, so
/// the first harvest always publishes the slot.
inline constexpr std::uint64_t unpublished_generation = std::numeric_limits<std::uint64_t>::max();

/// @brief One registry slot: identity, classification and harvest hooks.
///
/// `object` points into the kind's arena; `harvest` and `destroy` are the
/// type-erased operations the provider needs without RTTI. `occupied` marks a
/// live slot. Sized by `MetricProvider`'s arenas and by the configuration
/// validation's block-size helper.
struct SlotMeta {
    MetricIdentity identity{}; ///< Identity (meter/metric name, version, unit).
    MetricKind kind{
        MetricKind::Counter}; ///< Instrument kind selecting arena and harvest semantics.
    ConcurrencyPolicy concurrency{
        ConcurrencyPolicy::SingleThreaded}; ///< Concurrency policy reported in the harvested
                                            ///< record.
    AccessPolicy access{
        AccessPolicy::Readable};                ///< Access policy reported in the harvested record.
    ResetPolicy reset{ResetPolicy::Cumulative}; ///< Reset policy reported in the harvested record.
    void* object{nullptr};                      ///< Instrument object inside the kind's arena.
    void (*harvest)(void*, MetricRecord&) noexcept {nullptr}; ///< Type-erased harvest hook.
    void (*destroy)(void*) noexcept {nullptr}; ///< Type-erased destructor run at shutdown.
    /// @brief Type-erased change-counter accessor, used by change-detection.
    std::uint64_t (*generation)(void*) noexcept {nullptr};
    /// @brief Generation at the previous publish; `unpublished_generation`
    ///        until the first publish (mutated under the registry mutex only).
    std::uint64_t last_generation{unpublished_generation};
    bool occupied{false}; ///< True while this slot names a live instrument.
};

} // namespace nexigen::metrics::detail
