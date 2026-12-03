# Spec Delta

## MODIFIED Requirements

### Requirement: Calibration gates issuance

`Provider` SHALL provide `prepare() noexcept -> core::Status` that arms the issuance gate, and `acquire()` before a completed `prepare()` SHALL report `NotInitialized`. Each source SHALL be calibrated on the cold acquiring thread when issued, and a calibration failure SHALL surface through `acquire()` as the sampleable clock error.

#### Scenario: Prepared provider issues calibrated sources

- **WHEN** `prepare()` succeeds and `acquire()` is called
- **THEN** the issued source produces a monotonic-raw `Timestamp` immediately

#### Scenario: Issuance before prepare is rejected

- **WHEN** `acquire()` is called on a provider whose `prepare()` was never completed
- **THEN** the call reports `NotInitialized` and no source is issued

#### Scenario: Calibration failure is surfaced and retrievable

- **WHEN** a source's calibration clock read fails during `acquire()`
- **THEN** `acquire()` reports the failure and a later `acquire()` may calibrate another source and succeed
