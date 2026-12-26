// nexigen::metrics — provider implementation: registry allocation, meter
// lookup, harvesting and the background worker (design D6/D14). The runtime
// state lives in `detail::MetricProviderImpl`, owned by the declaration surface
// in metric_provider.hpp; see that header for the contract.
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>
#include <new>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/sharded_scalar.hpp>
#include <nexigen/metrics/detail/kind_registry.hpp>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/metric_snapshot.hpp>
#include <nexigen/metrics/metric_provider_config.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace nexigen::metrics {
namespace {

/// Zero the header of a histogram payload (the bucket arrays are owned by the
/// instrument's own snapshot, so only the scalar header is reset here).
void reset_histogram_header(HistogramSnapshot& snapshot) noexcept {
    snapshot.count = 0;
    snapshot.sum = 0.0;
    snapshot.min = 0.0;
    snapshot.max = 0.0;
    snapshot.ignored_samples = 0;
    snapshot.zero_count = 0;
    snapshot.effective_scale = 0;
    snapshot.p50 = 0.0;
    snapshot.p90 = 0.0;
    snapshot.p99 = 0.0;
    snapshot.p999 = 0.0;
    snapshot.bucket_count = 0;
}

} // namespace

namespace detail {

/// @brief Complete runtime state behind one `MetricProvider`.
///
/// Defined only in this compiled unit so the public provider header stays a
/// declaration surface. All fields were inline in `MetricProvider` before the
/// declaration/definitions split; ownership, destruction order, lock order and
/// the single aligned registry block are unchanged.
class MetricProviderImpl {
public:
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

    /// @brief Adapts the provider state to the owning `WorkerThread`.
    struct Body {
        /// @brief Implementation whose `harvest_loop` the worker runs.
        MetricProviderImpl* self{nullptr};
        /// @brief Thread entry point forwarding to `harvest_loop`.
        ///
        /// @param stop Stop token owned by the worker thread.
        void run(std::stop_token stop) noexcept { self->harvest_loop(stop); }
    };

    /// @brief Copy validated accessors back into the plain runtime value.
    [[nodiscard]] static MetricProviderConfig
    raw_from_validated(const ValidatedMetricProviderConfig& validated) noexcept {
        MetricProviderConfig raw{};
        raw.collect_interval = validated.collect_interval();
        raw.background_cpus = validated.background_cpus();
        raw.capacity = validated.capacity();
        raw.publish_unchanged = validated.publish_unchanged();
        return raw;
    }

    /// @brief Construct the registry state from a raw configuration.
    ///
    /// @param config Provider configuration copied into the instance.
    /// @param binding Type-erased sink callbacks; the sink itself must outlive
    ///        the provider.
    /// @param diagnostics Borrowed diagnostics consumer, stored before the
    ///        harvester starts.
    MetricProviderImpl(const MetricProviderConfig& config,
                       core::SinkBinding<MetricBatchSnapshot> binding,
                       core::DiagnosticBinding diagnostics)
        : config_(config), binding_(binding), diagnostics_(diagnostics) {
        initialize(true);
    }

    /// @brief Construct the registry state from an immutable validated config.
    ///
    /// Config invariants were already enforced by the factory, so the
    /// validated path skips re-validation and uses the accessors directly.
    MetricProviderImpl(const ValidatedMetricProviderConfig& config,
                       core::SinkBinding<MetricBatchSnapshot> binding,
                       core::DiagnosticBinding diagnostics)
        : config_(raw_from_validated(config)), binding_(binding), diagnostics_(diagnostics) {
        initialize(false);
    }

