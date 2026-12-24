/// @file
/// @brief Definitions-support header for `Meter` instrument creation.
///
/// Includes the concrete instrument headers and defines `Meter::create_instrument`
/// plus all six `Meter::create_*` template bodies declared in
/// `nexigen/metrics/meter.hpp`. A translation unit that creates instruments
/// through a `Meter` includes this installed support header; declaration-only
/// consumers keep using the lightweight public declarations.
///
/// @note COM-free and installed in both COM modes; not public API.
/// @note Spec `metrics/metric-provider`, requirement "Meter and provider
///       headers are declaration surfaces with installed definitions support".
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/metrics/counter.hpp>
#include <nexigen/metrics/descriptive_statistics.hpp>
#include <nexigen/metrics/explicit_histogram.hpp>
#include <nexigen/metrics/exponential_histogram.hpp>
#include <nexigen/metrics/gauge.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/observable_counter.hpp>
#include <nexigen/metrics/state_gauge.hpp>

namespace nexigen::metrics {

/// @brief Shared factory prologue: reserve a slot, construct, wire identity.
///
/// Definition of the declaration in `meter.hpp`; see it for the full contract.
/// Holds the provider's harvest mutex across construction and publication so the
/// background harvester observes either no slot or a fully constructed
/// instrument. The locked body and registry access are compiled in
/// `src/metrics/provider.cpp` behind the provider's narrow private hook.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <class Instrument, class Construct>
core::Result<Instrument*>
Meter::create_instrument(MetricKind kind, std::string_view name, std::string_view unit,
                         contracts::MetricLabels labels, ConcurrencyPolicy concurrency,
                         AccessPolicy access, ResetPolicy reset, Construct&& construct) {
    struct ConstructContext {
        Construct* construct{nullptr};
        Instrument* instrument{nullptr};
    };
    ConstructContext context{&construct, nullptr};
    auto wire = +[](void* object, MetricIdentity* identity_out, void* raw) noexcept -> void* {
        auto* ctx = static_cast<ConstructContext*>(raw);
        ctx->instrument = (*ctx->construct)(object);
        ctx->instrument->identity_ = identity_out;
        return ctx->instrument;
    };
    const detail::ProviderInstrumentRequest request{
        &identity_,
        kind,
        sizeof(Instrument),
        name,
        unit,
        labels,
        concurrency,
        access,
        reset,
        &Instrument::harvest_thunk,
        &detail::destroy_instrument<Instrument>,
        &Instrument::generation_thunk,
        wire,
        &context,
    };
    const core::Result<void*> created = detail::create_provider_instrument(*provider_, request);
    if (!created) {
        return std::unexpected(created.error());
    }
    return static_cast<Instrument*>(*created);
}

/// @brief Definition of `Meter::create_counter`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<Counter<Concurrency, Access, Reset>*>
Meter::create_counter(std::string_view name, std::string_view unit,
                      contracts::MetricLabels labels) {
    using Instrument = Counter<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::Counter, name, unit, labels, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_gauge`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<Gauge<ValueType, Concurrency, Access, Reset>*>
Meter::create_gauge(std::string_view name, std::string_view unit, contracts::MetricLabels labels) {
    using Instrument = Gauge<ValueType, Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::Gauge, name, unit, labels, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_state`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<StateGauge<Concurrency, Access, Reset>*>
Meter::create_state(std::string_view name, std::string_view unit, contracts::MetricLabels labels) {
    using Instrument = StateGauge<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::State, name, unit, labels, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_statistics`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<DescriptiveStatistics<Concurrency, Access, Reset>*>
Meter::create_statistics(std::string_view name, std::string_view unit,
                         contracts::MetricLabels labels) {
    using Instrument = DescriptiveStatistics<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::DescriptiveStatistics, name, unit, labels, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_explicit_histogram`; see `meter.hpp`.
///
/// Validates the bounds before reserving a registry slot, then installs a copy of
/// them on the new instrument.
///
/// @note Spec `metrics/explicit-histogram`, requirement "Explicit bucket
///       configuration".
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<ExplicitBucketHistogram<Concurrency, Access, Reset>*>
Meter::create_explicit_histogram(std::string_view name, std::span<const double> bounds,
                                 std::string_view unit, contracts::MetricLabels labels) {
    // Validate the bounds before touching the registry (no lock needed — the
    // span is caller-owned and read-only).
    if (bounds.empty() || bounds.size() > detail::max_explicit_bounds) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    for (std::size_t i = 0; i < bounds.size(); ++i) {
        if (!std::isfinite(bounds[i])) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (i > 0 && !(bounds[i] > bounds[i - 1])) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    using Instrument = ExplicitBucketHistogram<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::ExplicitHistogram, name, unit, labels, Concurrency, Access, Reset,
        [bounds](void* object) -> Instrument* {
            auto* instrument = new (object) Instrument(MeterPasskey{});
            instrument->install_bounds(bounds.data(), static_cast<std::uint32_t>(bounds.size()));
            return instrument;
        });
}

/// @brief Definition of `Meter::create_exponential_histogram`; see `meter.hpp`.
///
/// Rejects an out-of-range scale before reserving a registry slot, then
/// constructs the instrument at that finest resolution.
///
/// @note Spec `metrics/exponential-histogram`, requirement "Exponential scale
///       configuration".
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<ExponentialHistogram<Concurrency, Access, Reset>*>
Meter::create_exponential_histogram(std::string_view name, std::int32_t scale,
                                    std::string_view unit, contracts::MetricLabels labels) {
    if (scale < 0 || scale > detail::max_exponential_scale) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    using Instrument = ExponentialHistogram<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(MetricKind::ExponentialHistogram, name, unit, labels,
                                         Concurrency, Access, Reset,
                                         [scale](void* object) -> Instrument* {
                                             return new (object) Instrument(MeterPasskey{}, scale);
                                         });
}

/// @brief Definition of `Meter::create_observable_counter`; see `meter.hpp`.
///
/// @note Spec `metrics/observable-counter`, requirement "ObservableCounter
///       absolute observation instrument".
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access>
core::Result<ObservableCounter<ValueType, Concurrency, Access>*>
Meter::create_observable_counter(std::string_view name, std::string_view unit,
                                 contracts::MetricLabels labels) {
    using Instrument = ObservableCounter<ValueType, Concurrency, Access>;
    return create_instrument<Instrument>(
        MetricKind::ObservableCounter, name, unit, labels, Concurrency, Access,
        ResetPolicy::Cumulative,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

} // namespace nexigen::metrics
