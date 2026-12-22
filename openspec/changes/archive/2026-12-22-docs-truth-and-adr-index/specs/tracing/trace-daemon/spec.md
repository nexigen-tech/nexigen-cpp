# Spec Delta

## MODIFIED Requirements

### Requirement: Trace daemon configuration

`TraceDaemonConfig` SHALL carry span/recovery service names, recovery event name,
subscriber depth, drain interval, ring capacity in records, dump directory, maximum dump
count, recovery-trigger flag, application name, time-base segment name, and background
thread spec. It SHALL reject empty service/recovery/event names or names over 255 bytes,
out-of-range interval, non-positive ring capacity, relative dump directory, zero dump
limit, or empty, relative or over-255-byte time-base segment name.

#### Scenario: Invalid configuration is rejected before startup

- **WHEN** any required name is empty or a service/recovery/event name exceeds 255 bytes, the interval is out of range, the ring capacity is zero, the directory is relative, the dump limit is zero, or the time-base segment name is empty or relative
- **THEN** validation fails before any port, thread, or directory is created

#### Scenario: Valid configuration passes validation

- **WHEN** the defaults are validated
- **THEN** the result is success and every name, interval, capacity, and directory satisfies its bound
