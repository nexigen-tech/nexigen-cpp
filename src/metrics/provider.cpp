// nexigen::metrics — provider implementation: registry allocation, meter
// lookup, harvesting and the background worker (design D6/D14). See
// metric_provider.hpp for the contract.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <optional>

#include <array>

#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/metrics/detail/affinity.hpp>
#include <nexigen/metrics/detail/change_detection.hpp>
#include <nexigen/metrics/detail/layout.hpp>
#include <nexigen/metrics/metric_provider.hpp>

namespace nexigen::metrics {
namespace {

/// @brief Per-kind registry descriptor: object budget and configured capacity.
///
/// One row per `MetricKind`, indexed by the enum value, so the object size and
/// the configuration field can never drift into different orders.
struct KindInfo {
    std::size_t object_size{0};
    std::uint32_t MetricProviderConfig::*capacity{nullptr};
};

/// @brief The single kind descriptor table, in `MetricKind` enum order.
constexpr std::array<KindInfo, metric_kind_count> kKindInfo{{
    {detail::max_counter_size, &MetricProviderConfig::max_counters},
    {detail::max_gauge_size, &MetricProviderConfig::max_gauges},
    {detail::max_statistics_size, &MetricProviderConfig::max_statistics},
    {detail::max_explicit_histogram_size, &MetricProviderConfig::max_explicit_histograms},
    {detail::max_exponential_histogram_size, &MetricProviderConfig::max_exponential_histograms},
    {detail::max_state_size, &MetricProviderConfig::max_states},
}};
static_assert(kKindInfo.size() == metric_kind_count,
              "the kind descriptor table must cover every MetricKind");

/// @brief Aligned registry block bytes for the given per-kind capacities.
///
/// Shared by `MetricProviderConfig::validate()` and the provider constructor so
/// the validation and the allocation can never disagree.
///
/// @param capacities Per-kind capacities in enum order.
/// @param record_capacity Total harvest record count.
/// @param max_meters Meter capacity.
/// @return Aligned byte count (fits `std::uint64_t` for every accepted config).
std::uint64_t layout_bytes(const std::array<std::uint32_t, metric_kind_count>& capacities,
                           std::uint64_t record_capacity, std::uint32_t max_meters) noexcept {
    std::uint64_t total = 0U;
    for (std::size_t i = 0; i < metric_kind_count; ++i) {
        const std::size_t capacity = static_cast<std::size_t>(capacities[i]);
        total += detail::align_up(capacity * sizeof(detail::SlotMeta));
        total += detail::align_up(capacity * kKindInfo[i].object_size);
    }
    total += detail::align_up(static_cast<std::size_t>(max_meters) * sizeof(Meter*));
    total += detail::align_up(static_cast<std::size_t>(max_meters) * detail::max_meter_size);
    total += detail::align_up(static_cast<std::size_t>(record_capacity) * sizeof(MetricRecord));
    total += detail::align_up(static_cast<std::size_t>(record_capacity) * sizeof(std::uint32_t));
    return total;
}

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

std::uint64_t registry_block_bytes(const MetricProviderConfig& config) noexcept {
    std::array<std::uint32_t, metric_kind_count> capacities{};
    std::uint64_t records = 0U;
    for (std::size_t i = 0; i < metric_kind_count; ++i) {
        capacities[i] = config.*(kKindInfo[i].capacity);
        records += capacities[i];
    }
    return layout_bytes(capacities, records, config.max_meters);
}

} // namespace detail

std::size_t MetricProvider::kind_index(MetricKind kind) noexcept {
    return static_cast<std::size_t>(kind);
}

std::size_t MetricProvider::kind_object_size(MetricKind kind) noexcept {
    const std::size_t index = static_cast<std::size_t>(kind);
    return index < metric_kind_count ? kKindInfo[index].object_size : 0U;
}

bool MetricProvider::compute_layout(const MetricProviderConfig& config,
                                    std::array<std::uint32_t, metric_kind_count>& capacities,
                                    std::size_t& total, std::uint32_t& record_capacity) noexcept {
    std::uint64_t record_total = 0U;
    for (std::size_t i = 0; i < metric_kind_count; ++i) {
        capacities[i] = config.*(kKindInfo[i].capacity);
        record_total += capacities[i];
    }
    if (record_total > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    record_capacity = static_cast<std::uint32_t>(record_total);
    const std::uint64_t bytes = layout_bytes(capacities, record_total, config.max_meters);
    if (bytes > detail::max_registry_block_bytes ||
        bytes > std::numeric_limits<std::size_t>::max()) {
        return false;
    }
    total = static_cast<std::size_t>(bytes);
    return true;
}

MetricProvider::MetricProvider(const MetricProviderConfig& config,
                               core::SinkBinding<MetricBatchSnapshot> binding,
                               core::DiagnosticBinding diagnostics)
    : config_(config), binding_(binding), diagnostics_(diagnostics) {
    if (!config_.publish_unchanged) {
        detail::change_detection_active.store(true, std::memory_order_relaxed);
    }
    const core::Status config_status = config_.validate();
    if (!config_status) {
        startup_error_.store(config_status.error(), std::memory_order_relaxed);
        return;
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
        const std::size_t arena_bytes = detail::align_up(
            static_cast<std::size_t>(capacities[i]) * kind_object_size(static_cast<MetricKind>(i)));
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
    const std::size_t meter_table_bytes =
        detail::align_up(static_cast<std::size_t>(config_.max_meters) * sizeof(Meter*));
    meters_ = reinterpret_cast<Meter**>(block_ + offset);
    std::memset(static_cast<void*>(meters_), 0, meter_table_bytes);
    meter_capacity_ = config_.max_meters;
    offset += meter_table_bytes;
    meter_arena_ = block_ + offset;
    meter_arena_size_ =
        detail::align_up(static_cast<std::size_t>(config_.max_meters) * detail::max_meter_size);
    meter_used_ = 0;
    offset += meter_arena_size_;
    records_ = reinterpret_cast<MetricRecord*>(block_ + offset);
    offset += detail::align_up(static_cast<std::size_t>(record_capacity_) * sizeof(MetricRecord));
    occupied_ = reinterpret_cast<std::uint32_t*>(block_ + offset);
    occupied_count_ = 0;

    const core::Status valid_thread = config_.worker_thread.validate();
    if (!valid_thread) {
        startup_error_.store(valid_thread.error(), std::memory_order_relaxed);
    } else if (config_.collect_interval > std::chrono::nanoseconds{0}) {
        const core::Status started = worker_.start(config_.worker_thread, Body{this});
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

MetricProvider::~MetricProvider() {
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

core::Result<Meter*> MetricProvider::get_meter(std::string_view name, std::string_view version) {
    if (sealed_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (!alive_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (block_ == nullptr) {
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
    std::lock_guard<std::mutex> lock(registry_mutex_);

    // Idempotent lookup: the same name+version returns the same handle; the
    // same name with a different version is a conflict.
    for (std::size_t i = 0; i < meter_capacity_; ++i) {
        Meter* meter = meters_[i];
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

    std::size_t slot = meter_capacity_;
    for (std::size_t i = 0; i < meter_capacity_; ++i) {
        if (meters_[i] == nullptr) {
            slot = i;
            break;
        }
    }
    if (slot == meter_capacity_) {
        return std::unexpected(core::ErrorCode::BufferFull);
    }
    const std::size_t object_bytes = detail::align_up(sizeof(Meter));
    if (meter_used_ + object_bytes > meter_arena_size_) {
        return std::unexpected(core::ErrorCode::BufferFull);
    }
    void* address = meter_arena_ + meter_used_;
    meter_used_ += object_bytes;
    auto* meter = new (address) Meter();
    meter->provider_ = this;
    meter->identity_ = identity;
    meters_[slot] = meter;
    return meter;
}

core::Status MetricProvider::reserve_slot(MetricKind kind, std::size_t object_size,
                                          const MetricIdentity& identity,
                                          ConcurrencyPolicy concurrency, AccessPolicy access,
                                          ResetPolicy reset,
                                          void (*harvest)(void*, MetricRecord&) noexcept,
                                          void (*destroy)(void*) noexcept,
                                          std::uint64_t (*generation)(void*) noexcept,
                                          void*& object_out, SlotMeta*& meta_out) {
    if (!alive_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (block_ == nullptr) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    // An instrument name is unique inside its meter (across kinds too).
    if (has_duplicate(identity, detail::view_name(identity.metric_name))) {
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
    meta_out = meta;
    return {};
}

bool MetricProvider::has_duplicate(const MetricIdentity& meter_identity,
                                   std::string_view name) const noexcept {
    for (const auto& pool : pools_) {
        for (std::uint32_t i = 0; i < pool.slot_max; ++i) {
            const SlotMeta& meta = pool.meta[i];
            if (!meta.occupied) {
                continue;
            }
            if (detail::view_name(meta.identity.meter_name) !=
                    detail::view_name(meter_identity.meter_name) ||
                detail::view_name(meta.identity.meter_version) !=
                    detail::view_name(meter_identity.meter_version)) {
                continue;
            }
            if (detail::view_name(meta.identity.metric_name) == name) {
                return true;
            }
        }
    }
    return false;
}

core::Status MetricProvider::collect_now() noexcept {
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

std::optional<MetricRecord> MetricProvider::find_metric(std::string_view name) noexcept {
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

core::Status MetricProvider::snapshot_locked(MetricBatchSnapshot& batch) noexcept {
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
    const std::optional<std::int64_t> utc =
        chrono::TimeBaseClock::utc_from_canonical(static_cast<std::int64_t>(stamp.nanoseconds()));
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

void MetricProvider::emit_started() noexcept {
    if (diagnostics_.on_event == nullptr || sealed_.load(std::memory_order_acquire)) {
        return;
    }
    const core::DiagnosticEvent event{core::DiagnosticSource::Metrics,
                                      core::DiagnosticKind::Started, core::ErrorCode::Ok};
    diagnostics_.on_event(diagnostics_.self, event);
    last_reported_error_.store(0, std::memory_order_release);
}

void MetricProvider::emit_transition(std::uint8_t status_code) noexcept {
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
    core::DiagnosticEvent event{core::DiagnosticSource::Metrics, core::DiagnosticKind::Recovered,
                                core::ErrorCode::Ok};
    if (status_code != 0) {
        event.kind = core::DiagnosticKind::Degraded;
        event.error = static_cast<core::ErrorCode>(status_code - 1U);
    }
    diagnostics_.on_event(diagnostics_.self, event);
}

void MetricProvider::update_harvest_status(core::Status status) noexcept {
    const std::uint8_t code = status ? 0U : static_cast<std::uint8_t>(status.error()) + 1U;
    last_harvest_error_.store(code, std::memory_order_relaxed);
    emit_transition(code);
}

core::Status MetricProvider::harvest_status() const noexcept {
    const std::uint8_t code = last_harvest_error_.load(std::memory_order_acquire);
    if (code == 0U) {
        return {};
    }
    return std::unexpected(static_cast<core::ErrorCode>(code - 1U));
}

core::Status MetricProvider::bind_diagnostics(core::DiagnosticBinding binding) noexcept {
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

core::Status MetricProvider::flush() noexcept {
    if (sealed_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (binding_.flush == nullptr) {
        return {};
    }
    return binding_.flush(binding_.self);
}

core::Status MetricProvider::quiesce() noexcept {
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

core::Status MetricProvider::startup_status() const noexcept {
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

std::string MetricProvider::to_string() const {
    std::string out =
        "MetricProvider(collect_interval_ns=" + std::to_string(config_.collect_interval.count()) +
        ", worker_thread=" + config_.worker_thread.to_string() +
        ", meters=" + std::to_string(meter_capacity_) +
        ", records=" + std::to_string(record_capacity_) +
        ", block_bytes=" + std::to_string(block_size_) + ")";
    return out;
}

void MetricProvider::harvest_loop(std::stop_token stop) noexcept {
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

} // namespace nexigen::metrics
