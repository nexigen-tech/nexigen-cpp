# Spec Delta

## MODIFIED Requirements

### Requirement: JsonFileTraceSink rotation and rate limiting

`JsonFileTraceSink` SHALL support hourly and daily rotation policies: when the UTC window of incoming spans changes, the sink closes the current file and opens the next, named by the configured path prefix plus the window's UTC hour or date; and SHALL support an output rate limit — a configurable maximum spans per window — where spans beyond the budget are not written and counted, and a drop summary line with the exact count is emitted at the window boundary before further records land. Only spans that were successfully written SHALL consume the per-window budget; a scratch overflow or failed write SHALL NOT consume a token.

#### Scenario: Rotation files are named by their UTC window

- **WHEN** spans are drained under the `Hourly` policy, and separately under the `Daily` policy
- **THEN** the active file's name embeds the current UTC hour (and date) for `Hourly`, and the current UTC date for `Daily`, and spans continue into a new file after the window changes

#### Scenario: Rotation can be disabled

- **WHEN** the rotation policy is `None`
- **THEN** all spans land in the single configured file for the sink's lifetime

#### Scenario: Rate limiting drops with an exact summary

- **WHEN** a burst exceeding the configured per-window budget is drained and the window then rolls over
- **THEN** only the budgeted spans are written as JSON lines, the excess is not written, and the file contains a drop summary line naming the exact dropped count before any subsequent window's records

#### Scenario: A failed write does not consume rate budget

- **WHEN** a span overflows the JSONL scratch and the next span fits the per-window budget
- **THEN** the overflowing span is discarded without consuming a token, the next span is written, and only a following span is rate-limited

#### Scenario: Unthrottled sinks write everything

- **WHEN** no rate limit is configured
- **THEN** every drained span lands in the file and no summary lines appear
