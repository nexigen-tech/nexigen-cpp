// nexigen::metrics — the metric provider: registry, factory root and
// background harvester (design D6/D14; spec metrics/metric-provider).
//
// MetricProvider owns every instrument. It pre-allocates ONE aligned block at
// construction (arenas, slot tables and the harvest buffer), so creating
// meters and instruments, recording, harvesting and shutting down never touch
// the heap. Registry traversal walks contiguous slot tables.
//
// The provider binds a MetricSink (type-erased through plain function
// pointers — no virtual dispatch, no RTTI) and runs a std::jthread harvester
// that delivers a batch every collect_interval. The harvester applies its
// copied worker ThreadSpec before the first batch, so collection and sink I/O
// never preempt the real-time threads.
#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/core/concepts/diagnostic_logger_concept.hpp>
#include <nexigen/core/diagnostic_binding.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>
#include <nexigen/metrics/concepts/metric_sink_concept.hpp>
#include <nexigen/metrics/instrument_helpers.hpp>
#include <nexigen/metrics/meter.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/core/sink_binding.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/policy_enums.hpp>

namespace nexigen::metrics::detail {
// Registry slot descriptor, owned by the provider's compiled unit. The public
// header only stores a pointer to it, so its definition stays private.
struct SlotMeta;
} // namespace nexigen::metrics::detail

namespace nexigen::metrics {

/// @brief The registry root, factory root and background harvester.
///
/// A provider owns every meter and instrument. Construction pre-allocates one
/// aligned block holding the per-kind object arenas, slot tables, meter storage
/// and the harvest record buffer, so meter/instrument creation, recording and
/// harvesting never touch the heap and registry traversal stays contiguous.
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
    static constexpr std::size_t worker_stack_size = 1U * 1024U * 1024U;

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
    [[nodiscard]] const nexigen::runtime::ThreadApplyReport& worker_thread_report() const noexcept {
        return worker_.report();
    }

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

    /// @brief One registry slot: identity, classification and harvest hooks.
    using SlotMeta = detail::SlotMeta;

    /// @brief One instrument kind: its slot table and its object arena.
    ///
    /// `meta` and `arena` point into the provider's single aligned block;
    /// `used` carves objects out of `arena` up to `arena_size`, and `slot_max`
    /// bounds the slot table.
    struct KindPool {
        /// @brief Slot table, one entry per possible instrument of this kind.
        SlotMeta* meta{nullptr};
        /// @brief Aligned object arena for this kind.
        std::byte* arena{nullptr};
        /// @brief Size of `arena` in bytes.
        std::size_t arena_size{0};
        /// @brief Bytes already carved out of `arena`.
        std::size_t used{0};
        /// @brief Number of slots in `meta`.
        std::uint32_t slot_max{0};
    };

    /// @brief Number of instrument kinds in `pools_`.
    static constexpr std::size_t kind_count = metric_kind_count;

    /// @brief Reserve a registry slot for a new instrument.
    ///
    /// Under the harvest mutex, checks the kind's capacity, carves an aligned
    /// object out of the arena, records the metadata and marks the slot occupied.
    ///
    /// @param kind Instrument kind selecting the pool.
    /// @param object_size Size of the instrument object to reserve.
    /// @param identity Fully populated metric identity to publish.
    /// @param concurrency Concurrency policy stored in the slot.
    /// @param access Access policy stored in the slot.
    /// @param reset Reset policy stored in the slot.
    /// @param harvest Type-erased harvest hook for the instrument.
    /// @param destroy Type-erased destructor for the instrument.
    /// @param object_out Receives the reserved, still unconstructed object.
    /// @param identity_out Receives the reserved slot's identity for wiring.
    /// @return Success, `InvalidArgument` on a duplicate/invalid identity, or
    ///         `BufferFull` when the kind's pool is exhausted.
    /// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
    ///       metric registry".
    [[nodiscard]] core::Status
    reserve_slot(MetricKind kind, std::size_t object_size, const MetricIdentity& identity,
                 ConcurrencyPolicy concurrency, AccessPolicy access, ResetPolicy reset,
                 void (*harvest)(void*, MetricRecord&) noexcept, void (*destroy)(void*) noexcept,
                 std::uint64_t (*generation)(void*) noexcept, void*& object_out,
                 MetricIdentity*& identity_out);

    /// @brief True when the meter already owns an instrument with that name.
    ///
    /// @param meter_identity Identity of the owning meter.
    /// @param name Instrument name to look for.
    /// @return `true` if a slot with the same meter and metric name is occupied.
    /// @note Spec `metrics/metric-provider`, requirement "Pre-allocated aligned
    ///       metric registry".
    [[nodiscard]] bool has_duplicate(const MetricIdentity& meter_identity,
                                     std::string_view name) const noexcept;

