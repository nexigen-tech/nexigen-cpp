# Spec Delta

## MODIFIED Requirements

### Requirement: Security event channel

The daemon SHALL publish a `SecurityEvent` via `com::EventProducer<SecurityEvent>`
on run-scoped `Nexigen/<run_id>/Events` with `EventHeader` and canonical
`security_event_code` for every rejected claim, after announcing its descriptor
via `com::SchemaAnnouncer` on `Nexigen/<run_id>/Schema`. It SHALL also record a
warning log `event=security_event ...` through the logging/spool contour. Legacy
`Nexigen/PHM/Security*` services SHALL be removed.

#### Scenario: A rejected claim is published

- **WHEN** a claim fails verification
- **THEN** a `SecurityEvent` naming the process and claimed pid/uid is published with an `EventHeader` on the run-scoped events service and a warning log mirror is recorded

## ADDED Requirements

### Requirement: Security event publication details

The PHM daemon SHALL announce the `SecurityEvent` schema descriptor before its
first event, SHALL NOT create legacy `Nexigen/PHM/Security` or
`Nexigen/PHM/SecurityEvent` endpoints, and SHALL report an `Events` publish
failure as `security_event_publish_failed` and
`phmd.security_event_publish_failures_total` without stopping supervision. The
warning-log mirror SHALL carry kind, process, pid, and uid through the logging
contour/spool so a finding survives an unavailable recorder.

#### Scenario: Schema is announced before the first event

- **WHEN** the daemon is about to publish its first security event
- **THEN** the `SecurityEvent` descriptor has been announced on `Nexigen/<run_id>/Schema` and the recorder can declare a schema-bearing dataset before recording the event

#### Scenario: Security finding is mirrored to the logging contour

- **WHEN** a claim fails verification and the recorder is unavailable
- **THEN** a warning log `event=security_event kind=... process=... pid=... uid=...` is mirrored through the logging profile and spool/replay

#### Scenario: Legacy security services are no longer created

- **WHEN** `nexigen-phmd` starts or rejects a claim
- **THEN** it creates no publisher or notifier on `Nexigen/PHM/Security` or `Nexigen/PHM/SecurityEvent`

#### Scenario: Publish failure is visible without stopping supervision

- **WHEN** the `Events` producer cannot publish a security event
- **THEN** the daemon logs `security_event_publish_failed`, increments `phmd.security_event_publish_failures_total`, keeps supervising, and the warning-log mirror still carries the finding

### Requirement: Security event schema descriptor and canonical event code

`nexigen::phm` SHALL expose a public cold-path helper returning the
`com::SchemaDescriptor` for `SecurityEvent`: name
`nexigen.phm.SecurityEvent`, encoding `nexigen.pod.v1`, field offsets derived
from the struct layout for `kind`, `process`, `pid`, `uid`, and CRC-32C over
the descriptor bytes. It SHALL expose `security_event_code = 0x50484D01U`;
`SecurityEvent` SHALL remain an event payload and message with its existing
conversion set.

#### Scenario: Descriptor matches payload layout

- **WHEN** the helper descriptor is inspected
- **THEN** its name is `nexigen.phm.SecurityEvent`, its encoding is `nexigen.pod.v1`, its fields match `offsetof`/`sizeof` of `SecurityEvent`, and its CRC matches the data bytes

#### Scenario: Schema helper is conversion-compatible

- **WHEN** the descriptor passes through `to_string`, `std::format`, and `to_json`
- **THEN** the descriptor metadata and CRC are preserved and the converter can decode a stored event into its four fields

#### Scenario: Event payload remains trivially copyable

- **WHEN** the event-system constraints are evaluated
- **THEN** `SecurityEvent` satisfies `com::concepts::EventPayload` and `core::concepts::Message`, and each `SecurityEventKind` value keeps its `to_string`/`from_string`, JSON, and formatter behavior
