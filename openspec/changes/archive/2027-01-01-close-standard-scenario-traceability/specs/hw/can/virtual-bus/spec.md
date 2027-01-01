# Spec Delta

## MODIFIED Requirements

### Requirement: The virtual bus simulates loopback and external traffic

The virtual bus SHALL loop transmitted frames back to the receive stream after a configurable latency and jitter, SHALL mark looped frames as `LocalTransmit`, and SHALL generate externally originated frames marked `ExternalDevice`. It SHALL preserve per-channel ordering except when an explicit reorder fault is active and SHALL preserve supplied non-zero per-message hardware timestamps.

#### Scenario: Transmitted frame is looped back

- **WHEN** a data frame is submitted on `vbus/tx`
- **THEN** it appears on `vbus/rx` with the same identifier and payload, origin `LocalTransmit`, and a virtual timestamp

#### Scenario: Injected external frame is distinguishable

- **WHEN** the bus injects a periodic external frame
- **THEN** the receiving application sees origin `ExternalDevice`

#### Scenario: Latency is configurable

- **WHEN** loopback latency is configured to a non-zero value
- **THEN** the latency and jitter options are retained and loopback waits the configured latency plus bounded jitter before publishing the frame

### Requirement: The virtual bus injects deterministic faults

The virtual bus SHALL support configurable fault injection for error frames (bit error, bus-off, error-warning and error-passive flags), overload frames, dropped frames, duplicated frames, reordered frames and burst traffic. A configured seed SHALL make the fault sequence reproducible; no bus-off status/recovery state machine or run counters are exposed.

#### Scenario: Error frame injection

- **WHEN** bit-error injection is enabled
- **THEN** the receive stream contains an `Error` message with the corresponding error flag

#### Scenario: Bus-off injection

- **WHEN** bus-off injection fires
- **THEN** the receive stream contains an `Error` message carrying the `bus_off` error flag

#### Scenario: Drop and duplicate faults

- **WHEN** drop or duplicate injection is enabled
- **THEN** the options are parsed and seeded loopback applies probabilistic frame loss or repetition

#### Scenario: Seed reproducibility

- **WHEN** the same seed and fault scenario run twice
- **THEN** the generated message sequence is identical

### Requirement: The virtual bus is observable and controllable

The virtual bus SHALL expose its configured channels and fault injection through startup logging and the virtual stream. It SHALL support a graceful stop through `SIGINT`, `SIGTERM` and `SIGHUP`, drain telemetry, and exit with code 0. It SHALL NOT expose a status command or a final counters summary.

#### Scenario: Status shows active faults

- **WHEN** fault injection is enabled and a status option is requested
- **THEN** there is no status command: `--status` is rejected as an unknown option with a diagnostic and non-zero exit, while active faults are observable as injected `Error`/`Overload` frames on the virtual stream

#### Scenario: Graceful stop

- **WHEN** `SIGTERM` is delivered while the virtual bus runs
- **THEN** all channels stop, telemetry drains, and the process exits with code 0

#### Scenario: Counters summarize the run

- **WHEN** the virtual bus exits
- **THEN** no final counter summary is emitted; the process exits 0 after graceful stop and messages are observable only on the virtual stream

### Requirement: Batched virtual transport is per-message equivalent

The virtual bus SHALL apply loopback, ordering, heartbeat accounting and fault injection to every message in a batch. Loopback SHALL preserve identifiers, payloads, kinds and batch order while stamping each message with channel id, `Simulated` timestamp source, `LocalTransmit` origin, a per-message hardware timestamp (preserving a supplied non-zero value) and a sequential hardware sequence. A lost batch SHALL report the lost CAN-message count derived from logical sequence and batch counts.

#### Scenario: Batch loopback preserves messages

- **WHEN** a batch with several data frames is submitted on `vbus/tx`
- **THEN** the same frames appear on `vbus/rx` in the same order with their original identifiers, payloads, kinds and supplied non-zero timestamps, while each message carries the channel id, `Simulated` timestamp source, `LocalTransmit` origin and a sequential hardware sequence

#### Scenario: Faults apply per message

- **WHEN** drop, duplicate, reorder, burst, error or overload injection is enabled during batch loopback
- **THEN** the fault injection runs for each contained message (for example one injected `Error` frame per message) and the resulting output batch is adjusted without corrupting other messages

#### Scenario: Lost batch yields a message gap

- **WHEN** a transport sample containing a batch is lost
- **THEN** the receiver reports a gap with the number of lost CAN messages derived from the next batch's `first_sequence` and the previous count

#### Scenario: Clock and sequencing stay per message

- **WHEN** a batch is looped back
- **THEN** supplied per-message hardware timestamps are preserved, zero timestamps are assigned individually, hardware sequences are assigned consecutively per message, and the batch envelope does not substitute a single shared timestamp
