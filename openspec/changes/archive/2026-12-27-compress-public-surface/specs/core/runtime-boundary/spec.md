# Spec Delta

## MODIFIED Requirements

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
