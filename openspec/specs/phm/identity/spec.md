# phm/identity Specification

## Purpose
Establishes which process a checkpoint stream belongs to: a process claims its
pid over a dedicated channel, the daemon verifies the pid's owner through
`/proc`, gates checkpoints on that claim, and raises a security event when a
claim is foreign or rejected.

## Requirements

### Requirement: Checkpoint claim channel

A supervised process SHALL be able to publish a `CheckpointClaim` carrying its
name, pid, and uid on `Nexigen/<run_id>/PHM/Claim` and wake the paired
`Nexigen/<run_id>/PHM/ClaimEvent`. The daemon SHALL drain pending claims when the event
fires.

#### Scenario: A claim reaches the daemon

- **WHEN** a process publishes a claim with its name, pid, and uid for `run-42`
- **THEN** the daemon receives it on `Nexigen/run-42/PHM/Claim` and matches it to the manifest entry of that name

#### Scenario: An unknown name raises a security event

- **WHEN** a claim names no supervised process
- **THEN** the daemon raises a `ClaimRejected` security event and verifies nothing

#### Scenario: A lost claim is retried

- **WHEN** the daemon starts after the process, or restarts while it runs
- **THEN** the process's periodic re-claim reaches the daemon and verifies it without an explicit handshake

#### Scenario: Claim channels are run-scoped

- **WHEN** the daemon or a supervised process runs in a `run-42` suite
- **THEN** only `Nexigen/run-42/PHM/Claim` and `Nexigen/run-42/PHM/ClaimEvent` are used, never `Nexigen/PHM/Claim` or `Nexigen/PHM/ClaimEvent`

### Requirement: Claim verification through /proc

The daemon SHALL accept a claim only when the manifest entry declares
`expected_uid`, the claimed uid equals it, and the real uid of `/proc/<pid>` also
equals it. A pid that cannot be read SHALL be rejected.

#### Scenario: A matching UID is accepted

- **WHEN** the claim's uid and the process's real uid both equal `expected_uid`
- **THEN** the process is marked verified

#### Scenario: A foreign UID is rejected

- **WHEN** the claim or the process's real uid differs from `expected_uid`
- **THEN** the claim is rejected and a security event is raised

#### Scenario: A missing process is rejected

- **WHEN** `/proc/<pid>/status` cannot be read
- **THEN** the claim is rejected

### Requirement: Checkpoint gating

For a process whose entry declares `expected_uid`, the daemon SHALL ignore
checkpoints until that process's claim is verified. Processes without
`expected_uid` SHALL be supervised exactly as before.

#### Scenario: Unverified checkpoints are ignored

- **WHEN** a process with `expected_uid` emits checkpoints before a verified claim
- **THEN** the daemon does not feed them to the supervisor

#### Scenario: Verified checkpoints are processed

- **WHEN** a verified process emits a checkpoint
- **THEN** the supervisor processes it normally

#### Scenario: Legacy entries are unaffected

- **WHEN** a process entry has no `expected_uid`
- **THEN** its checkpoints are processed without a claim

#### Scenario: A restarted process claims again

- **WHEN** the EM reports a supervised process stopping
- **THEN** the daemon drops its verified flag, and checkpoints from the next
  incarnation are ignored until it claims again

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
