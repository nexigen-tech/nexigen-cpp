# Spec Delta

## ADDED Requirements

### Requirement: Console truncation is counted and reported

When the rendered message or assembled line fills the fixed console buffers,
`ConsoleSink` SHALL write the truncated line, increment its skipped-record count,
and latch the loss so the next `flush()` returns `ErrorCode::SystemError` and
clears the report. The writer SHALL NOT allocate.

#### Scenario: Long message is written truncated and reported once

- **WHEN** a record's rendered message exceeds the console message scratch and a
  flush barrier follows
- **THEN** the truncated line is written, `skipped_records()` grew by one, the
  next `flush()` returns `SystemError`, and the following flush returns OK

#### Scenario: Long line is counted without blocking the producer

- **WHEN** the assembled line fills the console line buffer while producers keep
  logging
- **THEN** producers never block, `skipped_records()` grows, and the loss is
  reported by the next flush
