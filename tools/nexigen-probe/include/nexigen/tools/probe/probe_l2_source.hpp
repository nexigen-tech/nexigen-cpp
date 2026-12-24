// nexigen::tools::probe — common L2 sampling loop, gap and counter-reset state.
#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>

#include <nexigen/core/result.hpp>
#include <nexigen/tools/probe/protocol/probe_gap_marker.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_capabilities.hpp"
#include "nexigen/tools/probe/probe_health.hpp"
#include "nexigen/tools/probe/probe_placement.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"
#include "nexigen/tools/probe/probe_sample_event.hpp"
#include "nexigen/tools/probe/probe_sample_ring.hpp"

namespace nexigen::tools::probe {

/// @brief Emit one sample event into bounded storage without allocation.
using ProbeSampleEmitter = void (*)(void* context, const ProbeSampleEvent& event) noexcept;

/// @brief Default emitter writing into a `ProbeSampleRing`.
/// @param context Pointer to emitter context.
/// @param event Event to emit.
void probe_emit_to_ring(void* context, const ProbeSampleEvent& event) noexcept;

/// @brief Ring emitter context.
struct ProbeRingEmitterContext {
    ProbeSampleRing* ring = nullptr;       ///< Destination ring.
    ProbeHealthRegistry* health = nullptr; ///< Health registry for drop counters.
    protocol::ProbeSourceKind source = protocol::ProbeSourceKind::Pmu; ///< Source kind.
};

/// @brief Tick callback of one collector (noexcept, allocation-free).
using ProbeSourceTickFn = nexigen::core::Status (*)(void* state, ProbePlatform& platform,
                                                    std::int64_t t_mono_ns, std::uint64_t t_utc_ns,
                                                    bool utc_valid, std::uint64_t& sequence,
                                                    ProbeSampleEmitter emit,
                                                    void* emit_context) noexcept;

/// @brief Common source loop configuration and ownership.
struct ProbeSourceLoopContext {
    ProbePlatform* platform = nullptr;                 ///< Read-only syscall facade.
    ProbePlacementConfig placement{};                  ///< Placement configuration.
    ProbeSourceConfig source_config{};                 ///< Source ring/enable config.
    ProbeThreadRole role = ProbeThreadRole::SourcePmu; ///< Role applied before loop body.
    protocol::ProbeSourceKind source = protocol::ProbeSourceKind::Pmu; ///< Source kind.
    std::string_view thread_name{"probe-src"};                         ///< Thread name.
    std::uint32_t sampling_interval_ms = 1000;                         ///< Sampling cadence.
    std::atomic<bool>* stop = nullptr;                                 ///< Shutdown flag.
    ProbeSampleRing* ring = nullptr;                                   ///< Preallocated ring.
    ProbeHealthRegistry* health = nullptr;                             ///< Health registry.
    protocol::ProbePlacementStatus placement_status{};                 ///< Updated placement masks.
    std::atomic<std::uint8_t>* startup_result = nullptr; ///< 0 pending, 1 ok, 2 failed.
};

/// @brief Run the common drift-corrected sampling loop for one source.
///
/// Applies the role `ThreadSpec` before any tick body, updates placement/health
/// status, and stops after the current tick when `stop` is set.
/// @param context Loop configuration/ownership.
/// @param state Collector state passed to `tick`.
/// @param tick Collector tick callback.
/// @return `Ok` after clean stop, or a required placement failure.
[[nodiscard]] nexigen::core::Status run_probe_source_loop(ProbeSourceLoopContext& context,
                                                          void* state,
                                                          ProbeSourceTickFn tick) noexcept;

/// @brief Counter delta classification.
enum class ProbeCounterDeltaKind : std::uint8_t {
    First, ///< First baseline; delta is zero.
    Value, ///< Normal non-negative delta.
    Reset  ///< Counter decreased; baseline restarted, reset gap required.
};

/// @brief Update a monotonic counter baseline without negative/wrapped deltas.
/// @param previous Stored previous raw counter.
/// @param has_previous Whether a baseline exists.
/// @param current Current raw counter.
/// @param delta Receives non-negative delta (current baseline on reset).
/// @return Delta classification.
inline ProbeCounterDeltaKind probe_update_counter(std::uint64_t& previous, bool& has_previous,
                                                  std::uint64_t current,
                                                  std::uint64_t& delta) noexcept {
    if (!has_previous) {
        previous = current;
        has_previous = true;
        delta = 0;
        return ProbeCounterDeltaKind::First;
    }
    if (current < previous) {
        previous = current;
        delta = current;
        return ProbeCounterDeltaKind::Reset;
    }
    delta = current - previous;
    previous = current;
    return ProbeCounterDeltaKind::Value;
}

/// @brief Build a gap marker from a loss interval.
/// @param start_mono_ns Loss start timestamp.
/// @param end_mono_ns Loss end timestamp.
/// @param lost_count Lost samples.
/// @param reason Gap reason.
/// @return Gap marker.
[[nodiscard]] constexpr protocol::ProbeGapMarker
probe_make_gap(std::int64_t start_mono_ns, std::int64_t end_mono_ns, std::uint64_t lost_count,
               protocol::ProbeGapReason reason) noexcept {
    protocol::ProbeGapMarker marker{};
    marker.start_mono_ns = start_mono_ns;
    marker.end_mono_ns = end_mono_ns;
    marker.lost_count = lost_count;
    marker.reason = reason;
    return marker;
}

/// @brief Copy text into a fixed protocol label buffer (always NUL terminated).
/// @param destination Destination fixed buffer.
/// @param text Source text.
template <std::size_t N>
void probe_set_label(char (&destination)[N], std::string_view text) noexcept {
    for (std::size_t i = 0; i < N; ++i)
        destination[i] = '\0';
    const std::size_t take = text.size() < N - 1 ? text.size() : N - 1;
    for (std::size_t i = 0; i < take; ++i)
        destination[i] = text[i];
}

/// @brief Build a sample event with labels and flags.
/// @param labels Complete labels.
/// @param t_mono_ns Monotonic timestamp.
/// @param t_utc_ns UTC timestamp.
/// @param utc_valid Whether UTC is valid.
/// @param value Value.
/// @param flags Event flags.
/// @param metric_class Collector-defined metric class.
/// @return Filled event.
[[nodiscard]] inline ProbeSampleEvent probe_make_sample(const protocol::ProbeSeriesLabels& labels,
                                                        std::int64_t t_mono_ns,
                                                        std::uint64_t t_utc_ns, bool utc_valid,
                                                        double value, std::uint8_t flags,
                                                        std::uint8_t metric_class) noexcept {
    ProbeSampleEvent event{};
    event.t_mono_ns = t_mono_ns;
    event.t_utc_ns = utc_valid ? t_utc_ns : 0;
    event.value = value;
    event.labels = labels;
    event.flags = static_cast<std::uint8_t>(flags | (utc_valid ? probe_sample_flag_utc_valid : 0U));
    event.metric_class = metric_class;
    return event;
}

} // namespace nexigen::tools::probe
