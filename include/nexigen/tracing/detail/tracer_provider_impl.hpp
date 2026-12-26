/// @file
/// @brief Definitions-support header for `TracerProvider`.
///
/// Defines the out-of-line cold-path member functions declared in
/// `nexigen/tracing/tracer_provider.hpp`: the hidden constructor,
/// `initialize`, delivery/diagnostics bookkeeping, destructor, `get_tracer`,
/// the consumer loop and flush handshake, and `to_string`. A translation unit
/// that instantiates non-default `TracerProvider<ShardCapacity, MaxThreads>`
/// parameters includes this installed support header; default-parameter
/// consumers keep using `nexigen/tracing/tracer_provider.hpp` and link
/// against the explicit instantiation in `src/tracing/provider.cpp`.
///
/// @note COM-free and installed in both COM modes; not public API.
/// @note Spec `tracing/tracer-provider`, requirement "Provider serialization
///       surfaces" (ADR 0090).
#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include <nexigen/tracing/tracer_provider.hpp>

namespace nexigen::tracing {

// --- out-of-line cold members (definitions; provider.cpp explicitly
// instantiates the default parameters). --------------------------------------

namespace detail {

/// @brief Validate a raw provider config or fall back to validated defaults.
///
/// Raw overloads keep their historical `noexcept` signature: a valid config is
/// forwarded unchanged into the validated constructor, while an invalid one
/// degrades to the valid default configuration instead of exposing a partially
/// validated value or terminating.
[[nodiscard]] inline ValidatedTracerProviderConfig
validated_provider_config_or_default(const TracerProviderConfig& config) noexcept {
    if (const core::Result<ValidatedTracerProviderConfig> validated =
            make_validated_tracer_provider_config(config);
        validated) {
        return *validated;
    }
    const core::Result<ValidatedTracerProviderConfig> defaults =
        make_validated_tracer_provider_config(TracerProviderConfig{});
    return *defaults;
}

} // namespace detail

template <std::size_t ShardCapacity, std::size_t MaxThreads>
TracerProvider<ShardCapacity, MaxThreads>::TracerProvider(
    const TracerProviderConfig& config, detail::SinkBinding binding,
    core::DiagnosticBinding diagnostics) noexcept
    : TracerProvider(detail::validated_provider_config_or_default(config), binding, diagnostics) {}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
TracerProvider<ShardCapacity, MaxThreads>::TracerProvider(
    const ValidatedTracerProviderConfig& config, detail::SinkBinding binding,
    core::DiagnosticBinding diagnostics) noexcept
    : binding_(binding), diagnostics_(diagnostics) {
    config_.background_cpus = config.background_cpus();
    config_.max_tracers = config.max_tracers();
    config_.max_spans_per_window = config.max_spans_per_window();
    config_.window_ns = config.window_ns();
    config_.worker_poll_interval_us = config.worker_poll_interval_us();
    policy_.enabled = config.max_spans_per_window() != 0ULL && config.window_ns() != 0ULL;
    policy_.max_spans_per_window = config.max_spans_per_window();
    policy_.window_ns = config.window_ns();
    tracer_limit_ = config.max_tracers() < tracer_pool_capacity
                        ? static_cast<std::size_t>(config.max_tracers())
                        : tracer_pool_capacity;
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status TracerProvider<ShardCapacity, MaxThreads>::initialize() noexcept {
    if (sealed_.load(std::memory_order_acquire) || !alive_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (worker_.joinable()) {
        if (!consuming_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::SystemError); // consumer died
        }
        return {}; // idempotent: already initialized
    }
    nexigen::runtime::ThreadSpec worker_spec{};
    worker_spec.set_cpus(config_.background_cpus);
    core::Status status{};
    for (auto& stamp : stamps_) {
        status = stamp.calibrate();
        if (!status) {
            break;
        }
    }
    if (status) {
        status = worker_.start(worker_spec, Body{this}, worker_stack_size);
    }
    if (status) {
        consuming_.store(true, std::memory_order_release);
        emit_started();
    } else {
        consuming_.store(false, std::memory_order_release);
        update_delivery_status(status);
    }
    return status;
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::emit_started() noexcept {
    if (diagnostics_.on_event == nullptr || sealed_.load(std::memory_order_acquire)) {
        return;
    }
    const core::DiagnosticEvent event{core::DiagnosticSource::Tracing,
                                      core::DiagnosticKind::Started, core::ErrorCode::Ok};
    diagnostics_.on_event(diagnostics_.self, event);
    last_reported_error_.store(0, std::memory_order_release);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::report_transition(
    std::uint8_t status_code) noexcept {
    if (diagnostics_.on_event == nullptr || sealed_.load(std::memory_order_acquire)) {
        return;
    }
    const std::uint8_t previous =
        last_reported_error_.exchange(status_code, std::memory_order_acq_rel);
    if (previous == status_code) {
        return;
    }
    core::DiagnosticEvent event{core::DiagnosticSource::Tracing, core::DiagnosticKind::Recovered,
                                core::ErrorCode::Ok};
    if (status_code != 0U) {
        event.kind = core::DiagnosticKind::Degraded;
        event.error = static_cast<core::ErrorCode>(status_code - 1U);
    }
    diagnostics_.on_event(diagnostics_.self, event);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::update_delivery_status(
    core::Status status) noexcept {
    const std::uint8_t code = status ? 0U : static_cast<std::uint8_t>(status.error()) + 1U;
    last_delivery_error_.store(code, std::memory_order_relaxed);
    report_transition(code);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status TracerProvider<ShardCapacity, MaxThreads>::delivery_status() const noexcept {
    const std::uint8_t code = last_delivery_error_.load(std::memory_order_acquire);
    if (code == 0U) {
        return {};
    }
    return std::unexpected(static_cast<core::ErrorCode>(code - 1U));
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status TracerProvider<ShardCapacity, MaxThreads>::bind_diagnostics(
    core::DiagnosticBinding binding) noexcept {
    if (sealed_.load(std::memory_order_acquire) || worker_.joinable()) {
        return std::unexpected(core::ErrorCode::Conflict);
    }
    diagnostics_ = binding;
    // Configuration mode: no state has been produced yet. `initialize()` emits
    // `Started` once the consumer exists; a failed initialize emits `Degraded`.
    last_reported_error_.store(last_delivery_error_.load(std::memory_order_acquire),
                               std::memory_order_release);
    return {};
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
TracerProvider<ShardCapacity, MaxThreads>::~TracerProvider() {
    if (!sealed_.load(std::memory_order_relaxed) && worker_.joinable()) {
        // consume_loop's shutdown path drains every accepted record, then
        // publishes + stops the sink, all while this object is still whole
        // (the worker member is declared last and joins before the pool dies).
        worker_.stop();
    } else if (!sealed_.load(std::memory_order_relaxed) && binding_.on_event != nullptr) {
        // Never initialized: no worker ever touched the sink — drain inline
        // on the destroying thread so accepted records are not lost (no
        // concurrent consumer exists by construction).
        static_cast<void>(binding_.start != nullptr ? binding_.start(binding_.self)
                                                    : core::Status{});
        Record record{};
        while (pop(record)) {
            static_cast<void>(binding_.on_event(binding_.self, record));
        }
        static_cast<void>(binding_.flush != nullptr ? binding_.flush(binding_.self)
                                                    : core::Status{});
        if (binding_.stop != nullptr) {
            binding_.stop(binding_.self);
        }
    }
    alive_.store(false, std::memory_order_release);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Result<Tracer<ShardCapacity, MaxThreads>*>
TracerProvider<ShardCapacity, MaxThreads>::get_tracer(std::string_view scope_name) {
    if (sealed_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (!alive_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (scope_name.size() > SpanRecord::name_capacity) {
        return std::unexpected(core::ErrorCode::InvalidArgument); // bounded slot storage
    }
    const std::lock_guard<std::mutex> lock(tracer_mutex_);
    for (std::size_t i = 0; i < tracer_limit_; ++i) {
        auto* const slot =
            reinterpret_cast<TracerSlot*>(tracer_storage_.data() + i * tracer_slot_stride);
        if (slot->occupied && std::string_view(slot->name) == scope_name) {
            return reinterpret_cast<Tracer<ShardCapacity, MaxThreads>*>(
                reinterpret_cast<std::byte*>(slot) + tracer_offset);
        }
    }
    for (std::size_t i = 0; i < tracer_limit_; ++i) {
        auto* const slot =
            reinterpret_cast<TracerSlot*>(tracer_storage_.data() + i * tracer_slot_stride);
        if (!slot->occupied) {
            for (std::size_t c = 0; c < scope_name.size(); ++c) {
                slot->name[c] = scope_name[c];
            }
            slot->name[scope_name.size()] = '\0';
            slot->occupied = true;
            auto* const tracer = new (reinterpret_cast<std::byte*>(slot) + tracer_offset)
                Tracer<ShardCapacity, MaxThreads>(this, slot->name);
            return tracer;
        }
    }
    return std::unexpected(core::ErrorCode::BufferFull);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
std::size_t TracerProvider<ShardCapacity, MaxThreads>::deliver_batch(Record& out) noexcept {
    std::size_t delivered = 0;
    while (delivered < 64 && pop(out)) { // bounded batch
        if (binding_.on_event != nullptr) {
            // Delivery failures never stop the drain: the consumer keeps
            // serving every shard. Failures are retained for `delivery_status()`
            // and reported once per transition; success is confirmed by the
            // flush barrier so a single bad record does not flap the state.
            const core::Status status = binding_.on_event(binding_.self, out);
            if (!status) {
                update_delivery_status(status);
            }
        }
        ++delivered;
    }
    return delivered;
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::answer_flush() noexcept {
    const std::uint64_t request = flush_.requested.load(std::memory_order_acquire);
    if (request > flush_.drained.load(std::memory_order_relaxed)) {
        publish_sync(request);
    }
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::shutdown_drain(Record& out) noexcept {
    // Drain what is still queued, synchronize once, publish, then stop the
    // sink (spec "Destruction does not lose accepted records").
    while (pop(out)) {
        if (binding_.on_event != nullptr) {
            static_cast<void>(binding_.on_event(binding_.self, out));
        }
    }
    publish_sync(flush_.requested.load(std::memory_order_relaxed));
    if (binding_.stop != nullptr) {
        binding_.stop(binding_.self);
    }
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::consume_loop(std::stop_token stop) noexcept {
    // Idle policy shared with the logging consumer (runtime/worker_tuning.hpp).
    const nexigen::runtime::WorkerTuning tuning{.poll_interval_us =
                                                    config_.worker_poll_interval_us};
    const std::uint64_t poll_max_us =
        nexigen::runtime::WorkerTuning::clamp_poll_us(tuning.poll_interval_us);
    nexigen::runtime::WorkerTuning::apply_timer_slack(poll_max_us);

    Record record{};
    std::uint64_t idle = 0;
    while (!stop.stop_requested()) {
        if (deliver_batch(record) != 0) {
            idle = 0;
            continue;
        }
        // Momentarily empty: answer any flush request before going idle.
        answer_flush();
        if (++idle <= tuning.spin_budget) {
            continue;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(
            nexigen::runtime::WorkerTuning::backoff_us(idle - tuning.spin_budget, poll_max_us)));
    }

    shutdown_drain(record);
    consuming_.store(false, std::memory_order_release);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
void TracerProvider<ShardCapacity, MaxThreads>::publish_sync(std::uint64_t sequence) noexcept {
    core::Status sync{};
    if (binding_.flush != nullptr) {
        sync = binding_.flush(binding_.self);
    }
    flush_.sync_error.store(
        sync ? std::uint8_t{0}
             : static_cast<std::uint8_t>(static_cast<std::uint8_t>(sync.error()) + 1U),
        std::memory_order_relaxed);
    flush_.drained.store(sequence, std::memory_order_release);
    update_delivery_status(sync);
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status TracerProvider<ShardCapacity, MaxThreads>::flush() noexcept {
    if (sealed_.load(std::memory_order_acquire)) {
        return std::unexpected(core::ErrorCode::NotInitialized);
    }
    if (!worker_.joinable()) {
        return std::unexpected(core::ErrorCode::NotInitialized); // not initialized
    }
    const std::uint64_t sequence = flush_.requested.fetch_add(1U, std::memory_order_release) + 1U;
    for (std::uint64_t spins = 0; flush_.drained.load(std::memory_order_acquire) < sequence;
         ++spins) {
        if (!consuming_.load(std::memory_order_acquire)) {
            return std::unexpected(core::ErrorCode::SystemError); // consumer gone
        }
        if (spins >= 50'000) { // worker gone/stuck: escape hatch (~10 s)
            return std::unexpected(core::ErrorCode::SystemError);
        }
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    const std::uint8_t error = flush_.sync_error.load(std::memory_order_acquire);
    if (error != 0U) {
        return std::unexpected(static_cast<core::ErrorCode>(error - 1U));
    }
    return {};
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
core::Status TracerProvider<ShardCapacity, MaxThreads>::quiesce() noexcept {
    if (sealed_.load(std::memory_order_acquire)) {
        return {};
    }

    core::Status first{};
    if (worker_.joinable()) {
        // Barrier while the consumer is alive: every span accepted before this
        // call becomes sink-durable. The join then drains whatever raced the
        // barrier and stops the sink exactly once.
        first = flush();
        worker_.stop();
    }

    // Report the terminal transition while the provider can still emit, then
    // seal. Destruction performs no further I/O or diagnostics.
    if (diagnostics_.on_event != nullptr) {
        const core::DiagnosticEvent event{core::DiagnosticSource::Tracing,
                                          core::DiagnosticKind::Quiesced, core::ErrorCode::Ok};
        diagnostics_.on_event(diagnostics_.self, event);
    }
    // Seal even on a flush failure: destruction must not retry the drain.
    sealed_.store(true, std::memory_order_release);
    alive_.store(false, std::memory_order_release);
    return first;
}

template <std::size_t ShardCapacity, std::size_t MaxThreads>
std::string TracerProvider<ShardCapacity, MaxThreads>::to_string() const {
    std::string out = "TracerProvider(shard_capacity=";
    out += std::to_string(ShardCapacity);
    out += ", max_threads=" + std::to_string(MaxThreads);
    out += ", background_cpus=" + config_.background_cpus.to_string();
    out += ", worker_poll_interval_us=" + std::to_string(config_.worker_poll_interval_us);
    out += ", tracer_limit=" + std::to_string(tracer_limit_);
    out += ", enabled=" + std::string(is_enabled() ? "true" : "false");
    out += ", sampling=" + std::string(tracing::to_string(sampling()));
    out += ", worker_started=" + std::string(worker_started() ? "true" : "false");
    out += ", dropped=" + dropped().to_string();
    out += ")";
    return out;
}

} // namespace nexigen::tracing
