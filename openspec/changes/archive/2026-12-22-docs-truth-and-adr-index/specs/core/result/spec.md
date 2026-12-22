# Spec Delta

## MODIFIED Requirements

### Requirement: Error code catalogue

`nexigen::core` SHALL expose fixed error codes `Ok`, `BufferFull`, `BufferEmpty`,
`InvalidArgument`, `SystemError`, `NotInitialized`, `RateLimited`, `Conflict`,
`ResourceExhausted`, each a distinct addressable non-throwing value. `RateLimited`
classifies pre-queue rate-policy rejection; `Conflict` rejection when another owner
holds a process-global resource/state (unlike `NotInitialized`); `ResourceExhausted`
rejection when a fixed-capacity pool is fully issued (unlike `BufferFull`).

#### Scenario: Enumerators are available and distinct

- **WHEN** a caller names each of the nine error codes and compares any two different codes
- **THEN** all nine are usable as error values and no two compare equal

#### Scenario: Success is representable

- **WHEN** an operation completes successfully and reports its outcome as an error code
- **THEN** the value `Ok` is expressible and distinguishable from every failure code

#### Scenario: Throttle rejection is distinguishable from queue rejection

- **WHEN** a component drops a request because a rate limit was exceeded while its queue still had room
- **THEN** it can report `RateLimited`, and a caller can tell that failure apart from `BufferFull`

#### Scenario: Conflict is distinguishable from NotInitialized

- **WHEN** an operation is rejected because another owner holds a process-global resource
- **THEN** it reports `Conflict`, which a caller can tell apart from `NotInitialized`

#### Scenario: Conflict has stable value and naming

- **WHEN** `ErrorCode::Conflict` is converted to its underlying value, `to_string`, and JSON
- **THEN** the value is 7, the name is `"Conflict"`, and `from_json`/`from_string` recover the same enumerator under `JSON_NOEXCEPTION=1`

#### Scenario: Conflict formats by name

- **WHEN** `std::format("{}", ErrorCode::Conflict)` is evaluated
- **THEN** it yields `"Conflict"`

#### Scenario: Resource pool exhaustion is distinguishable from queue rejection

- **WHEN** stamp-source issuance fails after every source of the fixed bank is issued while the codebase queues stay untouched
- **THEN** the call reports `ResourceExhausted` and a caller can tell the pool grant failure apart from `BufferFull`

#### Scenario: ResourceExhausted has stable value and naming

- **WHEN** `ErrorCode::ResourceExhausted` is converted to its underlying value, `to_string`, and JSON
- **THEN** the value is 8, the name is `"ResourceExhausted"`, and `from_json`/`from_string` recover the same enumerator under `JSON_NOEXCEPTION=1`, with `std::format` rendering `"ResourceExhausted"`
