# Spec Delta

## MODIFIED Requirements

### Requirement: Every header is owned by exactly one target

Each header under `include/nexigen/` SHALL appear in exactly one `FILE_SET HEADERS` of
exactly one `nexigen_*` target, or be explicitly marked internal in the same target's
private sources. The check SHALL fail and name the header when one is unowned, owned twice,
or owned by a target of another module.

#### Scenario: An unowned header fails

- **WHEN** a header exists under `include/nexigen/` and no target lists it
- **THEN** the ownership check exits non-zero and names the header

#### Scenario: A doubly owned header fails

- **WHEN** a header appears in two targets' file sets
- **THEN** the check exits non-zero and names both targets

#### Scenario: A header owned by the wrong module fails

- **WHEN** a header under `include/nexigen/exec/` is owned by a `metrics` target
- **THEN** the ownership check exits non-zero and names the header and the target

#### Scenario: Adapter headers are owned by their adapter target

- **WHEN** the ownership table is read
- **THEN** `logging/iceoryx2_logger.hpp`, `metrics/iceoryx2_metric_sink.hpp`,
  `tracing/iceoryx2_trace_sink.hpp` and `hw/can/com/*` are owned by the corresponding
  `*_com` target, not by the module's primary target
