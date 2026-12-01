# Spec Delta

## ADDED Requirements

### Requirement: Console truncation preserves UTF-8 boundaries

When a fixed console buffer truncates a rendered message or assembled line,
`ConsoleSink` SHALL cut at a UTF-8 code-point boundary, write the prefix, and
still count and report the loss. It SHALL NOT append a partial multi-byte
sequence.

#### Scenario: Cyrillic message is cut at a code-point boundary

- **WHEN** a long UTF-8 message fills the console message or line buffer
- **THEN** the written prefix ends at a complete code point, the skipped counter
  grows, and the next flush reports the loss

#### Scenario: Truncated metadata does not split a sequence

- **WHEN** a long file/function field fills the line buffer
- **THEN** the appended prefix ends at a complete code point and the truncation
  is counted once for the record