    /// @brief Background harvester body.
    ///
    /// Applies the copied worker attributes, then waits for the collection
    /// period (or an explicit wake) and delivers one batch per wake-up until the
    /// stop token is signalled.
    ///
    /// @param stop Stop token set by the owning `WorkerThread` on shutdown.
    /// @note Spec `metrics/metric-provider`, requirement "Background harvesting
    ///       and collection period".
    void harvest_loop(std::stop_token stop) noexcept;

    /// @brief Map a `MetricKind` to its index in `pools_`.
    ///
    /// @param kind Instrument kind.
    /// @return Zero-based pool index.
    static std::size_t kind_index(MetricKind kind) noexcept;
    /// @brief Static object size of a kind's instrument, for arena carving.
    ///
    /// @param kind Instrument kind.
    /// @return Size in bytes of the concrete instrument type.
    static std::size_t kind_object_size(MetricKind kind) noexcept;

    /// @brief Compute the registry block layout from the configuration.
    ///
    /// Reads the per-kind capacities through the descriptor table, checks every
    /// addition against `detail::max_registry_block_bytes`, and fills the
    /// capacities, block size and record count. Returns `false` when the
    /// configuration would overflow or exceed the documented ceiling.
    ///
    /// @param config Validated configuration.
    /// @param capacities Receives the per-kind capacities in enum order.
    /// @param total Receives the aligned block size.
    /// @param record_capacity Receives the harvest record count.
    /// @return `true` when the layout fits the block ceiling.
    [[nodiscard]] static bool
    compute_layout(const MetricProviderConfig& config,
                   std::array<std::uint32_t, metric_kind_count>& capacities, std::size_t& total,
                   std::uint32_t& record_capacity) noexcept;

    /// @brief Configuration copied at construction.
    MetricProviderConfig config_{};
    /// @brief Type-erased sink callbacks bound at construction.
    core::SinkBinding<MetricBatchSnapshot> binding_{};

    /// @brief Single aligned allocation backing arenas, slots and records.
    std::byte* block_{nullptr};
    /// @brief Size of `block_` in bytes.
    std::size_t block_size_{0};
    /// @brief Per-kind slot tables and object arenas inside `block_`.
    KindPool pools_[kind_count]{};

    /// @brief Meter-handle table inside `block_`.
    Meter** meters_{nullptr};
    /// @brief Number of entries in `meters_`.
    std::size_t meter_capacity_{0};
    /// @brief Arena holding `Meter` objects inside `block_`.
    std::byte* meter_arena_{nullptr};
    /// @brief Size of `meter_arena_` in bytes.
    std::size_t meter_arena_size_{0};
    /// @brief Bytes already carved out of `meter_arena_`.
    std::size_t meter_used_{0};

    /// @brief Harvest record buffer reused for every batch.
    MetricRecord* records_{nullptr};
    /// @brief Capacity of `records_`.
    std::uint32_t record_capacity_{0};
    /// @brief Compact occupied-slot index array (flat indices, in slot order).
    ///
    /// Lets `snapshot_locked` walk only the live slots (O(occupied)) instead of
    /// scanning every pool slot (O(capacity)). Plain storage: mutated and read
    /// only under `registry_mutex_`.
    std::uint32_t* occupied_{nullptr};
    /// @brief Number of live entries in `occupied_`.
    std::uint32_t occupied_count_{0};
    /// @brief Flat slot offset of each pool, for decoding a flat index.
    std::array<std::uint32_t, kind_count> pool_base_{};

    /// @brief Adapts the provider to the owning `WorkerThread`.
    struct Body {
        /// @brief Provider whose `harvest_loop` the worker runs.
        MetricProvider* self{nullptr};
        /// @brief Thread entry point forwarding to `harvest_loop`.
        ///
        /// @param stop Stop token owned by the worker thread.
        void run(std::stop_token stop) noexcept { self->harvest_loop(stop); }
    };

    /// @brief Serializes registry publication and the record snapshot.
    std::mutex registry_mutex_{};
    /// @brief Serializes collection and sink delivery.
    ///
    /// Taken before `registry_mutex_` (lock order: delivery -> registry), so a
    /// blocking sink delays collection but never meter/instrument creation.
    std::mutex delivery_mutex_{};
    /// @brief Serializes condition-variable waits and explicit wakes.
    std::mutex wake_mutex_{};
    /// @brief Wakes the harvester early on shutdown or explicit collection.
    std::condition_variable_any wake_cv_{};
    /// @brief Provider liveness flag used by debug lifetime checks.
    std::atomic<bool> alive_{true};
    /// @brief Set once `quiesce()` completed; gates control-plane entries and
    ///        makes the destructor skip the final drain and sink flush.
    ///
    /// Cold-path only: written once with release, read with acquire by
    /// `get_meter`/`collect_now`/`flush`. No recording path reads it.
    std::atomic<bool> sealed_{false};

    /// @brief Borrowed diagnostics consumer (cold path only).
    core::DiagnosticBinding diagnostics_{};
    /// @brief Last collection/flush result, encoded as `ErrorCode + 1`
    ///        (`0` means success).
    std::atomic<std::uint8_t> last_harvest_error_{0};
    /// @brief Last error code reported through the diagnostics binding.
    std::atomic<std::uint8_t> last_reported_error_{0};

