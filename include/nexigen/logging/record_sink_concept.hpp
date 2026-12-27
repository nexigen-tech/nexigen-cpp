// nexigen::logging — the consumer-sink contract (change unify-core-concepts;
// spec logging/multi-producer "Consumer sink contract").
//
// The asynchronous worker used to duck-type its sink. It now constrains the
// type with the shared lifecycle concept, using the record type the producer
// carries.
#pragma once

#include <nexigen/core/concepts/logger_concept.hpp>

namespace nexigen::logging::detail {

/// @brief Consumer sink accepted by `AsyncWorker`.
///
/// A model type satisfies `core::concepts::LifecycleSink` over the producer's
/// record type: `start`, `on_event`, `flush`, and `stop`. It MAY additionally
/// expose `on_batch_end() noexcept`: the worker calls it after every non-empty
/// bounded batch and after the shutdown drain, so a sink can amortize
/// per-record work (coalesced writes/notifications) at the batch boundary. The
/// hook stays optional — the record surface is unchanged for sinks without it.
///
/// @tparam S Sink type under test.
/// @tparam Record Record type delivered by the worker.
/// @note Spec `logging/multi-producer`, requirement "Consumer sink contract".
template <class S, class Record>
concept RecordSink = core::concepts::LifecycleSink<S, Record>;

} // namespace nexigen::logging::detail
