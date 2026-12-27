# core/runtime-boundary Specification

## Purpose

Defines the boundary between `core` vocabulary and runtime execution: which module owns the thread and queue primitives, how they depend on `core`, what is compiled rather than header-inline, and how a runtime header stays free of the JSON dependency.

## Requirements

### Requirement: Runtime primitives live in a module below their users and above core

The thread, worker, shard-pool, ring-buffer and affinity primitives SHALL live in a module
ranked strictly above `core` and strictly below every module that uses them. `core` SHALL NOT
declare a thread, worker, pool or affinity type.

#### Scenario: The runtime module depends only on core

- **WHEN** the declared links of the runtime target are listed
- **THEN** its only nexigen dependency is `core`

#### Scenario: A module using runtime primitives ranks above them

- **WHEN** `logging` includes a runtime header
- **THEN** the rank table places `logging` strictly above the runtime module, and the layering gate passes

#### Scenario: Core carries no runtime type

- **WHEN** the headers of `core` are searched for thread, worker, pool or affinity declarations
- **THEN** none is found

### Requirement: Non-template runtime bodies are compiled

A runtime operation whose definition is not a template SHALL be defined in a compiled unit
under `src/runtime/`, and its header SHALL declare it. A template body that must be visible to
users MAY stay in the header.

#### Scenario: Affinity is compiled

- **WHEN** `runtime/thread_management.hpp` (including the merged affinity operations) is included standalone
- **THEN** it declares its operations without defining the non-template bodies, and the definitions are in `src/runtime/`

#### Scenario: The ring buffer stays inline

- **WHEN** `runtime/spsc_ring_buffer.hpp` is inspected
- **THEN** its template bodies remain inline, because the recording path requires them to be

### Requirement: A runtime header is JSON-free

A runtime header SHALL NOT include `nlohmann/json.hpp`; the runtime JSON surface
SHALL live in the dedicated `runtime/thread_management_json.hpp` companion header
(which also hosts the merged settings/worker JSON helpers), while
`runtime/thread_management.hpp` and `runtime/worker_thread.hpp` stay JSON-free.

#### Scenario: Worker thread no longer pulls JSON

- **WHEN** `runtime/worker_thread.hpp` is included standalone in a translation unit that includes no other project header
- **THEN** the preprocessed includes contain no `nlohmann` header

#### Scenario: The JSON surface is still available

- **WHEN** a consumer needs the JSON form of a runtime type
- **THEN** it includes `runtime/thread_management_json.hpp` and gets the same output as before

### Requirement: The move preserves behavior and hot-path properties

Every runtime operation SHALL keep its signature, semantics, allocation behavior and memory
ordering, and the hot-path primitives SHALL remain wait-free and allocation-free after the
move.

#### Scenario: The allocation trap still passes

- **WHEN** the allocation-trap tests for the logging and tracing producers run after the move
- **THEN** they pass with no allocation on the recording path

#### Scenario: Latency gates are unchanged

- **WHEN** the latency gates (TSC, producer, consumer) run in a Release tree
- **THEN** they pass with the same thresholds as before the move
