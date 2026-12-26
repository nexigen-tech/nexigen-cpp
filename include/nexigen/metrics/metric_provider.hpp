// nexigen::metrics — the metric provider: registry, factory root and
// background harvester (design D6/D14; spec metrics/metric-provider).
//
// MetricProvider owns every instrument. It pre-allocates ONE aligned block at
// construction (arenas, slot tables and the harvest buffer), so creating
// meters and instruments, recording, harvesting and shutting down never touch
// the heap. Registry traversal walks contiguous slot tables. The runtime state
// lives behind an opaque `detail::MetricProviderImpl` owned by this declaration
// surface; non-template bodies and the destructor compile in
// `src/metrics/provider.cpp`.
//
// The provider binds a MetricSink (type-erased through plain function
// pointers — no virtual dispatch, no RTTI) and runs a std::jthread harvester
// that delivers a batch every collect_interval. The harvester applies its
// copied worker ThreadSpec before the first batch, so collection and sink I/O
// never preempt the real-time threads.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include <nexigen/core/concepts/diagnostic_logger_concept.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/core/sink_binding.hpp>
#include <nexigen/metrics/concepts/metric_sink_concept.hpp>
#include <nexigen/metrics/meter.hpp>

namespace nexigen::runtime {
class ThreadApplyReport;
} // namespace nexigen::runtime

namespace nexigen::metrics::detail {
// Provider runtime state, owned by the compiled unit. The public header only
// stores a pointer to it, so its definition and registry layout stay private.
class MetricProviderImpl;
} // namespace nexigen::metrics::detail

namespace nexigen::metrics {

struct MetricBatchSnapshot;
struct MetricProviderConfig;
struct MetricRecord;
class ValidatedMetricProviderConfig;

/// @brief The registry root, factory root and background harvester.
///
/// A provider owns every meter and instrument. Construction pre-allocates one
/// aligned block holding the per-kind object arenas, slot tables, meter storage
/// and the harvest record buffer, so meter/instrument creation, recording and
/// harvesting never touch the heap and registry traversal stays contiguous.
/// The runtime state is opaque behind `detail::MetricProviderImpl`.
///
/// A bound `MetricSink` is type-erased through plain function pointers (no
/// virtual dispatch, no RTTI). Unless the collection interval is zero, a
/// background `std::jthread` applies its copied worker `ThreadSpec` and then
/// delivers a `MetricBatchSnapshot` every `collect_interval`; the affinity step
/// happens before the first batch so collection and sink I/O never preempt the
/// real-time threads.
///
/// Creation and control-plane calls are cold path; instrument recording is the
/// only hot path and never takes the provider's mutexes.
///
/// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
///       metric registry".
/// @note Spec `metrics/metric-provider`, requirement "Background harvesting and
///       collection period".
/// @warning Instruments and meters are provider-owned handles and MUST NOT
///          outlive the provider.
class MetricProvider {
public:
    /// @brief Harvester stack size: foreign sinks may cross into iceoryx2 FFI.
    ///
    /// The small 256 KiB background default is enough for the pure C++ loop but
    /// not for a sink whose `start`/`on_event` enters the Rust runtime, so the
    /// provider reserves 1 MiB per harvester thread.
    static constexpr std::size_t worker_stack_size = std::size_t{1U} * 1024U * 1024U;

