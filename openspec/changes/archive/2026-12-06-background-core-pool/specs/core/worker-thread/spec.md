# Spec Delta

## MODIFIED Requirements

### Requirement: WorkerThread owns the thread and body without type erasure

`nexigen::core::WorkerThread<Body>` SHALL own exactly one native thread and store
`Body` inline, without `std::function`, virtual dispatch, or per-tick indirection.
The native thread SHALL be created so the worker can select a stack size through
`pthread_attr_setstacksize`. A successful `start` SHALL be single-use: a second
`start` while the thread is joinable SHALL return `Conflict`. The destructor SHALL
request stop and join.

#### Scenario: The body runs on the owned thread

- **WHEN** a worker starts with a body that records its `std::this_thread::get_id()`
- **THEN** the recorded id differs from the caller's id and the body runs exactly once

#### Scenario: A second start is rejected

- **WHEN** `start` is called on a worker that is already joinable
- **THEN** it returns `Conflict` and the running body is unaffected

#### Scenario: Destruction joins the body

- **WHEN** a started worker is destroyed
- **THEN** the body observes the stop request and the destructor returns only after the thread has joined

## ADDED Requirements

### Requirement: WorkerThread accepts a configurable stack size

`core::WorkerThread` SHALL accept an optional stack size in bytes, applied through
`pthread_attr_setstacksize` before its thread starts. When the stack size is
omitted, the worker SHALL use a documented small background-appropriate default
(256 KiB) rather than the 8 MiB process default. A caller-provided stack size
SHALL override the default. The stack size SHALL be fixed at start time and SHALL
NOT change while the worker runs.

#### Scenario: Default stack is the small background size

- **WHEN** a worker is started without an explicit stack size
- **THEN** the thread is created with the small default stack, not the process
  default

#### Scenario: Explicit stack size is applied

- **WHEN** a worker is started with an explicit stack size
- **THEN** the thread is created with that stack size

#### Scenario: Zero or omitted size selects the default

- **WHEN** a worker is started with a zero or omitted stack size
- **THEN** the small default stack is used and thread creation succeeds
