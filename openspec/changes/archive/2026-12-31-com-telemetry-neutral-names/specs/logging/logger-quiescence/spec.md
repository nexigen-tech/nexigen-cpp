# Spec Delta

## MODIFIED Requirements

### Requirement: Quiescable logger contract

The logging module SHALL provide a concept `QuiescableLogger` satisfied by a logger that additionally offers `quiesce() noexcept` returning `core::Status`. `NullLogger`, `ConsoleLogger`, `FileLogger`, `ComLogger`, and a `CompositeLogger` over conforming members SHALL satisfy it and pin it with a compile-time assertion.

#### Scenario: Conforming logger satisfies the concept

- **WHEN** `QuiescableLogger<T>` is evaluated for a logger offering the record surface and a `quiesce()` returning `core::Status`
- **THEN** it is `true` in a constant expression

#### Scenario: Missing quiesce rejects the concept

- **WHEN** `QuiescableLogger<T>` is evaluated for a type lacking `quiesce`
- **THEN** it is `false` and the rejection is detected at compile time

#### Scenario: Published loggers are pinned

- **WHEN** the test translation unit is compiled
- **THEN** the assertion passes for every published logger, and removing `quiesce` from any of them fails the build

#### Scenario: Composite quiesces every member

- **WHEN** `quiesce()` is called on a `CompositeLogger`
- **THEN** each member logger is quiesced and the first member failure is returned
