# Spec Delta

## MODIFIED Requirements

### Requirement: Shutdown drain and flush barrier

`TracerProvider` destruction SHALL stop the worker, drain every accepted record to the sink, and leave no record accepted before destruction undelivered; a quiesced provider SHALL NOT drain or touch its sink again. A `flush()` control-plane barrier SHALL return only after every span accepted before the call is sink-durable. If the consumer is no longer running, `flush()` SHALL fail promptly instead of waiting the full escape-hatch timeout. A repeated `initialize()` on a provider whose consumer already exited SHALL report `SystemError` rather than claim initialization succeeded. Operations on handles after provider destruction or after quiescence SHALL fail with `NotInitialized` rather than corrupt state.

#### Scenario: Destruction does not lose accepted records

- **WHEN** producers end spans and the provider is destroyed immediately after
- **THEN** every span accepted before destruction is delivered to the sink before the destructor returns

#### Scenario: Flush waits for durability

- **WHEN** spans are ended and `flush()` is called
- **THEN** the call returns only after those spans have drained and the sink's flush has completed, surfacing sink errors

#### Scenario: Flush fails fast after the consumer stops

- **WHEN** `flush()` is called while or after the consumer has stopped
- **THEN** it returns `SystemError` promptly instead of sleeping for the full timeout

#### Scenario: Repeated initialization notices a dead consumer

- **WHEN** `initialize()` is called again after the consumer exited without quiescence
- **THEN** it returns `SystemError` and does not report a healthy initialized provider

#### Scenario: Dead handles report NotInitialized

- **WHEN** a tracer handle outlives its provider and starts a span
- **THEN** the operation fails with `NotInitialized` and no memory error or sanitizer diagnostic occurs

#### Scenario: Quiesced provider is not drained again

- **WHEN** a provider that has already been quiesced is destroyed
- **THEN** the destructor performs no drain, no sink flush, and no sink stop, and no duplicate record reaches the sink
