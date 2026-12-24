// nexigen::metrics — meter handles and the instrument factory (design D5/D6;
// spec metrics/metric-provider "Factory hierarchy and passkey construction").
//
// A Meter is the ONLY way to create instruments, and a Meter itself is only
// obtainable from MetricProvider::get_meter(name, version). Instrument
// constructors are private and take a MeterPasskey — a tag only a Meter can
// create — so user code cannot build a Counter, Gauge, DescriptiveStatistics,
// ExplicitBucketHistogram or ExponentialHistogram directly (pinned by
// static_assert(!std::is_constructible_v<...>) in the test TU).
//
// Creation returns core::Result<T*> — a raw pointer into the provider's
// pre-allocated registry. The pointer stays valid until the provider is
// destroyed.
//
// This header is a declaration surface: the concrete instrument headers and
// the Meter::create_* template bodies live in the installed definitions-support
// header `nexigen/metrics/detail/meter_impl.hpp` (not public API). A
// translation unit that creates instruments includes that support header;
// declaration-only consumers keep using this lightweight header.
#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>

#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/metric_identity.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/reset_policy.hpp>

namespace nexigen::metrics {

class MetricProvider;
struct MetricRecord;

namespace detail {

/// @brief Narrow provider hook used by the `Meter` creation templates.
///
/// Carries only the per-creation arguments across the declaration/support seam;
/// the provider implementation locks the registry, reserves the slot, invokes
/// the placement-construction callback and releases the lock in
/// `src/metrics/provider.cpp`. Defined in the compiled unit, never inline.
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
struct ProviderInstrumentRequest {
    const MetricIdentity* meter_identity{nullptr}; ///< Owning meter identity.
    MetricKind kind{MetricKind::Counter};          ///< Instrument kind selecting the pool.
    std::size_t object_size{0};                    ///< Concrete instrument object size.
    std::string_view name{};                       ///< Metric name; must be valid.
    std::string_view unit{};                       ///< Optional unit string.
    contracts::MetricLabels labels{};              ///< Canonical bounded label set.
    ConcurrencyPolicy concurrency{ConcurrencyPolicy::SingleThreaded}; ///< Slot policy.
    AccessPolicy access{AccessPolicy::Readable};                      ///< Slot policy.
    ResetPolicy reset{ResetPolicy::Cumulative};                       ///< Slot policy.
    void (*harvest)(void*, MetricRecord&) noexcept {nullptr};         ///< Harvest hook.
    void (*destroy)(void*) noexcept {nullptr};                        ///< Destroy hook.
    std::uint64_t (*generation)(void*) noexcept {nullptr};            ///< Change-counter hook.
    void* (*construct)(void*, MetricIdentity*, void*) noexcept {
        nullptr}; ///< Placement-construction callback wiring the identity pointer.
    void* construct_context{nullptr}; ///< Opaque construction callback context.
};

/// @brief Install one instrument slot under the provider's registry lock.
///
/// @param provider Owning provider; must still be constructed.
/// @param request Creation request and callbacks.
/// @return The constructed instrument pointer, or `InvalidArgument` /
///         `BufferFull` / `NotInitialized`.
[[nodiscard]] core::Result<void*>
create_provider_instrument(MetricProvider& provider,
                           const ProviderInstrumentRequest& request) noexcept;

} // namespace detail

/// @brief Concrete instrument templates, defined in their per-entity headers.
///
/// Forward-declared here without default template arguments; the definitions
/// carry the defaults. The Meter creation declarations bind their policy and
/// value template parameters explicitly.
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset> class Counter;
/// @brief Forward declaration of the gauge instrument template.
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class Gauge;
/// @brief Forward declaration of the state-gauge instrument template.
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset> class StateGauge;
/// @brief Forward declaration of the descriptive-statistics instrument template.
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class DescriptiveStatistics;
/// @brief Forward declaration of the explicit-bucket histogram template.
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class ExplicitBucketHistogram;
/// @brief Forward declaration of the exponential histogram template.
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
class ExponentialHistogram;
/// @brief Forward declaration of the observable-counter template.
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access>
class ObservableCounter;

/// @brief Construction guard: only a `Meter` may create instruments.
///
/// Its only constructor is private and `Meter` is its friend, so passing one by
/// reference to an instrument constructor proves factory authority. It carries
/// no state and adds no runtime cost.
///
/// @note Spec `metrics/metric-provider`, requirement "Factory hierarchy and
///       passkey construction".
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
class MeterPasskey {
    /// @brief Private default constructor: only `Meter` is a friend.
    MeterPasskey() = default;
    friend class Meter;

public:
    /// @brief Cold-path diagnostic string (project mandate 9).
    ///
    /// @return The literal `"MeterPasskey"`; the tag carries no state.
    [[nodiscard]] std::string to_string() const { return "MeterPasskey"; }
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @return The literal `"MeterPasskey"`.
[[nodiscard]] inline std::string to_string(const MeterPasskey&) {
    return "MeterPasskey";
}

/// @brief A named factory for instruments, owned by a `MetricProvider`.
///
/// A meter is the only object that can construct instruments: it passes a
/// `MeterPasskey` to the private instrument constructors and reserves the
/// registry slot on the caller's behalf. Obtain one from
/// `MetricProvider::get_meter(name, version)`; meters are non-copyable and
/// non-movable and must not outlive their provider.
///
/// Creation is cold-path and returns `core::Result<T*>`, never throwing. The
/// pointed-to instrument stays at a fixed registry address until the provider is
/// destroyed. Recording on the returned instrument is the only hot path.
///
/// @note The `create_*` template bodies require the installed support header
///       `nexigen/metrics/detail/meter_impl.hpp`.
/// @note Spec `metrics/metric-provider`, requirement "Factory hierarchy and
///       passkey construction".
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
/// @warning Meters are provider-owned handles: using one after its provider is
///          destroyed is a lifetime violation.
class Meter {
public:
    /// @brief Deleted: meters are provider-owned handles, not values.
    Meter(const Meter&) = delete;
    /// @brief Deleted: meters are provider-owned handles, not values.
    Meter& operator=(const Meter&) = delete;
    /// @brief Deleted: meters live at a fixed provider address.
    Meter(Meter&&) = delete;
    /// @brief Deleted: meters live at a fixed provider address.
    Meter& operator=(Meter&&) = delete;