    /// @brief Bind a sink and start the provider from a validated config.
    ///
    /// Like the raw overload below, wraps the sink in a `SinkBinding` and
    /// delegates to the private validated constructor; config invariants are
    /// not re-run because only `make_validated_metric_provider_config()` can
    /// create the value.
    ///
    /// @tparam Sink Concrete sink type satisfying the `MetricSink` concept.
    /// @param config Immutable validated provider configuration.
    /// @param sink Sink receiving batches; it MUST outlive the provider.
    template <concepts::MetricSink Sink>
    MetricProvider(const ValidatedMetricProviderConfig& config, Sink& sink)
        : MetricProvider(
              config,
              core::SinkBinding<MetricBatchSnapshot>{
                  static_cast<void*>(&sink),
                  [](void* self, const MetricBatchSnapshot& batch) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->on_event(batch);
                  },
                  [](void* self) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->flush();
                  }},
              {}) {}

    /// @brief Bind a validated config, sink and diagnostics consumer.
    ///
    /// @tparam Sink Concrete sink type satisfying the `MetricSink` concept.
    /// @param config Immutable validated provider configuration.
    /// @param sink Sink receiving batches; it MUST outlive the provider.
    /// @param diagnostics Borrowed diagnostics consumer; empty disables events.
    template <concepts::MetricSink Sink>
    MetricProvider(const ValidatedMetricProviderConfig& config, Sink& sink,
                   core::DiagnosticBinding diagnostics)
        : MetricProvider(
              config,
              core::SinkBinding<MetricBatchSnapshot>{
                  static_cast<void*>(&sink),
                  [](void* self, const MetricBatchSnapshot& batch) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->on_event(batch);
                  },
                  [](void* self) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->flush();
                  }},
              diagnostics) {}

    /// @brief Bind a sink and start the provider.
    ///
    /// Wraps the typed sink in a `SinkBinding` of plain function pointers and
    /// delegates to the private constructor, which allocates the registry and
    /// starts the harvester when the configured interval is non-zero.
    ///
    /// @tparam Sink Concrete sink type satisfying the `MetricSink` concept; its
    ///         `on_event` and `flush` must be callable without throwing.
    /// @param config Provider configuration (capacities, interval, background pool).
    /// @param sink Sink receiving batches; it MUST outlive the provider.
    /// @note Spec `metrics/metric-provider`, requirement "Background harvesting
    ///       and collection period".
    /// @warning The sink reference is stored type-erased: destroying it before
    ///          the provider leaves a dangling callback target.
    template <concepts::MetricSink Sink>
    MetricProvider(const MetricProviderConfig& config, Sink& sink)
        : MetricProvider(
              config,
              core::SinkBinding<MetricBatchSnapshot>{
                  static_cast<void*>(&sink),
                  [](void* self, const MetricBatchSnapshot& batch) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->on_event(batch);
                  },
                  [](void* self) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->flush();
                  }},
              {}) {}

    /// @brief Bind a sink and a diagnostics consumer, then start the provider.
    ///
    /// The diagnostics binding is stored before the harvester starts, so the
    /// worker never observes a partially written binding.
    ///
    /// @tparam Sink Concrete sink type satisfying the `MetricSink` concept.
    /// @param config Provider configuration.
    /// @param sink Sink receiving batches; it MUST outlive the provider.
    /// @param diagnostics Borrowed diagnostics consumer; empty disables events.
    /// @note Spec `metrics/metric-provider`, requirement "Provider diagnostics
    ///       binding".
    template <concepts::MetricSink Sink>
    MetricProvider(const MetricProviderConfig& config, Sink& sink,
                   core::DiagnosticBinding diagnostics)
        : MetricProvider(
              config,
              core::SinkBinding<MetricBatchSnapshot>{
                  static_cast<void*>(&sink),
                  [](void* self, const MetricBatchSnapshot& batch) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->on_event(batch);
                  },
                  [](void* self) noexcept -> core::Status {
                      return static_cast<Sink*>(self)->flush();
                  }},
              diagnostics) {}

    /// @brief Deleted: the provider is the unique registry owner.
    MetricProvider(const MetricProvider&) = delete;
    /// @brief Deleted: the provider is the unique registry owner.
    MetricProvider& operator=(const MetricProvider&) = delete;
    /// @brief Deleted: registry storage is referenced by raw handles.
    MetricProvider(MetricProvider&&) = delete;
    /// @brief Deleted: registry storage is referenced by raw handles.
    MetricProvider& operator=(MetricProvider&&) = delete;

    /// @brief Stop the harvester, drain one final batch, flush and free storage.
    ///
    /// Stops and joins the background thread, delivers one final collection of
    /// pending values, flushes the bound sink, then releases the pre-allocated
    /// block without allocating or throwing.
    ///
    /// @note Spec `metrics/metric-provider`, requirement "Provider shutdown".
    ~MetricProvider();

    /// @brief Get or create the meter for a name/version pair.
    ///
    /// Repeating the same pair returns the same handle. A name already bound to
    /// a different version is rejected. Lookup, creation and publication happen
    /// under the harvest mutex, so this call is linearized with harvesting.
    ///
    /// @param name Meter name; must be non-empty and fit the name buffer.
    /// @param version Meter version; must be non-empty and fit the name buffer.
    /// @return Pointer to the provider-owned meter on success. The error arm is
    ///         `core::ErrorCode::InvalidArgument` for invalid or conflicting
    ///         names and `core::ErrorCode::BufferFull` when meter capacity is
    ///         exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Factory hierarchy and
    ///       passkey construction".
    /// @note Spec `metrics/metric-provider`, requirement "Meter publication is
    ///       serialized with harvesting".
    [[nodiscard]] core::Result<Meter*> get_meter(std::string_view name, std::string_view version);

    /// @brief Collect and deliver one batch synchronously on the calling thread.
    ///
    /// Snapshots every registered instrument into the harvest buffer and hands
    /// exactly one batch to the sink before returning. Works whether or not the
    /// background harvester is enabled.
    ///
    /// @return Success once the batch was delivered; otherwise the sink or
    ///         internal harvest failure. The provider stays usable afterwards.
    /// @note Spec `metrics/metric-provider`, requirement "Background harvesting
    ///       and collection period".
    /// @note Spec `metrics/metric-provider`, requirement "Provider control
    ///       plane".
    [[nodiscard]] core::Status collect_now() noexcept;

    /// @brief Look up an instrument's current record by metric name.
    ///
    /// Walks the occupied registry slots under the registry mutex and harvests
    /// the first slot whose metric name matches. Cold path only; the snapshot
    /// consumes a `ResetOnRead` window exactly like `read()` and never
    /// allocates.
    ///
    /// @param name Metric name to match.
    /// @return The matching instrument's current record, or `std::nullopt` when
    ///         no occupied instrument has that name.
    /// @note Spec `metrics/metric-provider`, requirement "Lookup instrument by
    ///       name".
    [[nodiscard]] std::optional<MetricRecord> find_metric(std::string_view name) noexcept;

    /// @brief Look up an instrument's current record by metric name and labels.
    ///
    /// Matches the exact `(metric name, canonical labels)` identity without
    /// allocating; the label set is compared on the provider's cold path under
    /// the registry mutex. A `ResetOnRead` window is consumed exactly like
    /// `find_metric(name)`.
    ///
    /// @param name Metric name to match.
    /// @param labels Exact canonical labels required for the match.
    /// @return The matching instrument's current record, or `std::nullopt` when
    ///         no occupied instrument has that name and label set.
    /// @note Spec `metrics/metric-provider`, requirement "Labelled metric
    ///       creation, uniqueness, and lookup".
    [[nodiscard]] std::optional<MetricRecord>
    find_metric(std::string_view name, const contracts::MetricLabels& labels) noexcept;

    /// @brief Flush the bound sink.
    ///
    /// @return Success, or the sink's I/O failure propagated unchanged.
    /// @note Spec `metrics/metric-provider`, requirement "Provider control
    ///       plane".
    [[nodiscard]] core::Status flush() noexcept;

    /// @brief Install or replace the diagnostics consumer.
    ///
    /// Reports the current state once: `Started` when the last collection is
    /// clean, otherwise `Degraded` with the retained error. The binding must not
    /// be replaced while the harvester is running; bind before construction (via
    /// the constructor overload) or after quiescence.
    ///
    /// @param binding Borrowed consumer; an empty binding disables reporting.
    /// @warning Rebinding while the harvester is running is rejected with
    ///          `Conflict`; the 16-byte binding is read by the worker.
    /// @return Success when the binding is installed in configuration mode;
    ///         `Conflict` while the harvester runs or after quiescence.
    /// @note Spec `metrics/metric-provider`, requirement "Provider diagnostics
    ///       binding".
    [[nodiscard]] core::Status bind_diagnostics(core::DiagnosticBinding binding) noexcept;

    /// @brief Install a typed diagnostics consumer.
    ///
    /// @tparam L Consumer satisfying `core::concepts::DiagnosticLogger`.
    /// @param logger Borrowed consumer; must outlive the provider.
    /// @return Success when the binding is installed in configuration mode;
    ///         `Conflict` while the harvester runs or after quiescence.
    /// @note Spec `metrics/metric-provider`, requirement "Provider diagnostics
    ///       binding".
    template <core::concepts::DiagnosticLogger L>
    [[nodiscard]] core::Status bind_diagnostics(L& logger) noexcept {
        return bind_diagnostics(core::DiagnosticBinding{
            &logger, [](void* self, const core::DiagnosticEvent& event) noexcept {
                static_cast<L*>(self)->diagnostic(event);
            }});
    }

    /// @brief Last background collection and sink-flush result.
    ///
    /// Read-only cold-path snapshot; never collects, flushes, or contacts the
    /// sink.
    ///
    /// @return Success when the last collection was clean, otherwise its error.
    /// @note Spec `metrics/metric-provider`, requirement "Provider diagnostics
    ///       binding".
    [[nodiscard]] core::Status harvest_status() const noexcept;

    /// @brief Stop the harvester, deliver one final batch, flush, and seal.
    ///
    /// Stops and joins the harvester, performs one final collection, flushes the
    /// bound sink, and marks the provider sealed while keeping the registry
    /// storage alive. After the call the provider is closed for control-plane
    /// and creation operations (`get_meter`, `collect_now`, `flush` report
    /// `NotInitialized`), already-issued instruments remain memory-safe, and the
    /// destructor performs no second drain or sink flush. Idempotent: a repeated
    /// call returns success without touching the sink.
    ///
    /// @return OK, or the first failure from the final collection or sink flush.
    ///         The provider is sealed even when a step fails.
    /// @warning Cold path only; blocks until the harvester has joined.
    /// @note Spec `metrics/metric-provider`, requirement "Explicit provider
    ///       quiescence".
    [[nodiscard]] core::Status quiesce() noexcept;

    /// @brief Result of the provider's startup steps (affinity pinning, ...).
    ///
    /// @return Success when startup attributes were applied or best-effort
    ///         failures were tolerated; otherwise the `Required` failure that
    ///         prevented the harvest loop.
    /// @note Spec `metrics/metric-provider`, requirement "CPU core affinity".
    [[nodiscard]] core::Status startup_status() const noexcept;

    /// @brief Immutable worker-attribute report, valid after startup publication.
    ///
    /// @return The harvest worker's applied name, affinity, scheduling policy and
    ///         per-attribute statuses.
    /// @note Spec `metrics/metric-provider`, requirement "CPU core affinity".
    [[nodiscard]] const nexigen::runtime::ThreadApplyReport& worker_thread_report() const noexcept;

    /// @brief Cold-path diagnostic string describing the provider.
    ///
    /// @return Implementation-defined text with capacities and harvester state;
    ///         follows project mandate 9.
    [[nodiscard]] std::string to_string() const;

