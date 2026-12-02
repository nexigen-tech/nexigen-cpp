// nexigen::metrics — one registry slot descriptor (detail).
#pragma once

#include <cstdint>

#include <nexigen/metrics/metric_identity.hpp>
#include <nexigen/metrics/metric_record.hpp>
#include <nexigen/metrics/policy_enums.hpp>

namespace nexigen::metrics::detail {

/// @brief One registry slot: identity, classification and harvest hooks.
///
/// `object` points into the kind's arena; `harvest` and `destroy` are the
/// type-erased operations the provider needs without RTTI. `occupied` marks a
/// live slot. Sized by `MetricProvider`'s arenas and by the configuration
/// validation's block-size helper.
struct SlotMeta {
    MetricIdentity identity{};                          ///< Identity (meter/metric name, version, unit).
    MetricKind kind{MetricKind::Counter};               ///< Instrument kind selecting arena and harvest semantics.
    ConcurrencyPolicy concurrency{ConcurrencyPolicy::SingleThreaded}; ///< Concurrency policy reported in the harvested record.
    AccessPolicy access{AccessPolicy::Readable};        ///< Access policy reported in the harvested record.
    ResetPolicy reset{ResetPolicy::Cumulative};         ///< Reset policy reported in the harvested record.
    void* object{nullptr};                              ///< Instrument object inside the kind's arena.
    void (*harvest)(void*, MetricRecord&) noexcept {nullptr}; ///< Type-erased harvest hook.
    void (*destroy)(void*) noexcept {nullptr};          ///< Type-erased destructor run at shutdown.
    bool occupied{false};                               ///< True while this slot names a live instrument.
};

} // namespace nexigen::metrics::detail
