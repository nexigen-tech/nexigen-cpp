# Spec Delta

## MODIFIED Requirements

### Requirement: Policies are stateless and satisfy the infrastructure policy contract

`ConsolePolicy`, `FilePolicy`, `NullPolicy` and `Iceoryx2Policy<...>` SHALL
satisfy `InfrastructurePolicy` at compile time, hold no runtime state, and
perform their work only during `Infrastructure::initialize`. The policy's
logger type SHALL expose `bind_meter(metrics::Meter*) -> core::Status`, and
`Infrastructure` SHALL call that hook with the borrowed meter so the logger can
publish self-metrics. The file, console, and iceoryx2 logger types implement the
hook; the null policy's logger accepts the meter as a no-op. A policy whose
logger lacks the binding hook SHALL NOT satisfy the contract.

#### Scenario: Invalid policy is rejected at compile time

- **WHEN** a policy lacks a component type, an emplacement hook, or a logger
  `bind_meter` hook
- **THEN** `Infrastructure` does not instantiate

#### Scenario: Hooks run only on the cold path

- **WHEN** the application enters its tick loop
- **THEN** no policy hook runs and the policy introduces no allocation on the
  tick path

#### Scenario: Logger policy binds the infrastructure meter

- **WHEN** `Infrastructure` obtains the `logging`/`1` meter and calls the
  policy logger's binding hook
- **THEN** the file, console, and iceoryx2 policies bind that meter to their
  logger, while the null policy returns success without creating counters
