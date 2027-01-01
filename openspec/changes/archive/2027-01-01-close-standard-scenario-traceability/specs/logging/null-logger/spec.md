# Spec Delta

## MODIFIED Requirements

### Requirement: Calls compile away

At optimization levels `-O1` and above, a call to a `NullLogger` record method SHALL reduce to no emitted work: each record method is an inline no-op that casts the format wrapper and arguments to `void`, so no call into the logging subsystem survives and a tight loop's cost equals its non-logging statements. The test suite verifies this by compiling the loop at `-O2` and checking the generated assembly contains no call and no NullLogger symbol.

#### Scenario: Optimized loop leaves no logging residue

- **WHEN** a tight loop calling `NullLogger::info("tick {}", n)` is compiled at `-O2` with inlining enabled
- **THEN** the loop body contains no surviving call into the logging subsystem, the generated assembly has no call instructions for the loop, and running the loop yields the arithmetic identity
