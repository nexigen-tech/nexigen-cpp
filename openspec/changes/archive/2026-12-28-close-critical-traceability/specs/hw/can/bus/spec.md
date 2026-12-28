# Spec Delta

## MODIFIED Requirements

### Requirement: Every ISO-11898 frame kind is explicit

`CanMessageKind` SHALL contain `ClassicData`, `FdData`, `Remote`, `Error`,
`Overload` and `BusIdle`. `Remote` SHALL be valid only for classic CAN. A
remote frame carrying the CAN FD `bit_rate_switch` flag, payload-bearing
error/overload/bus-idle messages and classic data with dlc above 8 SHALL be
rejected by validation.

#### Scenario: Remote frame is explicit
- **WHEN** the driver delivers a classic remote frame
- **THEN** the message carries kind `Remote`, the identifier, dlc 0 and no payload bytes

#### Scenario: Error and overload frames are explicit
- **WHEN** the driver reports a CAN error frame or overload frame
- **THEN** the message carries the corresponding kind and no payload bytes

#### Scenario: CAN FD remote is rejected
- **WHEN** a caller constructs a `Remote` message with the CAN FD `bit_rate_switch` flag set
- **THEN** validation returns `InvalidArgument` and no message is published

#### Scenario: Oversized classic payload is rejected
- **WHEN** a classic data message declares a payload length above 8
- **THEN** validation returns `InvalidArgument`

### Requirement: Channels have unique names and bounded configuration

Each CAN channel SHALL have a unique non-empty name of 1 to 32 characters from `[a-z0-9_-]` and a numeric channel id. A process SHALL support at most 16 channels in v1. Channel configuration SHALL include the driver channel key, bitrate, CAN FD enablement, heartbeat interval and queue capacities, and SHALL be validated before any driver channel is opened.

#### Scenario: Valid channel configuration is accepted
- **WHEN** a configuration declares `can0` with a driver key, 500 kbit/s and classic CAN
- **THEN** validation succeeds and the channel is bound to its `rx`, `tx` and `status` services

#### Scenario: Duplicate channel name is rejected
- **WHEN** two configured channels use the same name
- **THEN** validation returns `InvalidArgument`

#### Scenario: Invalid channel name is rejected
- **WHEN** a channel name is empty, contains `/`, or exceeds 32 characters
- **THEN** validation returns `InvalidArgument`

#### Scenario: More than sixteen channels is rejected
- **WHEN** a process configuration declares seventeen channels
- **THEN** creation returns `InvalidArgument` before any driver channel is opened

### Requirement: Channel state and error counters are observable

The CAN layer SHALL expose `CanChannelState` (`Active`, `Warning`, `ErrorPassive`, `BusOff`, `Stopped`, `Unknown`) and a `CanChannelStatus` value carrying the current state, transmit/receive error counters, bus-off count, error-frame count, received/transmitted message counts, dropped count, sequence-gap count, last error flags and the status timestamp.

#### Scenario: Bus-off is visible
- **WHEN** the driver reports a bus-off transition
- **THEN** the channel state becomes `BusOff`, the bus-off count increments, and the next status publication carries both values

#### Scenario: Counters accumulate
- **WHEN** the driver delivers data, error and heartbeat messages, advances the sequence and the status carries a dropped count
- **THEN** the status counts data messages in `rx_count`, error frames in `error_frame_count`, excludes heartbeats from `rx_count`, counts sequence gaps in `sequence_gap_count`, and preserves `dropped_count` as a distinct field

#### Scenario: Recovery is visible
- **WHEN** a bus-off channel recovers to active
- **THEN** the state returns to `Active` and the recovery is reflected in the next status publication

### Requirement: CAN vocabulary is serializable

Every public CAN enum and value type SHALL provide `to_string() const`, an ADL `to_string` overload, a `std::formatter` specialization and non-throwing `to_json`/`from_json` under `JSON_NOEXCEPTION=1`. This includes message kind, timestamp source, origin, channel state, error flags and the message/status/channel-config values.

#### Scenario: Message kind round-trips
- **WHEN** each `CanMessageKind` passes through `to_string`, `from_string`, `to_json` and `from_json`
- **THEN** the text is the canonical CamelCase name and the parsed value equals the original enumerator

#### Scenario: Message kind formats directly
- **WHEN** `std::format("{}", CanMessageKind::FdData)` is evaluated
- **THEN** the result is the canonical kind name

#### Scenario: Message and status round-trip through JSON
- **WHEN** a `CanMessage` and a `CanChannelStatus` pass through `to_json` and `from_json`
- **THEN** every field is recovered, including error flags, timestamp, hardware sequence and idle duration

#### Scenario: Hostile JSON does not throw
- **WHEN** a CAN value receives non-object, wrong-typed or unknown-name JSON under `JSON_NOEXCEPTION=1`
- **THEN** parsing leaves the destination unchanged and never throws or aborts
