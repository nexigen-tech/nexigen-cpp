# Spec Delta

## MODIFIED Requirements

### Requirement: Policy enum catalogue

The vocabulary SHALL keep four scoped enums with `std::uint8_t` underlying type:
`ConcurrencyPolicy` (`SingleThreaded`, `MultiThreaded`), `AccessPolicy` (`Readable`,
`WriteOnly`), `ResetPolicy` (`Cumulative`, `ResetOnRead`), `MetricKind` (`Counter`,
`Gauge`, `DescriptiveStatistics`, `ExplicitHistogram`, `ExponentialHistogram`, `State`).
`ConcurrencyPolicy` SHALL be owned by `nexigen::core` so non-metrics consumers need no
metrics header; `nexigen::metrics` re-exports it. Values are append-only.

#### Scenario: Enumerator sets are complete

- **WHEN** each policy enum type is inspected at compile time
- **THEN** it contains exactly the enumerators listed above, in that order, with
  consecutive values starting at zero

#### Scenario: Enums are distinct and byte-sized

- **WHEN** the four types are compared and sized in a constant expression
- **THEN** no two types are the same type, each has underlying type
  `std::uint8_t`, and `sizeof` each is `1`

#### Scenario: Concurrency policy is available from core and metrics

- **WHEN** `nexigen::core::ConcurrencyPolicy` and
  `nexigen::metrics::ConcurrencyPolicy` are compared in a constant expression
- **THEN** they are the same type, and both namespaces resolve the same
  `SingleThreaded`/`MultiThreaded` enumerators, `to_string`, `from_string`,
  JSON adapters, and formatter
