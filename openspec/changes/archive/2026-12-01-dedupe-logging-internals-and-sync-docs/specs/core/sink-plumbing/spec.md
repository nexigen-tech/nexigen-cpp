# Spec Delta

## ADDED Requirements

### Requirement: Full-write failure observer

The shared full-write loop SHALL accept an optional failure observer invoked once
with the failing `errno` before returning its error status. The default observer
SHALL be a no-op. A stream sink SHALL use the observer to consume a pending
`SIGPIPE` on `EPIPE` instead of keeping a private write loop.

#### Scenario: Observer sees the failing errno

- **WHEN** the loop writes to a descriptor whose target rejects writes with
  `EPIPE` and an observer is supplied
- **THEN** the observer receives `EPIPE` once and the loop returns the shared
  `SystemError` status

#### Scenario: Default observer leaves file sinks unchanged

- **WHEN** a file-backed sink calls the three-argument loop without an observer
- **THEN** the write completes or fails exactly as before, with no observer call
  required by the caller
