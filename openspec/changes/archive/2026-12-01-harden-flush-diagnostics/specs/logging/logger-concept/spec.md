# Spec Delta

## ADDED Requirements

### Requirement: Async loggers expose flush failure diagnostics

`ConsoleLogger`, `FileLogger` and `Iceoryx2Logger` SHALL expose
`std::string_view flush_diagnostic() const noexcept`. It SHALL be empty after a
successful flush and name the last failure otherwise. The view SHALL remain
valid for the logger's lifetime and SHALL be readable from a third thread.

#### Scenario: Successful flush clears the diagnostic

- **WHEN** a flush succeeds after a reported failure
- **THEN** `flush_diagnostic()` is empty

#### Scenario: Timeout is readable

- **WHEN** a flush times out
- **THEN** `flush_diagnostic()` names the timeout

#### Scenario: Sink failure names its code

- **WHEN** the sink flush fails with an `ErrorCode`
- **THEN** `flush_diagnostic()` contains that error code's name
