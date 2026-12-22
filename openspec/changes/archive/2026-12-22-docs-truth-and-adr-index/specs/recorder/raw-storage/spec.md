# Spec Delta

## MODIFIED Requirements

### Requirement: Time and sequence mapping

The 48-byte header's commit time SHALL be the recorder's `CLOCK_MONOTONIC_RAW` write
time. Event time SHALL stay in the payload or documented field in the native
`TimeDomain` the channel declares. The session SHALL declare its hub domain as
`TimeDomain::MonotonicRaw`; conversion SHALL use recorded time-base history and
snapshots, never local wall clock. Headers SHALL carry the 64-bit source sequence and
publisher id; a new publisher id or backwards sequence SHALL start a new publisher
epoch.

#### Scenario: Capture time survives storage

- **WHEN** a video frame with `capture_mono_ns` is recorded
- **THEN** the `.nxrec` record and the video reference preserve that capture
  instant

#### Scenario: UTC is derived, not invented

- **WHEN** a reader converts a stored timestamp to TAI, UTC, or a device scale
- **THEN** it uses the recorded history and snapshots and reports the hub value
  when no entry covers that instant

#### Scenario: Publisher restart is an epoch

- **WHEN** a publisher id changes or its sequence moves backwards
- **THEN** the reader starts a new epoch instead of reporting a multi-billion-
  record gap

#### Scenario: Channel declares its native domain

- **WHEN** a channel is declared
- **THEN** the declaration names the `TimeDomain` and epoch of its event fields,
  and a hardware channel names the device domain and its access mode
