// nexigen::metrics — absolute-observation ObservableCounter instrument
// (spec metrics/observable-counter).
//
// ObservableCounter stores the latest absolute observation from an external
// sampler/probe. Unlike Counter it does not accumulate deltas: observe(value)
// replaces the current value. Counter resets and invalid samples are carried
// by gap metadata on the bridge side, not converted into deltas here.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <type_traits>

#include <nexigen/metrics/access_policy.hpp>
#include <nexigen/metrics/concepts/metric_concept.hpp>
#include <nexigen/metrics/concurrency_policy.hpp>
#include <nexigen/metrics/instrument_facade.hpp>
#include <nexigen/metrics/instrument_helpers.hpp>
#include <nexigen/metrics/metric_kind.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/reset_policy.hpp>
#include <nexigen/metrics/sharded_scalar.hpp>

namespace nexigen::metrics {

/// @brief Absolute-observation counter, forward-declared for storage helpers.
///
/// @tparam ValueType `std::uint64_t` or `double`.
/// @tparam Concurrency `SingleThreaded` or `MultiThreaded`.
/// @tparam Access `Readable` or `WriteOnly`.
/// @note Spec `metrics/observable-counter`, requirement "ObservableCounter
///       absolute observation instrument".
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access>
class ObservableCounter;

/// @brief Construction guard proving that only a `Meter` creates instruments.
class MeterPasskey;

namespace detail {

/// @brief Single-threaded absolute observation cell (own cache line).
template <typename ValueType> struct alignas(64) ObservableCounterCell {
    ValueType value{};           ///< Latest absolute observation.
    std::uint64_t generation{0}; ///< Change counter, bumped on every `observe`.
};

/// @brief Observable-counter storage selected by concurrency policy.
///
/// @tparam ValueType `std::uint64_t` or `double`.
/// @tparam Concurrency Concurrency policy selecting the specialization.
template <typename ValueType, ConcurrencyPolicy Concurrency> class ObservableCounterStorage;

/// @brief Plain single-writer observable-counter storage.
///
/// @tparam ValueType Stored scalar type.
template <typename ValueType>
class ObservableCounterStorage<ValueType, ConcurrencyPolicy::SingleThreaded> {
public:
    /// @brief Store an absolute observation and advance the generation.
    ///
    /// @param value Latest absolute observed value.
    /// @warning Single-writer: call from the instrument's recording thread.
    void store(ValueType value) noexcept {
        cell_.value = value;
        ++cell_.generation;
    }

    /// @brief Read the latest absolute observation.
    ///
    /// @return Current stored value.
    [[nodiscard]] ValueType load() const noexcept { return cell_.value; }