    /// @brief Shared startup after the configuration and bindings are stored.
    void initialize(bool revalidate) noexcept {
        if (!config_.publish_unchanged) {
            detail::change_detection_active.store(true, std::memory_order_relaxed);
        }
        if (revalidate) {
            const core::Status config_status = config_.validate();
            if (!config_status) {
                startup_error_.store(config_status.error(), std::memory_order_relaxed);
                return;
            }
        }
        std::array<std::uint32_t, metric_kind_count> capacities{};
        std::size_t total = 0;
        std::uint32_t record_capacity = 0;
        if (!compute_layout(config_, capacities, total, record_capacity)) {
            startup_error_.store(core::ErrorCode::InvalidArgument, std::memory_order_relaxed);
            return;
        }
        record_capacity_ = record_capacity;

        block_ = static_cast<std::byte*>(
            ::operator new(total, std::align_val_t{detail::instrument_alignment}));
        block_size_ = total;

        std::size_t offset = 0;
        std::uint32_t flat = 0;
        for (std::size_t i = 0; i < kind_count; ++i) {
            const std::size_t meta_bytes =
                detail::align_up(static_cast<std::size_t>(capacities[i]) * sizeof(SlotMeta));
            const std::size_t arena_bytes =
                detail::align_up(static_cast<std::size_t>(capacities[i]) *
                                 kind_object_size(static_cast<MetricKind>(i)));
            pools_[i].meta = reinterpret_cast<SlotMeta*>(block_ + offset);
            std::memset(static_cast<void*>(pools_[i].meta), 0, meta_bytes);
            offset += meta_bytes;
            pools_[i].arena = block_ + offset;
            pools_[i].arena_size = arena_bytes;
            pools_[i].used = 0;
            pools_[i].slot_max = capacities[i];
            pool_base_[i] = flat;
            flat += capacities[i];
            offset += arena_bytes;
        }
        const std::size_t meter_table_bytes = detail::align_up(
            static_cast<std::size_t>(config_.capacity.max_meters) * sizeof(Meter*));
        meters_ = reinterpret_cast<Meter**>(block_ + offset);
        std::memset(static_cast<void*>(meters_), 0, meter_table_bytes);
        meter_capacity_ = config_.capacity.max_meters;
        offset += meter_table_bytes;
        meter_arena_ = block_ + offset;
        meter_arena_size_ = detail::align_up(static_cast<std::size_t>(config_.capacity.max_meters) *
                                             detail::max_meter_size);
        meter_used_ = 0;
        offset += meter_arena_size_;
        records_ = reinterpret_cast<MetricRecord*>(block_ + offset);
        offset +=
            detail::align_up(static_cast<std::size_t>(record_capacity_) * sizeof(MetricRecord));
        occupied_ = reinterpret_cast<std::uint32_t*>(block_ + offset);
        occupied_count_ = 0;

        if (config_.collect_interval > std::chrono::nanoseconds{0}) {
            nexigen::runtime::ThreadSpec worker_spec{};
            worker_spec.set_cpus(config_.background_cpus);
            const core::Status started = worker_.start(worker_spec, Body{this}, worker_stack_size);
            if (!started) {
                startup_error_.store(started.error(), std::memory_order_relaxed);
            }
        }

        // Report the initial state once, with the binding already stored.
        if (diagnostics_.on_event != nullptr) {
            const core::ErrorCode startup = startup_error_.load(std::memory_order_relaxed);
            if (startup == core::ErrorCode::Ok) {
                emit_started();
            } else {
                const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                                  core::DiagnosticKind::Degraded, startup};
                diagnostics_.on_event(diagnostics_.self, event);
                last_reported_error_.store(static_cast<std::uint8_t>(startup) + 1U,
                                           std::memory_order_release);
            }
        }
    }

    /// @brief Stop the worker, drain, flush and release the registry block.
    ~MetricProviderImpl() {
        // A quiesced provider already stopped the harvester, delivered its final
        // batch, and flushed the sink. Do not repeat that I/O at destruction.
        if (!sealed_.load(std::memory_order_relaxed)) {
            // Stop the harvester first: no collection may run while the registry is
            // being torn down.
            worker_.stop();

            // Drain the sink once more so the last window is not lost.
            if (binding_.on_event != nullptr) {
                static_cast<void>(collect_now());
            }
            if (binding_.flush != nullptr) {
                static_cast<void>(binding_.flush(binding_.self));
            }
        }

        alive_.store(false, std::memory_order_release);

        // Destroy the instruments, then release the single allocation.
        for (auto& pool : pools_) {
            for (std::uint32_t i = 0; i < pool.slot_max; ++i) {
                SlotMeta& meta = pool.meta[i];
                if (meta.occupied && meta.destroy != nullptr) {
                    meta.destroy(meta.object);
                    meta.object = nullptr;
                    meta.occupied = false;
                }
            }
        }
        for (std::size_t i = 0; i < meter_capacity_; ++i) {
            if (meters_[i] != nullptr) {
                meters_[i]->~Meter();
                meters_[i] = nullptr;
            }
        }
        if (block_ != nullptr) {
            ::operator delete(block_, std::align_val_t{detail::instrument_alignment});
            block_ = nullptr;
        }
    }

