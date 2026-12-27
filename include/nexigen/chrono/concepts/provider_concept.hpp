// nexigen::chrono — the clock authority contract (change
// add-clock-authority-core; spec chrono/provider).
//
// The program's sole time authority: it issues per-source stampers (hot path
// stays on the issued instrument), samples the signed UTC offset for cold-path
// conversion, and delivers UTC-offset snapshots to a bound sink only when
// triggered. One thin provider type serves both daemon and manual modes.
#pragma once

#include <concepts>
#include <cstdint>
#include <string>

#include <nexigen/core/error_code.hpp>
#include <nexigen/chrono/snapshot.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/concepts/logger_concept.hpp>
#include <nexigen/core/result.hpp>

// nexigen::chrono — chrono-local worker logger concept (change
// add-chrono-clock-service; spec chrono/worker). Unified onto
// core::concepts::LevelLogger by change unify-core-concepts.

namespace nexigen::chrono::concepts {

/// @brief The worker-side logger contract: one noexcept level/message call.
///
/// An alias of `core::concepts::LevelLogger`, so a worker can accept a logger
/// without depending on the logging module.
///
/// @tparam T Candidate logger type.
/// @note Spec `chrono/worker`, requirement "Worker logger binding".
template <class T>
concept Logger = core::concepts::LevelLogger<T>;

} // namespace nexigen::chrono::concepts

// nexigen::chrono — the sink contract (change add-chrono-clock-service;
// spec chrono/chrono-sink; unified onto core concepts by change
// unify-core-concepts).
//
// A sink receives UTC-offset snapshots and can be flushed on demand. Both
// operations are noexcept and allocation-free: the sink is a cold-path
// consumer (background worker thread or an explicit snapshot_now caller),
// but it still must never take a lock or grow a container on the worker's
// runtime loop (mandate 4).

namespace nexigen::chrono::concepts {

/// @brief A chrono sink: snapshot delivery plus flush, no virtual dispatch required.
///
/// Satisfied by `NullSink`, `ConsoleSink`, `JsonFileSink`, and any
/// `CompositeSink` over them. The shape is the shared
/// `core::concepts::Sink<T, Snapshot>`.
///
/// @tparam T Candidate sink type; it must expose `on_event(const Snapshot&)`
///         and `flush()`, each returning `core::Status`.
/// @note Spec `chrono/chrono-sink`, requirement "Chrono sink concept";
///       spec `core/sink-concepts`, requirement "Sink delivery contract".
template <class T>
concept Sink = core::concepts::Sink<T, Snapshot>;

} // namespace nexigen::chrono::concepts

// nexigen::chrono — the per-source stamper contract (change
// add-clock-authority-core; spec chrono/provider "Stamper concept and
// issuance").
//
// A stamper is the single producer-owned source of hot-path monotonic stamps:
// sample() is noexcept and allocation-free, so producers call it directly in
// their enqueue path without touching the provider.

namespace nexigen::chrono::concepts {

/// @brief A per-source monotonic stamp source: exactly one noexcept `sample()`.
///
/// The single producer-owned instrument producers call directly in their
/// enqueue path. `sample()` must be allocation-free, lock-free, and free of
/// wall-clock reads; the returned series is non-decreasing per source object.
///
/// @tparam S Candidate stamp source type; it must expose
///         `sample() noexcept -> Timestamp`.
/// @note Spec `chrono/provider`, requirement "Stamper concept and issuance";
///       spec `chrono/stamp-source`, requirement "Calibrated monotonic stamp
///       source".
template <class S>
concept Stamper = requires(S& s) {
    { s.sample() } noexcept -> std::same_as<Timestamp>;
};

} // namespace nexigen::chrono::concepts

namespace nexigen::chrono::concepts {

/// @brief A threadless clock authority: issue calibrated stampers, sample UTC, deliver on demand.
///
/// Satisfied by `nexigen::chrono::Provider`. The concept fixes the whole cold
/// surface: a nested `Stamper` satisfying `concepts::Stamper`, an issuing
/// `acquire()` on the cold path, the signed UTC offset and current UTC instant,
/// manual snapshot delivery, sink flush, and a diagnostic `to_string()`. Only
/// `to_string()` may allocate; every other operation is `noexcept` and stays
/// off producer hot paths.
///
/// @tparam P Candidate authority type; its `Stamper` must itself satisfy
///         `concepts::Stamper` and `acquire()` must return a `Stamper*` arm.
/// @note Spec `chrono/provider`, requirement "Stamper concept and issuance";
///       requirement "UTC offset authority"; requirement "Manual snapshot
///       delivery".
template <class P>
concept Provider = requires(P& p) {
    typename P::Stamper;
    requires Stamper<typename P::Stamper>;
    { p.acquire() } noexcept -> std::same_as<core::Result<typename P::Stamper*>>;
    { p.utc_offset() } noexcept -> std::same_as<std::int64_t>;
    { p.utc_now_ns() } noexcept -> std::same_as<std::int64_t>;
    { p.snapshot_now() } noexcept -> std::same_as<core::Status>;
    { p.flush() } noexcept -> std::same_as<core::Status>;
    { p.to_string() } -> std::same_as<std::string>;
};

} // namespace nexigen::chrono::concepts