    /// @brief Identity reported by every record harvested from this meter.
    ///
    /// @return The meter name/version pair copied at creation, valid for the
    ///         meter's lifetime.
    [[nodiscard]] const MetricIdentity& identity() const noexcept { return identity_; }

    /// @brief Create a counter registered under this meter.
    ///
    /// Reserves a registry slot, placement-constructs the counter with the
    /// requested policies and wires its identity. Cold path.
    ///
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned counter on success. The error arm
    ///         is `core::ErrorCode::InvalidArgument` for an empty, over-long,
    ///         invalid-label or duplicate identity, and `core::ErrorCode::BufferFull`
    ///         when the counter pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    /// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
    ///       metric registry".
    /// @note Spec `metrics/metric-labels`, requirement "Labels in metric
    ///       identity".
    template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<Counter<Concurrency, Access, Reset>*>
    create_counter(std::string_view name, std::string_view unit = {},
                   contracts::MetricLabels labels = {});

    /// @brief Create a gauge registered under this meter.
    ///
    /// Reserves a registry slot, placement-constructs the gauge with the
    /// requested value type and policies and wires its identity. Cold path.
    ///
    /// @tparam ValueType Numeric, trivially copyable value type stored by the
    ///         gauge; defaults to `std::int64_t`.
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned gauge on success. The error arm is
    ///         `core::ErrorCode::InvalidArgument` for an invalid label set or
    ///         duplicate identity, and `core::ErrorCode::BufferFull` when the
    ///         gauge pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    template <typename ValueType = std::int64_t,
              ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<Gauge<ValueType, Concurrency, Access, Reset>*>
    create_gauge(std::string_view name, std::string_view unit = {},
                 contracts::MetricLabels labels = {});

