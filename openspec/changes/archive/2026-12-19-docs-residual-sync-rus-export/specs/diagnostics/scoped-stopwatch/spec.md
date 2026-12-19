# Spec Delta

## MODIFIED Requirements

### Requirement: RAII scope measurement

`ScopedStopwatch` SHALL be a non-copyable, non-movable RAII guard that samples the start timestamp at construction and, on destruction, computes the scope's elapsed nanoseconds and delivers it exactly once to a caller-provided destination: a `std::uint64_t&`, or a non-throwing callable sink. A supplied `chrono::StampSource*` stamps through that source; null or source-less construction selects the default clock. The whole surface is `noexcept`, zero-allocation, lock-free, atomic-free.

#### Scenario: Out-reference destination receives the elapsed value

- **WHEN** a `ScopedStopwatch` bound to a `std::uint64_t&` covers a scope containing measurable work and returns by scope exit
- **THEN** the reference holds a strictly positive nanosecond value at least as large as the performed work (a fresh guard + work + re-measure stays consistent across repeated scopes)

#### Scenario: Sink destination is invoked exactly once

- **WHEN** a `ScopedStopwatch` bound to a non-throwing sink covers a scope and returns by scope exit
- **THEN** the sink is invoked exactly once with the scope's elapsed nanoseconds (called on destruction, once, and never at construction), and the reporting call itself remains `noexcept`

#### Scenario: Guard is not transferable

- **WHEN** a translation unit attempts to copy or move a `ScopedStopwatch`
- **THEN** compilation fails — the guard owns exactly one destination and one measurement, and there is no legal handoff

### Requirement: Construction overloads and default-clock fallback

`ScopedStopwatch` SHALL be constructible for both destination kinds — a `std::uint64_t&` or a non-throwing sink — each with an optional leading `chrono::StampSource*` source and an optional trailing default budget (`0` meaning none). Constructor clients SHALL be able to combine source + destination + budget; the integer/budget parameters SHALL be distinguishable from the sink type (an integral literal SHALL bind to the integer destination, never to the sink template).

#### Scenario: Source and budget combine with each destination

- **WHEN** guards are constructed with a `StampSource*` plus each destination kind, with and without a default budget
- **THEN** construction compiles cleanly and the guard's measurement uses the injected source, reporting elapsed normally at destruction

#### Scenario: Destination construction is unambiguous

- **WHEN** a `ScopedStopwatch` is constructed with only a `std::uint64_t&` (no further arguments) and with its sink factory only (a non-throwing callable)
- **THEN** each resolves to its clear overload and both behave as the RAII lifecycle specifies

### Requirement: Hot-path and layout guarantees

Guard construction, destruction, and budget queries SHALL complete with at most one clock sample per boundary (one at construction, one at destruction) plus fixed store/register work; no heap allocation, no locks, no atomics at any point. In Release builds, a warm median harness SHALL gate construct + destruct ≤ 20 ns on the calibrated `StampSource` path. The guard SHALL stay a small stack object; destinations are borrowed references/callables, not owned state.

#### Scenario: Guard lifecycle allocates nothing

- **WHEN** allocation counting is armed and repeated scope measurements run with each destination kind
- **THEN** zero heap allocations occur across construction scope/destruction for both destinations

#### Scenario: Release latency gate holds for guard lifecycle

- **WHEN** the Release build's median harness measures construct + destruct around a minimal scope on the calibrated source
- **THEN** the median stays within the 20 ns budget and is above zero (not optimized to nothing)
