# Spec Delta

## MODIFIED Requirements

### Requirement: Receive callbacks are serialized on the App run thread

Each `rx` subscription SHALL deliver `CanMessage` values on the `Application` `run()` thread, preserving order within that channel. Callbacks SHALL accept either `(const CanMessage&)` or `(const com::EventHeader&, const CanMessage&)`. A slow callback delays subsequent callbacks for other channels, so callbacks SHALL enqueue work and return promptly.

#### Scenario: Callback receives payload and header
- **WHEN** a message arrives on a subscribed channel
- **THEN** the callback receives the full `CanMessage` and, when requested, its event header

#### Scenario: Callbacks are serialized
- **WHEN** messages for two subscribed channels are ready at the same time
- **THEN** their callbacks execute one at a time on the `Application` `run()` thread

#### Scenario: Callback never runs on a transport worker
- **WHEN** the transport delivers a message
- **THEN** user code runs on the `Application` `run()` thread, not on the iceoryx2 listener or driver thread

#### Scenario: Error and heartbeat callbacks are delivered
- **WHEN** the driver stream contains an error frame or a `BusIdle` heartbeat
- **THEN** the subscription delivers it with the original kind and metadata

### Requirement: Status subscriptions expose channel health

`CanClient` SHALL allow a status callback per channel. Status callbacks SHALL deliver `CanChannelStatus` on the `Application` `run()` thread and SHALL be distinguishable from frame callbacks.

#### Scenario: Status is delivered separately
- **WHEN** a channel publishes a bus-off status
- **THEN** the status callback receives it even when no data frame is present

#### Scenario: Status loss is reported
- **WHEN** the status consumer reports loss
- **THEN** the client exposes the loss count without blocking frame delivery

### Requirement: Loss and diagnostics are observable

The client SHALL expose per-channel counters for received, transmitted, dropped, loss-reported and failed messages, plus the collected cold-path diagnostics. Loss callbacks SHALL run on the `Application` `run()` thread and SHALL NOT allocate on the receive path.

#### Scenario: Per-channel counters are independent
- **WHEN** `can0` drops messages while `can1` is healthy
- **THEN** only the `can0` counters change

#### Scenario: Diagnostics name the failing declaration
- **WHEN** a subscription or publisher fails
- **THEN** the diagnostics contain the channel name and the failure reason