private:
    /// @brief Single source of meters: only the provider may construct them.
    friend class Meter;

    /// @brief Owning constructor: allocate the registry and start the harvester.
    ///
    /// @param config Provider configuration copied into the instance.
    /// @param binding Type-erased sink callbacks; the sink itself must outlive
    ///        the provider.
    /// @param diagnostics Borrowed diagnostics consumer, stored before the
    ///        harvester starts.
    MetricProvider(const MetricProviderConfig& config,
                   core::SinkBinding<MetricBatchSnapshot> binding,
                   core::DiagnosticBinding diagnostics);

    /// @brief Owning constructor from a validated configuration.
    ///
    /// @param config Immutable validated provider configuration.
    /// @param binding Type-erased sink callbacks; the sink must outlive the provider.
    /// @param diagnostics Borrowed diagnostics consumer.
    MetricProvider(const ValidatedMetricProviderConfig& config,
                   core::SinkBinding<MetricBatchSnapshot> binding,
                   core::DiagnosticBinding diagnostics);

    /// @brief Grant the metrics creation hook access to the opaque state.
    friend core::Result<void*>
    detail::create_provider_instrument(MetricProvider&,
                                       const detail::ProviderInstrumentRequest&) noexcept;

    /// @brief Opaque runtime state owned by this provider (defined in provider.cpp).
    detail::MetricProviderImpl* impl_{nullptr};
};

} // namespace nexigen::metrics

// MetricProviderConfig formatter lives in metric_provider_config.hpp.
