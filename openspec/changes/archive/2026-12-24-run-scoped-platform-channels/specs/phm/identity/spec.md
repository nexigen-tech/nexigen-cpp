# Spec Delta

## MODIFIED Requirements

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

