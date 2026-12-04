# Spec Delta

## ADDED Requirements

### Requirement: Decomposed tracer start path preserves hot-path latency

`Tracer::start_span` SHALL remain a single inline, allocation-free, lock-free function that returns the `ScopedSpan` guard as a prvalue (guaranteed copy elision). Helpers extracted from it SHALL be `inline` and `noexcept`, and SHALL NOT add heap allocation, locking, or virtual dispatch on the span-start path.

#### Scenario: Start-span latency benchmarks are unchanged

- **WHEN** the existing start-span latency benchmarks run after the decomposition
- **THEN** the gate time of `start_span` is unchanged within measurement noise

### Requirement: Complexity of decomposed functions stays within the project target

Every function introduced or modified by this refactor SHALL have cyclomatic complexity ≤ 12 as measured by lizard over `include/nexigen/tracing/tracer.hpp`.

#### Scenario: Post-refactor lizard report

- **WHEN** lizard is run over `include/nexigen/tracing/tracer.hpp`
- **THEN** no function in the file exceeds complexity 12
