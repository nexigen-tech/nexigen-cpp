# Spec Delta

## ADDED Requirements

### Requirement: Flush failures are bounded and diagnosable

`flush()` SHALL bound both the serialization wait and the barrier wait by one
deadline. A caller that cannot acquire the serialization lock before the
deadline SHALL return `SystemError` without waiting for the current owner. A
timeout, a busy caller, or a sink failure SHALL record a cold-path diagnostic;
a later successful flush SHALL clear it. A newer request SHALL supersede an
abandoned active target.

#### Scenario: A busy caller is bounded by its deadline

- **WHEN** one caller is blocked in the sink flush and a second caller attempts a
  flush with the same deadline
- **THEN** the second caller returns `SystemError` at its deadline without
  waiting indefinitely for the first, and the diagnostic names the busy/timeout
  condition

#### Scenario: Timeout is reported and then cleared

- **WHEN** a flush times out because the worker or sink does not publish before
  the deadline
- **THEN** `flush()` returns `SystemError`, the diagnostic names the timeout, and
  a later successful flush clears the diagnostic

#### Scenario: Sink failure is named

- **WHEN** the worker publishes a barrier whose sink flush failed
- **THEN** `flush()` returns that error and the diagnostic names the sink error
  code

#### Scenario: A newer barrier supersedes an abandoned target

- **WHEN** a barrier timed out and a later caller requests a new barrier while
  the worker still holds the old active target
- **THEN** the worker captures the newer target and satisfies that request
  without waiting for the abandoned target to finish
