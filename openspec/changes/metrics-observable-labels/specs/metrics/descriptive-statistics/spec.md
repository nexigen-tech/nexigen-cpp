# Spec Delta

## ADDED Requirements

### Requirement: Last observed value

`StatisticsSnapshot` SHALL carry `last_value`: the last accepted finite sample. `Cumulative` retains it for the instrument lifetime; `ResetOnRead` clears it with the window so `count == 0` means no value. Non-finite ignored samples SHALL NOT update it. `MultiThreaded` uses the last non-empty merged slot in documented slot order without a global hot-path atomic; `SingleThreaded` is exact.

#### Scenario: Single-threaded last value is exact

- **WHEN** a SingleThreaded instrument records 2, 4, 9 and is read
- **THEN** `last_value` is 9 alongside count 3, min 2, max 9, and mean 5

#### Scenario: Cumulative keeps the latest observation

- **WHEN** a Cumulative instrument is harvested, more samples are recorded, and it is harvested again
- **THEN** both snapshots retain cumulative moments and the later snapshot carries the newest accepted `last_value`

#### Scenario: Reset-on-read clears the window value

- **WHEN** a ResetOnRead instrument is read after samples and then read again before new samples
- **THEN** the first snapshot reports the window's `last_value` and the empty snapshot has `count == 0` with `last_value == 0.0`

#### Scenario: Ignored samples do not replace last value

- **WHEN** NaN or infinity is recorded after a finite value
- **THEN** moments and `last_value` stay unchanged and the ignored-sample counter increases

#### Scenario: Last value serializes and formats

- **WHEN** `StatisticsSnapshot` with `last_value` passes through `to_string`, `std::format`, JSON round-trip, and hostile JSON
- **THEN** `last_value` round-trips and renders consistently, and hostile input leaves the destination unchanged