    /// @brief Change counter: increments on every `store`.
    ///
    /// @return Current generation of the single cell.
    [[nodiscard]] std::uint64_t generation() const noexcept { return cell_.generation; }

private:
    ObservableCounterCell<ValueType> cell_{}; ///< Single plain cell, cache-line aligned.
};

/// @brief Multi-threaded observable-counter storage.
///
/// Uses the existing sharded scalar pattern for aggregation with cumulative
/// semantics; `store()` reassigns the aggregate to the latest absolute value.
///
/// @tparam ValueType Stored scalar type.
template <typename ValueType>
class ObservableCounterStorage<ValueType, ConcurrencyPolicy::MultiThreaded>
    : public detail::ShardedScalar<ValueType, MetricKind::ObservableCounter,
                                   ResetPolicy::Cumulative> {
public:
    /// @brief Reassign the aggregate to an absolute observed value.
    ///
    /// @param value Latest absolute observed value.
    void store(ValueType value) noexcept { this->assign_absolute(value); }

    /// @brief Read the aggregated absolute value without modifying it.
    ///
    /// @return Current aggregate value.
    [[nodiscard]] ValueType load() const noexcept { return this->observe(); }
};

} // namespace detail

/// @brief Monotonic-counter-like instrument carrying absolute observations.
///
/// Created only by `Meter::create_observable_counter<ValueType>()`. The
/// effective reset policy is `Cumulative`; an external sampler supplies the
/// current absolute value through `observe(value)` and the harvest reports the
/// latest observation with `MetricKind::ObservableCounter`. `uint64_t` values
/// map to `ScalarValue::counter`; `double` values map to
/// `ScalarValue::gauge_double` with `is_double = true`.
///
/// @tparam ValueType `std::uint64_t` or `double`.
/// @tparam Concurrency Concurrency policy; defaults to `SingleThreaded`.
/// @tparam Access Access policy; defaults to `Readable`.
/// @note Spec `metrics/observable-counter`, requirement "ObservableCounter
///       absolute observation instrument".
/// @note Spec `metrics/observable-counter`, requirement "ObservableCounter
///       conversion and diagnostics".
template <typename ValueType = std::uint64_t,
          ConcurrencyPolicy Concurrency = ConcurrencyPolicy::SingleThreaded,
          AccessPolicy Access = AccessPolicy::Readable>
class ObservableCounter
    : public detail::InstrumentFacade<ObservableCounter<ValueType, Concurrency, Access>,
                                      MetricKind::ObservableCounter, Concurrency, Access,
                                      ResetPolicy::Cumulative> {
    static_assert(std::is_same_v<ValueType, std::uint64_t> || std::is_same_v<ValueType, double>,
                  "observable counter values are std::uint64_t or double");
    static_assert(Concurrency == ConcurrencyPolicy::SingleThreaded ||
                      Concurrency == ConcurrencyPolicy::MultiThreaded,
                  "unknown concurrency policy");
    using Base = detail::InstrumentFacade<ObservableCounter<ValueType, Concurrency, Access>,
                                          MetricKind::ObservableCounter, Concurrency, Access,
                                          ResetPolicy::Cumulative>;

public:
    using Base::kind;
    using Base::concurrency;
    using Base::access;
    using Base::reset;

    /// @brief Record the latest absolute observation.
    ///
    /// Stores `value` without converting it to a delta and advances the
    /// change-detection generation. Non-finite/negative validation belongs to
    /// the bridge/gap path.
    ///
    /// @param value Absolute observed value.
    /// @note Spec `metrics/observable-counter`, scenario "Absolute observations
    ///       update the current value".
    void observe(ValueType value) noexcept { storage_.store(value); }

    /// @brief Read the current absolute observation.
    ///
    /// @return Latest observed value.
    /// @note Available only when `Access == AccessPolicy::Readable`.
    [[nodiscard]] ValueType read() const
        requires(Access == AccessPolicy::Readable)
    {
        return storage_.load();
    }

    /// @brief Build the full `MetricRecord` for this instrument.
    ///
    /// Carries `MetricKind::ObservableCounter`, identity/labels, cumulative
    /// reset policy, and the scalar representation matching `ValueType`.
    ///
    /// @return Record with classification filled in and the scalar payload set.
    /// @note Available only when `Access == AccessPolicy::Readable`.
    [[nodiscard]] MetricRecord snapshot() const
        requires(Access == AccessPolicy::Readable)
    {
        MetricRecord record = detail::make_record(kind, concurrency, access, reset, identity_);
        fill_scalar(record, storage_.load());
        return record;
    }

    /// @brief Change counter: increments on every `observe`.
    ///
    /// @return The storage's aggregate generation.
    [[nodiscard]] std::uint64_t generation() const noexcept { return storage_.generation(); }

    /// @brief Render the cold-path diagnostic string.
    ///
    /// @return Diagnostic text carrying kind, policies and current value.
    /// @note Project mandate 9; cold path only.
    [[nodiscard]] std::string to_string() const {
        std::string out = "ObservableCounter(kind=";
        detail::append_classification(out, kind, concurrency, access, reset);
        out += ", value=" + std::to_string(storage_.load());
        out += ")";
        return out;
    }

    /// @brief Serialize the instrument as write-only diagnostic JSON.
    ///
    /// There is intentionally no `from_json`: instruments are meter-owned.
    ///
    /// @param j Destination JSON value.
    /// @param counter Instrument being serialized.
    /// @note Project mandate 10; safe under `JSON_NOEXCEPTION=1`.
    friend void to_json(nlohmann::json& j, const ObservableCounter& counter) {
        detail::write_classification_json(j, ObservableCounter::kind,
                                          ObservableCounter::concurrency, ObservableCounter::access,
                                          ObservableCounter::reset);
        if constexpr (std::is_same_v<ValueType, double>) {
            detail::write_gauge_value_json(j, counter.storage_.load());
        } else {
            detail::write_counter_value_json(j, counter.storage_.load());
        }
    }

private:
    friend class Meter;
    friend class MetricProvider;

    /// @brief Create an empty observable counter; passkey proves `Meter` origin.
    explicit ObservableCounter(const MeterPasskey& passkey) noexcept
        : detail::InstrumentFacade<ObservableCounter<ValueType, Concurrency, Access>,
                                   MetricKind::ObservableCounter, Concurrency, Access,
                                   ResetPolicy::Cumulative>(passkey) {}

    /// @brief Map an absolute value into the record scalar representation.
    ///
    /// @param record Record whose active scalar payload is written.
    /// @param value Absolute observation to store.
    static void fill_scalar(MetricRecord& record, ValueType value) noexcept {
        if constexpr (std::is_same_v<ValueType, double>) {
            record.scalar.gauge_double = value;
            record.scalar.is_double = true;
        } else {
            record.scalar.counter = value;
            record.scalar.is_double = false;
        }
    }

    /// @brief Type-erased harvest hook for the provider's C function pointer.
    ///
    /// @param object Instrument addressed as `void*` by the registry slot.
    /// @param record Record whose scalar payload receives the current value.
    static void harvest_thunk(void* object, MetricRecord& record) noexcept {
        const auto& self = *static_cast<const ObservableCounter*>(object);
        fill_scalar(record, self.storage_.load());
    }

    /// @brief Type-erased generation accessor for change detection.
    /// @param object Instrument addressed as `void*`.
    /// @return Instrument generation counter.
    static std::uint64_t generation_thunk(void* object) noexcept {
        return static_cast<const ObservableCounter*>(object)->generation();
    }

    using Base::identity_;
    detail::ObservableCounterStorage<ValueType, Concurrency> storage_{};
};

static_assert(concepts::Metric<ObservableCounter<std::uint64_t, ConcurrencyPolicy::SingleThreaded,
                                                 AccessPolicy::Readable>>,
              "ObservableCounter must satisfy the Metric concept");
static_assert(concepts::ReadableMetric<ObservableCounter<double, ConcurrencyPolicy::SingleThreaded,
                                                         AccessPolicy::Readable>>,
              "a Readable observable counter must satisfy the ReadableMetric concept");
static_assert(!concepts::ReadableMetric<ObservableCounter<double, ConcurrencyPolicy::SingleThreaded,
                                                          AccessPolicy::WriteOnly>>,
              "a WriteOnly observable counter must NOT satisfy the ReadableMetric concept");

/// @brief Free `to_string` helper mirroring `ObservableCounter::to_string()`.
///
/// @tparam ValueType Stored scalar type.
/// @tparam Concurrency Concurrency policy.
/// @tparam Access Access policy.
/// @param counter Instrument to render.
/// @return Diagnostic text equal to `counter.to_string()`.
/// @note Project mandate 9; cold path only.
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access>
[[nodiscard]] std::string
to_string(const ObservableCounter<ValueType, Concurrency, Access>& counter) {
    return counter.to_string();
}

} // namespace nexigen::metrics

/// @brief `std::format` support for `ObservableCounter`.
///
/// @tparam ValueType Stored scalar type.
/// @tparam Concurrency Concurrency policy.
/// @tparam Access Access policy.
/// @note Project mandate 11; cold path only.
template <typename ValueType, nexigen::metrics::ConcurrencyPolicy Concurrency,
          nexigen::metrics::AccessPolicy Access>
struct std::formatter<nexigen::metrics::ObservableCounter<ValueType, Concurrency, Access>>
    : std::formatter<std::string_view> {
    /// @brief Format an observable counter through its diagnostic string.
    ///
    /// @tparam Ctx Format context type supplied by `std::format`.
    /// @param counter Instrument to render.
    /// @param ctx Output context receiving the text.
    /// @return Iterator past the last written character.
    template <class Ctx>
    auto format(const nexigen::metrics::ObservableCounter<ValueType, Concurrency, Access>& counter,
                Ctx& ctx) const {
        const std::string text = counter.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
