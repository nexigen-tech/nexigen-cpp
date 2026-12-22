# Spec Delta

## MODIFIED Requirements

### Requirement: Invalid input degrades to best effort

The loader SHALL treat malformed JSON, wrong types, invalid ranges and unparsable values
as diagnostics while keeping the last valid or default value. A missing file is not a
diagnostic. It MUST populate output and MUST NOT abort, throw, or require stopping
provider initialization. `max_tracers` SHALL validate against one named bound
(`max_tracers_limit`, provider tracer-pool capacity): a value outside `[1,
max_tracers_limit]` SHALL be rejected with one diagnostic naming the range.

#### Scenario: Malformed tracing JSON keeps defaults

- **WHEN** the local tracing file contains invalid JSON
- **THEN** the loader returns a failure `Status`, records a local-source parse diagnostic, and the tracing options remain usable defaults

#### Scenario: Out-of-range value is rejected

- **WHEN** a tracing file sets `max_tracers` above the provider's documented limit
- **THEN** a diagnostic naming the `1..max_tracers_limit` range is recorded and the previous/default value is kept

#### Scenario: Zero max_tracers is rejected

- **WHEN** a tracing file sets `max_tracers` to 0
- **THEN** a diagnostic naming the `1..max_tracers_limit` range is recorded and the previous/default value is kept