    /// @brief Create a string-valued state gauge registered under this meter.
    ///
    /// A state gauge reports the current named state rather than a numeric
    /// value. Reserves a registry slot and wires the identity. Cold path.
    ///
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned state gauge on success. The error
    ///         arm is `core::ErrorCode::InvalidArgument` for an invalid label
    ///         set or duplicate identity, and `core::ErrorCode::BufferFull` when
    ///         the state pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<StateGauge<Concurrency, Access, Reset>*>
    create_state(std::string_view name, std::string_view unit = {},
                 contracts::MetricLabels labels = {});

    /// @brief Create a descriptive-statistics instrument under this meter.
    ///
    /// Reserves a registry slot, placement-constructs the instrument with the
    /// requested policies and wires its identity. Cold path.
    ///
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned instrument on success. The error
    ///         arm is `core::ErrorCode::InvalidArgument` for an invalid label
    ///         set or duplicate identity, and `core::ErrorCode::BufferFull` when
    ///         the statistics pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<DescriptiveStatistics<Concurrency, Access, Reset>*>
    create_statistics(std::string_view name, std::string_view unit = {},
                      contracts::MetricLabels labels = {});

    /// @brief Create an explicit-bucket histogram registered under this meter.
    ///
    /// Validates the bounds before touching the registry, then reserves a slot,
    /// constructs the instrument and installs a copy of the bounds. Cold path.
    ///
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param bounds Finite, strictly increasing upper bounds; at least one and
    ///        at most `detail::max_explicit_bounds`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned histogram on success. The error arm
    ///         is `core::ErrorCode::InvalidArgument` for empty, non-finite,
    ///         unsorted or too many bounds, an invalid label set or duplicate
    ///         identity, and `core::ErrorCode::BufferFull` when the histogram
    ///         pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    /// @note Spec `metrics/explicit-histogram`, requirement "Explicit bucket
    ///       configuration".
    template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<ExplicitBucketHistogram<Concurrency, Access, Reset>*>
    create_explicit_histogram(std::string_view name, std::span<const double> bounds,
                              std::string_view unit = {}, contracts::MetricLabels labels = {});

    /// @brief Create an exponential histogram registered under this meter.
    ///
    /// Validates the scale before touching the registry, then reserves a slot and
    /// constructs the instrument with that finest resolution. Cold path.
    ///
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @tparam Reset `Cumulative` or `ResetOnRead`; defaults to `Cumulative`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param scale Configured scale in `[0, 20]`; larger values are finer.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned histogram on success. The error arm
    ///         is `core::ErrorCode::InvalidArgument` for an out-of-range scale,
    ///         an invalid label set or duplicate identity, and
    ///         `core::ErrorCode::BufferFull` when the histogram pool is
    ///         exhausted.
    /// @note Spec `metrics/exponential-histogram`, requirement "Exponential scale
    ///       configuration".
    /// @note Spec `metrics/metric-provider`, requirement "Meter instrument
    ///       creation".
    template <ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable,
              ResetPolicy Reset = ResetPolicy::Cumulative>
    [[nodiscard]] core::Result<ExponentialHistogram<Concurrency, Access, Reset>*>
    create_exponential_histogram(std::string_view name, std::int32_t scale,
                                 std::string_view unit = {}, contracts::MetricLabels labels = {});

    /// @brief Create an absolute-observation counter under this meter.
    ///
    /// Reserves a registry slot and constructs an `ObservableCounter` with
    /// cumulative reset semantics. Cold path.
    ///
    /// @tparam ValueType `std::uint64_t` or `double`; defaults to `std::uint64_t`.
    /// @tparam Concurrency Recording policy; defaults to `SingleThreaded`.
    /// @tparam Access `Readable` or `WriteOnly`; defaults to `Readable`.
    /// @param name Metric name; must be non-empty and fit `max_name_length`.
    /// @param unit Optional unit string reported with every record.
    /// @param labels Canonical bounded labels (empty by default).
    /// @return Pointer to the registry-owned observable counter on success.
    ///         The error arm is `core::ErrorCode::InvalidArgument` for a bad
    ///         name/label set or duplicate identity, and
    ///         `core::ErrorCode::BufferFull` when the observable-counter pool is
    ///         exhausted.
    /// @note Spec `metrics/observable-counter`, requirement "ObservableCounter
    ///       absolute observation instrument".
    template <typename ValueType = std::uint64_t,
              ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
              AccessPolicy Access = AccessPolicy::Readable>
    [[nodiscard]] core::Result<ObservableCounter<ValueType, Concurrency, Access>*>
    create_observable_counter(std::string_view name, std::string_view unit = {},
                              contracts::MetricLabels labels = {});

