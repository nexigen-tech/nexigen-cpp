# Spec Delta

## ADDED Requirements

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
