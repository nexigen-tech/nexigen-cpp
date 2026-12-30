# Spec Delta

## MODIFIED Requirements

### Requirement: Concrete async loggers expose one config initializer

`ConsoleLogger`, `FileLogger` and `ComLogger` SHALL each provide
`using Config` and `initialize(const Config&, M* meter = nullptr) noexcept`. The
console configuration SHALL be supplied explicitly; a zero-argument console
`initialize()` SHALL NOT be part of the published surface.

#### Scenario: Explicit config compiles for every logger

- **WHEN** a `ConsoleLogger`, `FileLogger` or `ComLogger` is initialized
  with an explicit `Config{}` argument
- **THEN** each call is accepted and returns `core::Status`

#### Scenario: Console has no zero-argument config overload

- **WHEN** the test checks `requires(ConsoleLogger& l) { l.initialize(); }`
- **THEN** the expression is false and a compile-time assertion pins the
  contract

### Requirement: Startup rejection is diagnosable

Each async logger SHALL expose `std::string_view startup_diagnostic() const
noexcept`. It SHALL be empty after a successful `initialize()` and non-empty
after a rejection, naming the failing field or reason. The view SHALL remain
valid for the logger's lifetime.

#### Scenario: Invalid file config names the field

- **WHEN** a `ValidatedFileLoggerConfig` with an empty `base_dir` is passed to
  `initialize()`
- **THEN** the call returns `InvalidArgument` and `startup_diagnostic()` names
  `base_dir`

#### Scenario: Successful initialization clears the diagnostic

- **WHEN** a valid console configuration is initialized after a failed attempt
- **THEN** `startup_diagnostic()` is empty

#### Scenario: Iceoryx2 shape mismatch keeps its dynamic text

- **WHEN** initialization rejects an existing log service with a different
  capacity shape
- **THEN** `startup_diagnostic()` contains the existing required/existing shape
  text

### Requirement: Diagnostic strings expose startup and skips

`FileLogger`, `ConsoleLogger` and `ComLogger` `to_string()` SHALL include
`skipped=<n>` from the `skipped_records()` snapshot and, when
`startup_diagnostic()` is non-empty, `startup=<text>`, in addition to their
existing fields.

#### Scenario: File and console render skip counts

- **WHEN** a file line overflow or console truncation has incremented
  `skipped_records()` and `to_string()` is called
- **THEN** the text contains the current `skipped=<n>` value

#### Scenario: Failed initialization renders the reason

- **WHEN** `startup_diagnostic()` is non-empty after a rejected initialization
- **THEN** `to_string()` contains `startup=` followed by that reason

#### Scenario: Successful initialization omits startup

- **WHEN** initialization succeeded and `startup_diagnostic()` is empty
- **THEN** `to_string()` does not contain a `startup=` field

### Requirement: Async loggers expose flush failure diagnostics

`ConsoleLogger`, `FileLogger` and `ComLogger` SHALL expose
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
