# Spec Delta

## MODIFIED Requirements

### Requirement: Fixed-width ISO-8601 nanosecond formatting

The system SHALL format a signed UTC nanosecond count as exactly `YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ` — 30 characters plus a terminating NUL — into a caller-provided fixed buffer, with nine fractional digits, and SHALL never write beyond the buffer for any input in the signed 64-bit nanosecond domain. The reachable int64-ns years stay inside four decimal digits; the formatter SHALL clamp any out-of-range year defensively so the 30-character layout is preserved.

#### Scenario: Byte-exact rendering

- **WHEN** a known UTC nanosecond count is formatted
- **THEN** the buffer holds exactly the expected 30-character string ending in `Z` with a NUL at index 30

#### Scenario: Out-of-representable-range years clamp

- **WHEN** an input at the signed 64-bit nanosecond extremes is formatted and the defensive year clamp is applied
- **THEN** the year stays within the four-digit field width and the output keeps the exact 30-character layout

#### Scenario: Formatting touches no shared state

- **WHEN** formatting runs concurrently on several threads with independent buffers
- **THEN** each call completes correctly with no heap allocation and no dependency on timezone or locale state
