# Spec Delta

## MODIFIED Requirements

### Requirement: Lifecycle sink contract

`core::concepts::LifecycleSink<S, Event>` SHALL extend the sink contract with
`start() noexcept -> core::Status` and `stop() noexcept`, for consumers that own setup and teardown. `stop()` SHALL be `noexcept`; the concept does not constrain its return type, so a `noexcept` stop returning a status still satisfies it.

#### Scenario: Lifecycle sink satisfies the stronger concept

- **WHEN** a type implements `start`, `on_event`, `flush`, and `stop`
- **THEN** both `core::concepts::Sink` and `core::concepts::LifecycleSink` are satisfied

#### Scenario: Stop has no status

- **WHEN** `stop()` is not `noexcept`
- **THEN** the lifecycle concept is false; a `noexcept` `stop()` that returns a status still satisfies the current concept