    /// @brief Stack size used for the harvest worker.
    static constexpr std::size_t worker_stack_size = MetricProvider::worker_stack_size;

    /// @brief Map a `MetricKind` to its index in `pools_`.
    ///
    /// @param kind Instrument kind.
    /// @return Zero-based pool index.
    static std::size_t kind_index(MetricKind kind) noexcept {
        return static_cast<std::size_t>(kind);
    }

    /// @brief Static object size of a kind's instrument, for arena carving.
    ///
    /// @param kind Instrument kind.
    /// @return Size in bytes of the concrete instrument type.
    static std::size_t kind_object_size(MetricKind kind) noexcept {
        const std::size_t index = static_cast<std::size_t>(kind);
        return index < metric_kind_count ? detail::kKindInfo[index].object_size : 0U;
    }

    /// @brief Compute the registry block layout from the configuration.
    ///
    /// @param config Validated configuration.
    /// @param capacities Receives the per-kind capacities in enum order.
    /// @param total Receives the aligned block size.
    /// @param record_capacity Receives the harvest record count.
    /// @return `true` when the layout fits the block ceiling.
    [[nodiscard]] static bool
    compute_layout(const MetricProviderConfig& config,
                   std::array<std::uint32_t, metric_kind_count>& capacities, std::size_t& total,
                   std::uint32_t& record_capacity) noexcept {
        std::uint64_t record_total = 0U;
        for (std::size_t i = 0; i < metric_kind_count; ++i) {
            capacities[i] = config.capacity.*(detail::kKindInfo[i].capacity);
            record_total += capacities[i];
        }
        if (record_total > std::numeric_limits<std::uint32_t>::max()) {
            return false;
        }
        record_capacity = static_cast<std::uint32_t>(record_total);
        const std::uint64_t bytes =
            detail::layout_bytes(capacities, record_total, config.capacity.max_meters);
        if (bytes > detail::max_registry_block_bytes ||
            bytes > std::numeric_limits<std::size_t>::max()) {
            return false;
        }
        total = static_cast<std::size_t>(bytes);
        return true;
    }

