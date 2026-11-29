# Spec Delta

## ADDED Requirements

### Requirement: Logger self-metrics are bound after the metric provider starts

After the metric provider starts and before tracing, `Infrastructure` SHALL
obtain the `logging`/`1` meter and bind it to the already-created logger. The
logger SHALL expose `accepted`, the three `dropped.*`, `suppressed_repeat_total`,
and `suppressed_rate_total` through the provider; records emitted before the
binding stay uncounted. A binding failure SHALL fail initialization with the
provider error and roll back the components created so far.

#### Scenario: Harvest contains the logger counters

- **WHEN** initialization succeeds and the provider harvests a batch
- **THEN** the batch contains the six logging counters on meter `logging`/`1`

#### Scenario: Records before binding are not counted

- **WHEN** the time-base client emits a diagnostic before the logger meter is
  bound
- **THEN** the record is delivered normally and no logging counter changes

#### Scenario: Logger counter capacity failure fails startup

- **WHEN** the provider cannot create the logging meter or a required counter
- **THEN** initialization returns the provider error, stops the logger, and
  rolls back the components created so far

#### Scenario: Direct logger construction without a meter still works

- **WHEN** an application constructs a logger directly with `core::NullMeter`
- **THEN** logging works without counter registration