    /// @brief Cold-path diagnostic string naming the meter and version.
    ///
    /// @return Implementation-defined text; the free `to_string` mirrors it.
    /// @note Project mandate 9: every public type renders `to_string()`.
    [[nodiscard]] std::string to_string() const {
        return "Meter(name=" + std::string(detail::view_name(identity_.meter_name)) +
               ", version=" + std::string(detail::view_name(identity_.meter_version)) + ")";
    }

private:
    friend class MetricProvider;

    /// @brief Shared factory prologue: reserve, construct, identify.
    ///
    /// Locks the provider's harvest mutex, resolves the meter identity, copies
    /// the metric name, reserves a registry slot, placement-constructs the
    /// instrument via `construct` (which also runs instrument-specific init such
    /// as `install_bounds`), and wires the instrument's identity pointer.
    ///
    /// @tparam Instrument Concrete instrument type being created.
    /// @tparam Construct Callable taking `void*` and returning `Instrument*`.
    /// @param kind Registry kind selecting the slot table and arena.
    /// @param name Metric name; must be non-empty and fit the name buffer.
    /// @param unit Optional unit string; an over-long unit is rejected.
    /// @param labels Canonical bounded label set stored in the identity.
    /// @param concurrency Recording policy recorded in the slot metadata.
    /// @param access Access policy recorded in the slot metadata.
    /// @param reset Reset policy recorded in the slot metadata.
    /// @param construct Placement-construction callable invoked on the slot.
    /// @return Pointer to the constructed instrument on success; the error arm
    ///         is `InvalidArgument` for bad names or `BufferFull` when the kind's
    ///         pool is exhausted.
    /// @warning The harvest mutex serializes publication with harvesting; this is
    ///          cold path only and never touched by instrument recording.
    template <class Instrument, class Construct>
    core::Result<Instrument*>
    create_instrument(MetricKind kind, std::string_view name, std::string_view unit,
                      contracts::MetricLabels labels, ConcurrencyPolicy concurrency,
                      AccessPolicy access, ResetPolicy reset, Construct&& construct);

    /// @brief Private constructor: only `MetricProvider` may create meters.
    Meter() = default;

    /// @brief Provider that owns this meter and its registry slot.
    MetricProvider* provider_{nullptr};
    /// @brief Name/version identity harvested with every record.
    MetricIdentity identity_{};
};

/// @brief Free `to_string` overload mirroring the member (project mandate 9).
///
/// @param meter Meter to render.
/// @return The same diagnostic text as `meter.to_string()`.
[[nodiscard]] inline std::string to_string(const Meter& meter) {
    return meter.to_string();
}

} // namespace nexigen::metrics

/// @brief `std::formatter` rendering the passkey tag as `"MeterPasskey"`.
///
/// @note Project mandate 11: `std::formatter` support for diagnostics.
/// @note Spec `metrics/metric-provider`, requirement "Factory hierarchy and
///       passkey construction".
template <>
struct std::formatter<nexigen::metrics::MeterPasskey> : std::formatter<std::string_view> {
    /// @brief Format the tag as its fixed diagnostic string.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param key Passkey tag to render; ignored because the tag is stateless.
    /// @param ctx Output context to append the text to.
    /// @return Iterator past the last character written.
    template <class Ctx>
    auto format([[maybe_unused]] const nexigen::metrics::MeterPasskey& key, Ctx& ctx) const {
        return std::formatter<std::string_view>::format(std::string_view("MeterPasskey"), ctx);
    }
};
