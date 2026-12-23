# Spec Delta

## MODIFIED Requirements

### Requirement: Iceoryx2 logger configuration

`Iceoryx2LoggerConfig` SHALL carry service name, subscriber count, history depth, worker thread attributes, idle-poll ceiling, initial log level, and throttle policy. `max_subscribers` and `history_size` SHALL equal shared log-service constants so shapes match. With a suite run id, the default service name SHALL be `Nexigen/<run_id>/Log` and an explicit name outside `Nexigen/<run_id>/...` SHALL fail initialization with `InvalidArgument`. Invalid values SHALL be rejected before the worker starts.

#### Scenario: Config round-trips and renders

- **WHEN** a populated `Iceoryx2LoggerConfig` passes through `to_json` then `from_json`
- **THEN** every field is recovered, `to_string()` and `std::format("{}", cfg)` name the service and the worker settings, and the formatter output equals the member output

#### Scenario: Invalid config is rejected

- **WHEN** the service name is empty or oversized, or the worker thread spec is invalid
- **THEN** initialization fails with `InvalidArgument` and no worker thread is started

#### Scenario: Default capacity matches the shared shape

- **WHEN** a default `Iceoryx2LoggerConfig` is validated
- **THEN** `max_subscribers` is 4 and `history_size` is 4

#### Scenario: Diverging capacity is rejected

- **WHEN** `max_subscribers` is set to a value other than 4, or `history_size` to a value other than 4
- **THEN** initialization returns `InvalidArgument` and no worker thread starts

#### Scenario: Suite-mode logger service name is derived

- **WHEN** `NEXIGEN_RUN_ID=run-42` and a default `Iceoryx2LoggerConfig` is used
- **THEN** its service name is `Nexigen/run-42/Log`

#### Scenario: Out-of-scope logger service name is rejected

- **WHEN** `NEXIGEN_RUN_ID=run-42` and the config sets `service_name` to `Nexigen/Log/nexigen` or `Nexigen/run-7/Log`
- **THEN** initialization fails with `InvalidArgument` and no worker thread starts

#### Scenario: Standalone explicit logger service name remains allowed

- **WHEN** no suite run id is active and the config sets `service_name` to `Nexigen/custom/Log`
- **THEN** initialization accepts the explicit standalone service name
