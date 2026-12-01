# logging/logger-concept Specification

## Purpose

Defines the structural API contract — the C++23 concept `nexigen::logging::concepts::Logger` — that every concrete logger in the subsystem must satisfy, so callers, tests, and `CompositeLogger` can depend on one uniform, virtual-free logger interface.

## Requirements

### Requirement: Logger concept core surface

The system SHALL provide C++23 concept `nexigen::logging::concepts::Logger` in namespace `nexigen::logging::concepts` that is satisfied only by types offering, without virtual dispatch: `set_level(LogLevel) noexcept`; `level() const noexcept` returning `LogLevel`; a variadic explicit-level entry `log(LogLevel, FormatWithLocation<Args...>, Args&&...) noexcept` returning `void` for every argument pack the format string accepts; and `flush() noexcept` returning `nexigen::core::Status`.

#### Scenario: Conforming type satisfies the concept

- **WHEN** `concepts::Logger<T>` is evaluated for a type offering the full required variadic surface
- **THEN** it is `true` in a constant expression

#### Scenario: Missing member rejects the concept

- **WHEN** `concepts::Logger<T>` is evaluated for a type lacking any one required member (for example `flush`)
- **THEN** it is `false`, and the rejection is detected at compile time

#### Scenario: Wrong signature rejects the concept

- **WHEN** `concepts::Logger<T>` is evaluated for a type whose `log` still returns `nexigen::core::Status` instead of `void`, or whose `level` is not `const noexcept`
- **THEN** it is `false`
### Requirement: Logger concept convenience methods

The `Logger` concept SHALL additionally require the six convenience methods `verbose`, `debug`, `info`, `warning`, `error`, and `fatal`, each variadic over `FormatWithLocation<Args...>... fmt` plus `Args&&... args`, `noexcept`, returning `void`, and each satisfying the message-only call shape (a string-literal first argument with no trailing values).

#### Scenario: Convenience set is part of the contract

- **WHEN** `concepts::Logger<T>` is evaluated for a type that provides the core surface but omits `fatal`
- **THEN** it is `false`

#### Scenario: Argument packs are accepted

- **WHEN** `t.info("count {}", 42)`-shaped calls compile on a conforming logger
- **THEN** each of the six methods likewise accepts literal-plus-arguments forms and returns `void`
### Requirement: Universal conformance assertion

Every concrete logger type published by the subsystem (`NullLogger`, `ConsoleLogger`, `FileLogger`, `CompositeLogger<...>` over conforming members) SHALL be verified by a `static_assert(concepts::Logger<T>)` in the library or its test translation unit, so conformance is a compile-time guarantee, not a documentation promise.

#### Scenario: Published loggers are pinned

- **WHEN** the test translation unit is compiled
- **THEN** `static_assert`s pass for `NullLogger`, `ConsoleLogger`, `FileLogger`, and a `CompositeLogger` instantiation, and removing the corresponding members from a logger makes the build fail

### Requirement: Convenience methods carry call-site location

The six convenience methods SHALL tag each record with the declared severity level and the source location captured implicitly at the call site through the defaulted `std::source_location::current()` of the `FormatWithLocation` `consteval` constructor, so a record's file, line, and function describe the `logger.info(...)` statement itself, not any wrapper inside the library.

#### Scenario: Location comes from the caller

- **WHEN** `logger.warning("disk low at {}", level)` is called from file `app.cpp` line 42 inside function `drive()`
- **THEN** the resulting record's location fields read back as that file name, line 42, and that function name

#### Scenario: Explicit log path still available

- **WHEN** a caller invokes `log(level, "text")` directly with its own level and literal
- **THEN** the record carries exactly that level and the location of the `log` call site

### Requirement: Drop reporting moves to snapshots

Because record methods no longer return a per-call `Status`, the system SHALL
report every drop exclusively through logger-level snapshot surfaces
(`dropped()` statistics covering rate-limited, buffer-full, slot-exhausted and
throttled causes) and the in-stream drop-summary record, so a caller never
needs a per-call return value to audit losses. `dropped()` SHALL return
cumulative, monotonic totals; summary resets SHALL affect only the pending
cells, never the public totals. `DroppedStats` SHALL provide `to_string()`,
`std::formatter`, and non-throwing `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`, and the serialized form SHALL include every drop cause,
including `throttled`.

#### Scenario: Silent drop is still auditable

- **WHEN** producers keep logging while one thread's shard ring is full and its
  calls return normally
- **THEN** `dropped()` reflects a growing buffer-full total and the drop summary
  appears in the sink once the window transitions

#### Scenario: A summary does not shrink the public totals

- **WHEN** a flush summary reports and resets a shard's pending buffer-full
  cells
- **THEN** a subsequent `dropped()` still reports the same or a larger
  buffer-full total

#### Scenario: Throttled drops are auditable

- **WHEN** token-bucket drops occur on one shard
- **THEN** `dropped().throttled` and the in-stream summary both account for
  them, and the meter exposes `suppressed_rate_total`

#### Scenario: DroppedStats formats and serializes every cause

- **WHEN** a `DroppedStats` value with non-zero rate-limited, buffer-full,
  slot-exhausted and throttled counts is rendered, formatted and JSON
  round-tripped
- **THEN** `to_string()`, `std::format("{}", stats)` and `to_json`/`from_json`
  all preserve the four counts and the total

### Requirement: Format arguments reach the sink verbatim

The concept's variadic surface SHALL preserve every argument's rendered form end to end: values packed by the producer render, on the consumer, exactly as `std::format` would render them at the call site (including UTF-8 literal text and floating-point specs).

#### Scenario: Float format call survives the pipeline

- **WHEN** `logger.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);` is logged and drained
- **THEN** the emitted message is `Прямой вызов метода debug. Давление: 0.0025` with the call site's file, line, and function recorded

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

### Requirement: Diagnostic strings expose startup and skips

`FileLogger`, `ConsoleLogger` and `Iceoryx2Logger` `to_string()` SHALL include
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
