# Spec Delta

## MODIFIED Requirements

### Requirement: Meter and provider headers are declaration surfaces with installed definitions support

`nexigen/metrics/meter.hpp` and `metric_provider.hpp` SHALL be budgeted declaration surfaces. Concrete instrument headers and `Meter` factory template definitions SHALL live in installed `metrics/detail/meter_impl.hpp` (both COM modes, excluded from public `FILE_SET HEADERS`). `Meter` creation SHALL require that header and omission SHALL fail diagnosably. Public APIs, behavior, diagnostics, JSON and zero-allocation creation/harvest SHALL stay unchanged.

#### Scenario: Declaration headers stay lightweight

- **WHEN** the transitive project-include closures of `nexigen/metrics/meter.hpp` and `metric_provider.hpp` are computed
- **THEN** they stay within their recorded budgets and do not include concrete instrument implementations or the JSON parser

#### Scenario: Meter creation uses installed support

- **WHEN** a translation unit creates a metric through `Meter` and includes `nexigen/metrics/detail/meter_impl.hpp`
- **THEN** it compiles, links and runs with the same behavior; omitting the support header fails with a diagnosable compile or link error while a declaration-only translation unit still compiles

#### Scenario: Support header is packaged in both COM modes

- **WHEN** the package is installed in COM-free and COM modes
- **THEN** `nexigen/metrics/detail/meter_impl.hpp` is present as definitions support, excluded from the public header file set, and the packaging smoke/install-surface checks pass with ten documented support headers

#### Scenario: Provider behavior and allocation contract stay unchanged

- **WHEN** the metrics provider, meter, instrument, allocation-trap and telemetry-core tests run
- **THEN** creation, harvesting and shutdown allocate nothing on creation/harvest paths, the single aligned registry layout and worker/lock ordering are preserved, and diagnostics, JSON and results are identical