    /// @brief Emit `Started` through the binding when one is installed.
    void emit_started() noexcept;

    /// @brief Emit `Degraded`/`Recovered` for an encoded status when it changed.
    ///
    /// @param status_code `ErrorCode + 1`, or `0` for success.
    void emit_transition(std::uint8_t status_code) noexcept;

    /// @brief Store one collection result and report a transition.
    ///
    /// @param status Result of the collection and sink delivery.
    void update_harvest_status(core::Status status) noexcept;

    /// @brief Snapshot body executed under the registry mutex.
    ///
    /// Fills `batch` with the current records; the caller delivers it after
    /// releasing the registry mutex.
    ///
    /// @param batch Batch to fill with records, stamp, UTC and count.
    /// @return `Ok`, or `NotInitialized` when the provider is sealed or invalid.
    [[nodiscard]] core::Status snapshot_locked(MetricBatchSnapshot& batch) noexcept;
    /// @brief First startup error, published through `startup_status()`.
    std::atomic<core::ErrorCode> startup_error_{core::ErrorCode::Ok};
    /// @brief Harvest worker; declared LAST so it joins before the registry dies.
    nexigen::runtime::WorkerThread<Body> worker_{};
};

} // namespace nexigen::metrics

// --- Meter creation methods (defined here: they need the complete provider).
namespace nexigen::metrics {

/// @brief Shared factory prologue: reserve a slot, construct, wire identity.
///
/// Definition of the declaration in `meter.hpp`; see it for the full contract.
/// Holds the provider's harvest mutex across construction and publication so the
/// background harvester observes either no slot or a fully constructed
/// instrument.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <class Instrument, class Construct>
core::Result<Instrument*>
Meter::create_instrument(MetricKind kind, std::string_view name, std::string_view unit,
                         ConcurrencyPolicy concurrency, AccessPolicy access, ResetPolicy reset,
                         Construct&& construct) {
    // Publish the slot under the registry lock (design D11): construction and
    // occupancy happen-before the background harvester can observe them.
    std::lock_guard<std::mutex> lock(provider_->registry_mutex_);
    MetricIdentity identity{};
    detail::copy_meter_identity(identity, identity_);
    if (!detail::copy_name(identity.metric_name, name)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!unit.empty() && !detail::copy_name(identity.unit, unit)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    void* object = nullptr;
    MetricIdentity* identity_out = nullptr;
    const core::Status reserved =
        provider_->reserve_slot(kind, sizeof(Instrument), identity, concurrency, access, reset,
                                &Instrument::harvest_thunk, &detail::destroy_instrument<Instrument>,
                                &Instrument::generation_thunk, object, identity_out);
    if (!reserved) {
        return std::unexpected(reserved.error());
    }
    Instrument* instrument = construct(object);
    instrument->identity_ = identity_out;
    return instrument;
}

/// @brief Definition of `Meter::create_counter`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<Counter<Concurrency, Access, Reset>*> Meter::create_counter(std::string_view name,
                                                                         std::string_view unit) {
    using Instrument = Counter<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::Counter, name, unit, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_gauge`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <typename ValueType, ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<Gauge<ValueType, Concurrency, Access, Reset>*>
Meter::create_gauge(std::string_view name, std::string_view unit) {
    using Instrument = Gauge<ValueType, Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::Gauge, name, unit, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_state`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<StateGauge<Concurrency, Access, Reset>*> Meter::create_state(std::string_view name,
                                                                          std::string_view unit) {
    using Instrument = StateGauge<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::State, name, unit, Concurrency, Access, Reset,
        [](void* object) -> Instrument* { return new (object) Instrument(MeterPasskey{}); });
}

/// @brief Definition of `Meter::create_statistics`; see `meter.hpp`.
///
/// @note Spec `metrics/metric-provider`, requirement "Meter instrument
///       creation".
template <ConcurrencyPolicy Concurrency, AccessPolicy Access, ResetPolicy Reset>
core::Result<DescriptiveStatistics<Concurrency, Access, Reset>*>
Meter::create_statistics(std::string_view name, std::string_view unit) {
    using Instrument = DescriptiveStatistics<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(
        MetricKind::DescriptiveStatistics, name, unit, Concurrency, Access, Reset,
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
                                 std::string_view unit) {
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
        MetricKind::ExplicitHistogram, name, unit, Concurrency, Access, Reset,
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
                                    std::string_view unit) {
    if (scale < 0 || scale > detail::max_exponential_scale) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    using Instrument = ExponentialHistogram<Concurrency, Access, Reset>;
    return create_instrument<Instrument>(MetricKind::ExponentialHistogram, name, unit, Concurrency,
                                         Access, Reset, [scale](void* object) -> Instrument* {
                                             return new (object) Instrument(MeterPasskey{}, scale);
                                         });
}

} // namespace nexigen::metrics

// MetricProviderConfig formatter lives in metric_provider_config.hpp.
