# Proposal

## Why

`JsonFileMetricSink` writes a flat, additive, line-oriented format that is deliberately write-only: there is no reader that parses it back into a `MetricRecord`. Two gaps follow. First, a double gauge whose value is a whole number is written by `std::to_chars` shortest form as `"value": 5`, so the `int`/`double` distinction is lost on any future read (a double `5.0` would parse back as an `int`). Second, there is no `from_json` for the flat schema, so a consumer that wants to replay or validate a `.jsonl` metrics file must hand-roll a parser.

## What Changes

- Write a double gauge value with an explicit decimal point (`5.0`) when the shortest form is integer-looking, so the `int`/`double` distinction survives a JSON parse. Histogram and statistics double fields are unaffected (their field names already imply `double`).
- Add `from_json_sink_record(const nlohmann::json&, MetricRecord&) noexcept` — a flat-schema reader named distinctly from the canonical nested `from_json` — that parses a sink record (identity, policies, and payload) back into a `MetricRecord`.
- Add a sink round-trip test: write a batch containing counter, int/double gauges (including a whole-number double), statistics, and histogram records, parse each line back, and assert the records round-trip exactly (including `is_double`).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `metrics/metric-sinks` — the JSON-file record payload: double gauge values carry an explicit decimal point, and a new requirement that sink records round-trip through the flat reader.

## Impact

- **Code**: `include/nexigen/metrics/json_file_metric_sink.hpp` (double formatting), `src/metrics/snapshot_format.cpp` (`from_json_sink_record`), `tests/metrics/sinks_test.cpp` (round-trip test).
- **Performance**: cold-path only; no hot-path change.
- **Memory / allocation**: none (the reader is `noexcept` and bounds-checked like the existing `from_json`).
- **Compatibility**: `5.0` and `5` are both valid JSON numbers, so existing JSON consumers are unaffected; only the text of whole-number double gauge fields changes.