    /// @brief Reserve a registry slot for a new instrument.
    ///
    /// @param kind Instrument kind selecting the pool.
    /// @param object_size Size of the instrument object to reserve.
    /// @param identity Fully populated metric identity to publish.
    /// @param concurrency Concurrency policy stored in the slot.
    /// @param access Access policy stored in the slot.
    /// @param reset Reset policy stored in the slot.
    /// @param harvest Type-erased harvest hook for the instrument.
    /// @param destroy Type-erased destructor for the instrument.
    /// @param generation Type-erased change-counter hook.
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
                 MetricIdentity*& identity_out) {
        if (!alive_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (block_ == nullptr) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        // An instrument identity is unique inside its meter (across kinds too).
        if (has_duplicate(identity)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        KindPool& pool = pools_[kind_index(kind)];
        SlotMeta* meta = nullptr;
        std::uint32_t slot_index = 0;
        for (std::uint32_t i = 0; i < pool.slot_max; ++i) {
            if (!pool.meta[i].occupied) {
                meta = &pool.meta[i];
                slot_index = i;
                break;
            }
        }
        if (meta == nullptr) {
            return std::unexpected(core::ErrorCode::BufferFull);
        }
        const std::size_t bytes = detail::align_up(object_size);
        if (bytes > pool.arena_size || pool.used + bytes > pool.arena_size) {
            return std::unexpected(core::ErrorCode::BufferFull);
        }
        void* object = pool.arena + pool.used;
        pool.used += bytes;
        meta->identity = identity;
        meta->kind = kind;
        meta->concurrency = concurrency;
        meta->access = access;
        meta->reset = reset;
        meta->object = object;
        meta->harvest = harvest;
        meta->destroy = destroy;
        meta->generation = generation;
        meta->last_generation = detail::unpublished_generation;
        meta->occupied = true;
        // Publish the slot into the compact occupied list, preserving slot order so
        // the delivered record order matches the pre-list scan order.
        occupied_[occupied_count_++] = pool_base_[kind_index(kind)] + slot_index;
        object_out = object;
        identity_out = &meta->identity;
        return {};
    }

    /// @brief True when the meter already owns that labelled identity.
    ///
    /// @param identity Full candidate identity (meter, metric, unit, labels).
    /// @return `true` if a slot with the same meter name/version, metric name
    ///         and canonical labels is occupied.
    [[nodiscard]] bool has_duplicate(const MetricIdentity& identity) const noexcept {
        const std::string_view name = detail::view_name(identity.metric_name);
        for (const auto& pool : pools_) {
            for (std::uint32_t i = 0; i < pool.slot_max; ++i) {
                const SlotMeta& meta = pool.meta[i];
                if (!meta.occupied) {
                    continue;
                }
                if (detail::view_name(meta.identity.meter_name) !=
                        detail::view_name(identity.meter_name) ||
                    detail::view_name(meta.identity.meter_version) !=
                        detail::view_name(identity.meter_version)) {
                    continue;
                }
                if (detail::view_name(meta.identity.metric_name) == name &&
                    meta.identity.labels == identity.labels) {
                    return true;
                }
            }
        }
        return false;
    }

    /// @brief Reserve, construct and wire one instrument under the registry lock.
    ///
    /// @param meter_identity Identity of the owning meter.
    /// @param kind Instrument kind selecting the pool.
    /// @param object_size Size of the concrete instrument object.
    /// @param name Metric name; must be valid.
    /// @param unit Optional unit; an over-long unit is rejected.
    /// @param concurrency Concurrency policy stored in the slot.
    /// @param access Access policy stored in the slot.
    /// @param reset Reset policy stored in the slot.
    /// @param harvest Type-erased harvest hook.
    /// @param destroy Type-erased destructor.
    /// @param generation Type-erased change-counter hook.
    /// @param construct Placement-construction callback.
    /// @param construct_context Opaque callback context.
    /// @return Constructed instrument pointer or the failing status.
    [[nodiscard]] core::Result<void*> create_instrument_slot(
        const MetricIdentity& meter_identity, MetricKind kind, std::size_t object_size,
        std::string_view name, std::string_view unit, contracts::MetricLabels labels,
        ConcurrencyPolicy concurrency, AccessPolicy access, ResetPolicy reset,
        void (*harvest)(void*, MetricRecord&) noexcept, void (*destroy)(void*) noexcept,
        std::uint64_t (*generation)(void*) noexcept,
        void* (*construct)(void*, MetricIdentity*, void*) noexcept,
        void* construct_context) noexcept {
        // Publish the slot under the registry lock (design D11): construction and
        // occupancy happen-before the background harvester can observe them.
        std::lock_guard<std::mutex> lock(registry_mutex_);
        MetricIdentity identity{};
        detail::copy_meter_identity(identity, meter_identity);
        if (!detail::copy_name(identity.metric_name, name)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!unit.empty() && !detail::copy_name(identity.unit, unit)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!labels.validate() || !identity.labels.validate()) {
            // Both the supplied labels and the zeroed default must be valid.
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        identity.labels = labels;
        void* object = nullptr;
        MetricIdentity* identity_out = nullptr;
        const core::Status reserved =
            reserve_slot(kind, object_size, identity, concurrency, access, reset, harvest, destroy,
                         generation, object, identity_out);
        if (!reserved) {
            return std::unexpected(reserved.error());
        }
        void* instrument = construct(object, identity_out, construct_context);
        return instrument;
    }

    /// @brief Collect and deliver one batch synchronously on the calling thread.
    [[nodiscard]] core::Status collect_now() noexcept {
        // Collections serialize on the delivery mutex, so one record buffer is not
        // refilled while a batch is being delivered. The registry mutex is held only
        // for the snapshot, so creation never waits for sink I/O.
        std::lock_guard<std::mutex> delivery(delivery_mutex_);
        MetricBatchSnapshot batch{};
        core::Status status{};
        {
            std::lock_guard<std::mutex> registry(registry_mutex_);
            status = snapshot_locked(batch);
        }
        if (status && binding_.on_event != nullptr) {
            status = binding_.on_event(binding_.self, batch);
        }
        update_harvest_status(status);
        return status;
    }

    /// @brief Look up an instrument's current record by metric name.
    [[nodiscard]] std::optional<MetricRecord> find_metric(std::string_view name) noexcept {
        return find_metric(name, nullptr);
    }

    /// @brief Look up an instrument's current record by name and canonical labels.
    [[nodiscard]] std::optional<MetricRecord>
    find_metric(std::string_view name, const contracts::MetricLabels* labels) noexcept {
        std::lock_guard<std::mutex> lock(registry_mutex_);
        if (block_ == nullptr || !alive_.load(std::memory_order_acquire)) {
            return std::nullopt;
        }
        for (std::uint32_t f = 0; f < occupied_count_; ++f) {
            const std::uint32_t flat = occupied_[f];
            std::size_t k = 0;
            while (k + 1 < kind_count && flat >= pool_base_[k + 1]) {
                ++k;
            }
            SlotMeta& meta = pools_[k].meta[flat - pool_base_[k]];
            if (meta.harvest == nullptr) {
                continue;
            }
            if (detail::view_name(meta.identity.metric_name) != name) {
                continue;
            }
            if (labels != nullptr && !(meta.identity.labels == *labels)) {
                continue;
            }
            MetricRecord record{};
            record.identity = meta.identity;
            record.kind = meta.kind;
            record.concurrency = meta.concurrency;
            record.access = meta.access;
            record.reset = meta.reset;
            meta.harvest(meta.object, record);
            return record;
        }
        return std::nullopt;
    }

    /// @brief Snapshot body executed under the registry mutex.
    ///
    /// @param batch Batch to fill with records, stamp, UTC and count.
    /// @return `Ok`, or `NotInitialized` when the provider is sealed or invalid.
    [[nodiscard]] core::Status snapshot_locked(MetricBatchSnapshot& batch) noexcept {
        if (sealed_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (!alive_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (block_ == nullptr) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        const bool detect = !config_.publish_unchanged;
        std::uint32_t count = 0;
        std::uint32_t omitted = 0;
        for (std::uint32_t f = 0; f < occupied_count_; ++f) {
            const std::uint32_t flat = occupied_[f];
            std::size_t k = 0;
            while (k + 1 < kind_count && flat >= pool_base_[k + 1]) {
                ++k;
            }
            SlotMeta& meta = pools_[k].meta[flat - pool_base_[k]];
            if (meta.harvest == nullptr) {
                continue;
            }
            if (detect) {
                const std::uint64_t generation =
                    meta.generation != nullptr ? meta.generation(meta.object) : 0U;
                if (generation == meta.last_generation) {
                    ++omitted;
                    continue;
                }
                meta.last_generation = generation;
            }
            if (count >= record_capacity_) {
                break;
            }
            MetricRecord& record = records_[count];
            record.identity = meta.identity;
            record.kind = meta.kind;
            record.concurrency = meta.concurrency;
            record.access = meta.access;
            record.reset = meta.reset;
            record.validity = MetricValidity::Valid;
            record.gap_reason = MetricGapReason::None;
            record.gap_start_ns = 0;
            record.gap_end_ns = 0;
            record.lost_count = 0;
            record.scalar = ScalarValue{};
            record.statistics = StatisticsSnapshot{};
            reset_histogram_header(record.histogram);
            meta.harvest(meta.object, record);
            ++count;
        }

        chrono::Timestamp stamp{};
        const core::Result<chrono::Timestamp> now = chrono::Timestamp::now();
        if (now) {
            stamp = *now;
        }

        batch.stamp = stamp;
        const std::optional<std::int64_t> utc = chrono::TimeBaseClock::utc_from_canonical(
            static_cast<std::int64_t>(stamp.nanoseconds()));
        if (utc) {
            batch.utc_ns = *utc;
            batch.utc_resolved = true;
        }
        batch.records = records_;
        batch.record_count = count;
        batch.record_capacity = record_capacity_;
        batch.omitted_count = omitted;
        return {};
    }

    /// @brief Emit `Started` through the binding when one is installed.
    void emit_started() noexcept {
        if (diagnostics_.on_event == nullptr || sealed_.load(std::memory_order_acquire)) {
            return;
        }
        const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                          core::DiagnosticKind::Started, core::ErrorCode::Ok};
        diagnostics_.on_event(diagnostics_.self, event);
        last_reported_error_.store(0, std::memory_order_release);
    }

    /// @brief Emit `Degraded`/`Recovered` for an encoded status when it changed.
    ///
    /// @param status_code `ErrorCode + 1`, or `0` for success.
    void emit_transition(std::uint8_t status_code) noexcept {
        if (diagnostics_.on_event == nullptr || sealed_.load(std::memory_order_acquire)) {
            return;
        }
        // Only the thread that observes the change emits; a concurrent collector
        // that sees the already-updated code emits nothing.
        const std::uint8_t previous =
            last_reported_error_.exchange(status_code, std::memory_order_acq_rel);
        if (previous == status_code) {
            return;
        }
        core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                    core::DiagnosticKind::Recovered, core::ErrorCode::Ok};
        if (status_code != 0) {
            event.kind = core::DiagnosticKind::Degraded;
            event.error = static_cast<core::ErrorCode>(status_code - 1U);
        }
        diagnostics_.on_event(diagnostics_.self, event);
    }

    /// @brief Store one collection result and report a transition.
    ///
    /// @param status Result of the collection and sink delivery.
    void update_harvest_status(core::Status status) noexcept {
        const std::uint8_t code = status ? 0U : static_cast<std::uint8_t>(status.error()) + 1U;
        last_harvest_error_.store(code, std::memory_order_relaxed);
        emit_transition(code);
    }

    /// @brief Last background collection and sink-flush result.
    [[nodiscard]] core::Status harvest_status() const noexcept {
        const std::uint8_t code = last_harvest_error_.load(std::memory_order_acquire);
        if (code == 0U) {
            return {};
        }
        return std::unexpected(static_cast<core::ErrorCode>(code - 1U));
    }

    /// @brief Install or replace the diagnostics consumer.
    [[nodiscard]] core::Status bind_diagnostics(core::DiagnosticBinding binding) noexcept {
        if (sealed_.load(std::memory_order_acquire) || worker_.joinable()) {
            return std::unexpected(core::ErrorCode::Conflict);
        }
        diagnostics_ = binding;
        const std::uint8_t code = last_harvest_error_.load(std::memory_order_acquire);
        last_reported_error_.store(code, std::memory_order_release);
        if (code == 0U) {
            emit_started();
            return {};
        }
        if (diagnostics_.on_event != nullptr && !sealed_.load(std::memory_order_acquire)) {
            const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                              core::DiagnosticKind::Degraded,
                                              static_cast<core::ErrorCode>(code - 1U)};
            diagnostics_.on_event(diagnostics_.self, event);
        }
        return {};
    }

    /// @brief Flush the bound sink.
    [[nodiscard]] core::Status flush() noexcept {
        if (sealed_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::NotInitialized);
        }
        if (binding_.flush == nullptr) {
            return {};
        }
        return binding_.flush(binding_.self);
    }

    /// @brief Stop the harvester, deliver one final batch, flush, and seal.
    [[nodiscard]] core::Status quiesce() noexcept {
        if (sealed_.load(std::memory_order_acquire)) {
            return {};
        }

        // Join first: the harvester may be inside a collection. Draining afterwards
        // guarantees a single final batch and no concurrent sink I/O.
        worker_.stop();

        core::Status first = collect_now();
        const core::Status flushed = flush();
        if (first && !flushed) {
            first = flushed;
        }

        // Report the terminal transition while the provider can still emit, then
        // seal. Destruction performs no further I/O or diagnostics.
        if (diagnostics_.on_event != nullptr) {
            const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                              core::DiagnosticKind::Quiesced, core::ErrorCode::Ok};
            diagnostics_.on_event(diagnostics_.self, event);
        }
        sealed_.store(true, std::memory_order_release);
        return first;
    }

    /// @brief Result of the provider's startup steps (affinity pinning, ...).
    [[nodiscard]] core::Status startup_status() const noexcept {
        const core::ErrorCode pre_start = startup_error_.load(std::memory_order_acquire);
        if (pre_start != core::ErrorCode::Ok) {
            return std::unexpected(pre_start);
        }
        const core::ErrorCode worker_error = worker_.start_code();
        if (worker_error != core::ErrorCode::Ok) {
            return std::unexpected(worker_error);
        }
        return {};
    }

    /// @brief Cold-path diagnostic string describing the provider.
    [[nodiscard]] std::string to_string() const {
        std::string out = "MetricProvider(collect_interval_ns=" +
                          std::to_string(config_.collect_interval.count()) +
                          ", background_cpus=" + config_.background_cpus.to_string() +
                          ", meters=" + std::to_string(meter_capacity_) +
                          ", records=" + std::to_string(record_capacity_) +
                          ", block_bytes=" + std::to_string(block_size_) + ")";
        return out;
    }

    /// @brief Immutable worker-attribute report.
    [[nodiscard]] const nexigen::runtime::ThreadApplyReport& worker_report() const noexcept {
        return worker_.report();
    }

    /// @brief Background harvester body.
    ///
    /// @param stop Stop token set by the owning `WorkerThread` on shutdown.
    void harvest_loop(std::stop_token stop) noexcept {
        auto next = std::chrono::steady_clock::now() + config_.collect_interval;
        while (!stop.stop_requested()) {
            {
                std::unique_lock<std::mutex> lock(wake_mutex_);
                wake_cv_.wait_until(lock, stop, next, [] { return false; });
            }
            if (stop.stop_requested()) {
                break;
            }
            static_cast<void>(collect_now());
            next += config_.collect_interval;
            const auto now = std::chrono::steady_clock::now();
            if (next < now) {
                next = now + config_.collect_interval; // do not chase a backlog
            }
        }
    }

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
    /// @brief First startup error, published through `startup_status()`.
    std::atomic<core::ErrorCode> startup_error_{core::ErrorCode::Ok};
    /// @brief Harvest worker; declared LAST so it joins before the registry dies.
    nexigen::runtime::WorkerThread<Body> worker_{};
};

} // namespace detail

