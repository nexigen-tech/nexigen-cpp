# Spec Delta

## MODIFIED Requirements

### Requirement: Gauge recording surface

`Gauge<ValueType, ConcurrencyPolicy, AccessPolicy, ResetPolicy>` SHALL support `set`, `add`, and `sub` for `std::int64_t` and `double`. `add` and `sub` SHALL be defined across the full `std::int64_t` range: overflow SHALL wrap in two's complement instead of invoking signed overflow. `SingleThreaded` uses plain storage; `MultiThreaded` uses per-thread shards, and `set` moves the aggregate to the target observed at call time.

#### Scenario: Single-threaded gauge operations are exact

- **WHEN** a single-threaded gauge executes `set(10)`, `add(5)`, and `sub(3)`
- **THEN** the gauge reads `12` for both `std::int64_t` and `double` instantiations

#### Scenario: Multi-threaded gauge changes are exact

- **WHEN** 32 threads each perform one million `add(1)` calls on one `MultiThreaded` gauge
- **THEN** the aggregate is exactly 32 million

#### Scenario: Set establishes the observed aggregate

- **WHEN** a single writer calls `set(42)` on an otherwise idle `MultiThreaded` gauge and the gauge is read
- **THEN** the aggregate equals `42`

#### Scenario: Addition is defined at the upper range edge

- **WHEN** a `std::int64_t` gauge holding `std::numeric_limits<std::int64_t>::max()` executes `add(1)`
- **THEN** the aggregate wraps to `std::numeric_limits<std::int64_t>::min()` with no signed overflow

#### Scenario: Subtraction is defined at the lower range edge

- **WHEN** a `std::int64_t` gauge holding `0` executes `sub(std::numeric_limits<std::int64_t>::min())`
- **THEN** the aggregate wraps to `std::numeric_limits<std::int64_t>::min()` with no signed overflow

#### Scenario: Gauge hot-path latency gate

- **WHEN** the Release latency benchmark executes `set` and `add` on a gauge
- **THEN** the median per-call latency stays at or below the documented Release gate for gauges
