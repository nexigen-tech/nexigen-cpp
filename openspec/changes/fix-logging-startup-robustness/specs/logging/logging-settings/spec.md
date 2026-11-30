# Spec Delta

## MODIFIED Requirements

### Requirement: Invalid input degrades to best effort

The loader SHALL be best effort: a missing file, malformed JSON, a field of the
wrong type, or an unparsable value SHALL be recorded as a diagnostic and SHALL
leave the last valid or default value for that field. The loader MUST still
populate merged settings and MUST NOT abort, throw, or require the caller to stop
logger initialization.

Presence flags for `spsc_ring_buffer_capacity`, `max_producer_threads`,
`message_capacity`, `worker_thread` and the canonical worker CPU set SHALL be
set only when the corresponding field was present and successfully parsed and
validated. A rejected value SHALL leave its flag false, so the default value
does not become an explicit capacity request and a malformed worker spec is not
partially applied.

#### Scenario: Malformed JSON is reported but does not stop the load

- **WHEN** the settings file contains invalid JSON
- **THEN** the call returns a failure `Status`, the diagnostics name the local
  source and parse problem, and the merged settings keep the default values

#### Scenario: Invalid enum value keeps the previous value

- **WHEN** the settings file sets `initial_log_level` to `"chatty"`
- **THEN** a diagnostic is recorded and `initial_log_level` remains the default

#### Scenario: Malformed capacity is not an explicit request

- **WHEN** a settings file or environment variable sets a capacity field to a
  wrong type, zero where a positive value is required, or an out-of-range value
- **THEN** a diagnostic is recorded, the corresponding `*_set` flag remains
  false, the capacity check passes, and a default logger can still initialize

#### Scenario: Malformed worker spec leaves worker flags false

- **WHEN** `worker_thread` contains an invalid name, CPU list, policy, priority
  or mode
- **THEN** a diagnostic is recorded, `worker_thread_set` and `worker_cpus_set`
  remain false, and a console logger stays unpinned instead of applying a
  partially parsed spec

#### Scenario: Missing files produce no diagnostics

- **WHEN** the supplied path is absent
- **THEN** the returned `Status` is OK and the diagnostic list is empty

### Requirement: Message capacity explicit presence is tracked

The system SHALL record whether `message_capacity` was explicitly provided by
any source **and successfully validated**, using a `message_capacity_set` flag,
so that only accepted explicit values participate in the compile-time capacity
check.

#### Scenario: Explicit message capacity is flagged

- **WHEN** a source sets `message_capacity` to a valid positive value
- **THEN** `message_capacity_set` is `true` in the merged `Logging_settings`

#### Scenario: Rejected message capacity is not flagged

- **WHEN** a source sets `message_capacity` to a wrong-typed, zero or
  out-of-range value
- **THEN** `message_capacity_set` remains `false` and the default value does not
  participate in the capacity check

#### Scenario: Default message capacity is not flagged

- **WHEN** no source sets `message_capacity`
- **THEN** `message_capacity_set` is `false` and the default value does not
  participate in the capacity check
