# Proposal

## Why

`Producer::bind_meter` and `LoggerCore::bind_meter` describe themselves as
"Bind or replace the producer's meter", which suggests re-binding is a
supported, cheap operation. It is not: `Meter::create_counter` placement-news
each counter into a slot owned by the metric provider (registered with a
`destroy_instrument` deleter and freed only at `~MetricProvider`), and there is
no public release API. A second bind with a real meter therefore creates a fresh
counter set and orphans the previous one in the provider's pool. The contract
should say so instead of implying replaceability.

## What Changes

- Add a doc note to `detail::Producer::bind_meter` (producer.hpp) stating the
  binding is effectively one-shot: re-binding a real meter creates new counters
  and leaves the previous set orphaned (owned by the provider for its lifetime).
- Add the same note to `detail::LoggerCore::bind_meter` (logger_core.hpp).

No behavior, signature, or spec change — documentation only.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None.

Documentation-only change: opts out of specs (`skip_specs: true`).

## Impact

- **Code:** two doc comments (`producer.hpp`, `logger_core.hpp`).
- **Performance/latency/memory:** none.
- **APIs:** none.
- **Dependencies:** none.
