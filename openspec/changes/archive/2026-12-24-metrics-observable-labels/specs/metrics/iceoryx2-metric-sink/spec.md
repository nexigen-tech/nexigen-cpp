# Spec Delta

## MODIFIED Requirements

### Requirement: MetricFrame wire type

`MetricFrame` SHALL be a fixed-size, trivially-copyable breaking wire type carrying the 16-byte application identifier, publisher PID, window timestamp, and exactly one `MetricRecord` with bounded labels and gap/validity metadata. Its pinned new layout SHALL be the sole cross-process metric frame contract; old frame layouts SHALL NOT be decoded.

#### Scenario: Frame is a fixed-size POD

- **WHEN** `sizeof(MetricFrame)`, `alignof(MetricFrame)`, and `std::is_trivially_copyable_v<MetricFrame>` are evaluated
- **THEN** the type is trivially copyable, its size and field offsets are pinned to the labels/gap layout by compile-time checks, and its alignment does not exceed the cache-line alignment of its members

#### Scenario: Frame serialization round-trip

- **WHEN** a `MetricFrame` carrying app_id, pid, timestamp, labels, validity/gap fields, and a `MetricRecord` is serialized with `to_json` and parsed back with `from_json` under `JSON_NOEXCEPTION=1`
- **THEN** all fields and the embedded record survive the round-trip unchanged

#### Scenario: Sixteen-byte identifier travels whole

- **WHEN** the publisher uses the identifier `CN_LOOP_1`
- **THEN** the frame carries all nine bytes and the daemon renders `CN_LOOP_1`

#### Scenario: Frame diagnostics contract

- **WHEN** `to_string()`, the free `to_string`, and `std::format` are applied to a `MetricFrame`
- **THEN** the member and free results are equal non-empty strings, and the formatter renders the same text

#### Scenario: Old layout is not accepted

- **WHEN** a raw payload of the previous 4488-byte `MetricFrame` layout is presented to the new decoder or sink replay
- **THEN** decoding/replay rejects it rather than reinterpreting bytes as the labels/gap layout

## ADDED Requirements

### Requirement: Explicit gap and reset frame publication

`Iceoryx2MetricSink` SHALL expose explicit cold-path `publish_frame` and/or `publish_batch` methods for bridge-generated `MetricFrame` records carrying gap/unavailable validity, using the same publisher, spool tap, notifier, and stamped header state as `on_event`; valid instrument values SHALL continue through `on_event` without allocation or blocking.

#### Scenario: Explicit gap frame reaches subscribers and spool

- **WHEN** a bridge publishes a gap `MetricFrame` through the explicit API while subscribers are attached and the spool is buffering
- **THEN** the frame is published or spooled with its labels/validity/reason/bounds intact and one notification is emitted per non-empty publication

#### Scenario: Explicit API rejects unstarted sink

- **WHEN** `publish_frame` is called before `start()`
- **THEN** it returns `NotInitialized` without touching transport or spool state
