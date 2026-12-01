# Spec Delta

## ADDED Requirements

### Requirement: Concrete async loggers expose one config initializer

`ConsoleLogger`, `FileLogger` and `Iceoryx2Logger` SHALL each provide
`using Config` and `initialize(const Config&, M* meter = nullptr) noexcept`. The
console configuration SHALL be supplied explicitly; a zero-argument console
`initialize()` SHALL NOT be part of the published surface.

#### Scenario: Explicit config compiles for every logger

- **WHEN** a `ConsoleLogger`, `FileLogger` or `Iceoryx2Logger` is initialized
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

- **WHEN** a `FileLoggerConfig` with an empty `base_dir` is passed to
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

### Requirement: Sink skips are observable

Each async logger SHALL expose `std::size_t skipped_records() const noexcept`,
the cumulative number of records its sink skipped or truncated. File scratch
overflow and console rendered/line truncation SHALL increment it; a sink that
tracks no skips SHALL report zero. The count SHALL be monotonic and readable from
a third thread.

#### Scenario: File overflow increments the count

- **WHEN** a record's JSON line exceeds the fixed file scratch
- **THEN** `skipped_records()` grows by one and the next `flush()` reports the
  loss

#### Scenario: Console truncation increments the count

- **WHEN** a rendered message or console line fills its fixed buffer
- **THEN** `skipped_records()` grows by one while the truncated line is written

#### Scenario: A clean sink reports zero

- **WHEN** no record was skipped or truncated, or the sink tracks no skips
- **THEN** `skipped_records()` is zero
