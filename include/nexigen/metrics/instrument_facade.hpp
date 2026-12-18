// nexigen::metrics — the shared instrument skeleton (detail).
//
// Every instrument repeats the same registry-owned-shape contract: four
// compile-time policy constants, deleted copy/move, a MeterPasskey-gated
// constructor, and a registry-identity back-pointer. `InstrumentFacade` owns
// that boilerplate in one place, so a new instrument inherits it instead of
// re-hand-rolling it, and the concepts read the same policy constants from
// every instrument.
#pragma once

#include <nexigen/metrics/metric_identity.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics {

/// @brief Construction guard proving that only a `Meter` creates instruments.
///
/// Forward-declared here so the facade constructor can take it by reference;
/// the complete definition lives in `meter.hpp`.
class MeterPasskey;

namespace detail {

/// @brief CRTP base carrying the registry-owned instrument skeleton.
///
/// Owns the four `static constexpr` policy values (`kind`, `concurrency`,
/// `access`, `reset`), the deleted copy/move operations, the `MeterPasskey`
/// constructor, and the registry-identity back-pointer. The derived instrument
/// supplies only its storage, its recording surface, and its kind-specific
/// `read()`/`snapshot()`/`to_string()`/`to_json()`/`harvest_thunk()`.
///
/// @tparam Derived The instrument type (CRTP), for the injected-class-name.
/// @tparam Kind The `MetricKind` tag reported in every snapshot.
/// @tparam Concurrency The concurrency policy this instantiation was built with.
/// @tparam Access The access policy controlling whether the read side exists.
/// @tparam Reset The reset policy controlling cumulative versus windowed reporting.
/// @note Spec `metrics/metric-concepts`, requirement "Metric concept core surface".
template <class Derived, MetricKind Kind, ConcurrencyPolicy Concurrency, AccessPolicy Access,
          ResetPolicy Reset>
class InstrumentFacade {
public:
    /// @brief Metric kind discriminant reported in every snapshot.
    static constexpr MetricKind kind = Kind;
    /// @brief Concurrency policy this instantiation was built with.
    static constexpr ConcurrencyPolicy concurrency = Concurrency;
    /// @brief Access policy controlling whether the read side is exposed.
    static constexpr AccessPolicy access = Access;
    /// @brief Reset policy controlling cumulative versus windowed reporting.
    static constexpr ResetPolicy reset = Reset;

    /// @brief Copy construction is deleted: instruments are registry-owned.
    InstrumentFacade(const InstrumentFacade&) = delete;
    /// @brief Copy assignment is deleted: instruments are registry-owned.
    InstrumentFacade& operator=(const InstrumentFacade&) = delete;
    /// @brief Move construction is deleted: instrument addresses are stable.
    InstrumentFacade(InstrumentFacade&&) = delete;
    /// @brief Move assignment is deleted: instrument addresses are stable.
    InstrumentFacade& operator=(InstrumentFacade&&) = delete;

protected:
    /// @brief Create an empty instrument; the passkey proves `Meter` origin.
    ///
    /// The argument is intentionally unnamed: it only has to exist, and it can
    /// only be produced by `Meter`, so no other code path can construct an
    /// instrument.
    explicit InstrumentFacade(const MeterPasskey&) noexcept {}

    /// @brief Identity of the owning registry slot, set by the `Meter` at creation.
    const MetricIdentity* identity_{nullptr};
};

} // namespace detail
} // namespace nexigen::metrics
