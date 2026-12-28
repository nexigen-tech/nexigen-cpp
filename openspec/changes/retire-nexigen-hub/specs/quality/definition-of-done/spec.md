# Spec Delta

## MODIFIED Requirements

### Requirement: Fuzzing covers parser and wire-format surfaces

Five fuzz targets SHALL exist: CANopen SDO/EDS, the nxrec/nxvid reader, MCAP
chunk decoding, settings JSON and schema descriptors. Each SHALL ship a
committed corpus and SHALL remain crash-free for 30 days.

#### Scenario: Every target runs

- **WHEN** the fuzz matrix executes
- **THEN** all five targets build and replay their committed corpora

#### Scenario: A crash fails the gate

- **WHEN** a target crashes or reports a sanitizer error
- **THEN** the gate exits non-zero and names the target

#### Scenario: Thirty days clean satisfies the bar

- **WHEN** a target has recorded no crash for 30 days
- **THEN** that target satisfies its part of the bar