namespace {

/// @brief Create the implementation, routing raw configs through the factory.
///
/// A valid raw configuration becomes an immutable validated value before the
/// implementation is built; an invalid one keeps the historical failed-startup
/// provider state (`InvalidArgument` published via `startup_status()`, methods
/// returning `NotInitialized`) without a partially allocated registry.
[[nodiscard]] detail::MetricProviderImpl*
make_provider_impl(const MetricProviderConfig& config,
                   core::SinkBinding<MetricBatchSnapshot> binding,
                   core::DiagnosticBinding diagnostics) {
    if (const core::Result<ValidatedMetricProviderConfig> validated =
            make_validated_metric_provider_config(config);
        validated) {
        return new detail::MetricProviderImpl(*validated, binding, diagnostics);
    }
    return new detail::MetricProviderImpl(config, binding, diagnostics);
}

} // namespace

MetricProvider::MetricProvider(const MetricProviderConfig& config,
                               core::SinkBinding<MetricBatchSnapshot> binding,
                               core::DiagnosticBinding diagnostics)
    : impl_(make_provider_impl(config, binding, diagnostics)) {}

MetricProvider::MetricProvider(const ValidatedMetricProviderConfig& config,
                               core::SinkBinding<MetricBatchSnapshot> binding,
                               core::DiagnosticBinding diagnostics)
    : impl_(new detail::MetricProviderImpl(config, binding, diagnostics)) {}

MetricProvider::~MetricProvider() {
    delete impl_;
    impl_ = nullptr;
}

core::Result<Meter*> MetricProvider::get_meter(std::string_view name, std::string_view version) {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (impl_->sealed_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (!impl_->alive_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (impl_->block_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    MetricIdentity identity{};
    if (!detail::copy_name(identity.meter_name, name)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (!detail::copy_name(identity.meter_version, version)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }

    // Publication is serialized with the harvester (spec metrics/
    // metric-provider "Meter publication is serialized with harvesting",
    // analysis #8): lookup, arena bump, and registry insert are one
    // critical section under the same mutex the harvester holds while
    // resetting pools — a concurrent sweep can observe either no meter or a
    // fully constructed one, and two racing creators consume exactly one
    // arena region. Cold path only; instrument hot paths never touch this
    // mutex.
    std::lock_guard<std::mutex> lock(impl_->registry_mutex_);

    // Idempotent lookup: the same name+version returns the same handle; the
    // same name with a different version is a conflict.
    for (std::size_t i = 0; i < impl_->meter_capacity_; ++i) {
        Meter* meter = impl_->meters_[i];
        if (meter == nullptr) {
            continue;
        }
        if (detail::view_name(meter->identity().meter_name) != name) {
            continue;
        }
        if (detail::view_name(meter->identity().meter_version) != version) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        return meter;
    }

    std::size_t slot = impl_->meter_capacity_;
    for (std::size_t i = 0; i < impl_->meter_capacity_; ++i) {
        if (impl_->meters_[i] == nullptr) {
            slot = i;
            break;
        }
    }
    if (slot == impl_->meter_capacity_) {
        return std::unexpected(core::ErrorCode::BufferFull);
    }
    const std::size_t object_bytes = detail::align_up(sizeof(Meter));
    if (impl_->meter_used_ + object_bytes > impl_->meter_arena_size_) {
        return std::unexpected(core::ErrorCode::BufferFull);
    }
    void* address = impl_->meter_arena_ + impl_->meter_used_;
    impl_->meter_used_ += object_bytes;
    auto* meter = new (address) Meter();
    meter->provider_ = this;
    meter->identity_ = identity;
    impl_->meters_[slot] = meter;
    return meter;
}

namespace detail {

core::Result<void*> create_provider_instrument(MetricProvider& provider,
                                               const ProviderInstrumentRequest& request) noexcept {
    if (provider.impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return provider.impl_->create_instrument_slot(
        *request.meter_identity, request.kind, request.object_size, request.name, request.unit,
        request.labels, request.concurrency, request.access, request.reset, request.harvest,
        request.destroy, request.generation, request.construct, request.construct_context);
}

} // namespace detail

core::Status MetricProvider::collect_now() noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->collect_now();
}

std::optional<MetricRecord> MetricProvider::find_metric(std::string_view name) noexcept {
    if (impl_ == nullptr) {
        return std::nullopt;
    }
    return impl_->find_metric(name);
}

std::optional<MetricRecord>
MetricProvider::find_metric(std::string_view name, const contracts::MetricLabels& labels) noexcept {
    if (impl_ == nullptr) {
        return std::nullopt;
    }
    return impl_->find_metric(name, &labels);
}

core::Status MetricProvider::flush() noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->flush();
}

core::Status MetricProvider::bind_diagnostics(core::DiagnosticBinding binding) noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->bind_diagnostics(binding);
}

core::Status MetricProvider::harvest_status() const noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->harvest_status();
}

core::Status MetricProvider::quiesce() noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->quiesce();
}

core::Status MetricProvider::startup_status() const noexcept {
    if (impl_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    return impl_->startup_status();
}

const nexigen::runtime::ThreadApplyReport& MetricProvider::worker_thread_report() const noexcept {
    return impl_->worker_report();
}

std::string MetricProvider::to_string() const {
    if (impl_ == nullptr) {
        return "MetricProvider(uninitialized)";
    }
    return impl_->to_string();
}

} // namespace nexigen::metrics
