# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `JsonFileMetricSink::render_record` writes a flat, additive record (`meter`/`version`/`metric`/`unit`/`kind`/`concurrency`/`access`/`reset` plus a flattened payload) using `core::FixedWriter` (`std::to_chars` shortest for numbers).
- A gauge's `value` is written via `append_i64` (int) or `append_double` (double). `append_double` writes the shortest round-trip form, so a whole-number double `5.0` is emitted as `5`, indistinguishable from the int `5`.
- There is no reader for the flat format; the canonical `from_json(MetricRecord)` reads the nested `identity` + `scalar`/`statistics`/`state`/`histogram` schema, which is a different layout.

## Goals / Non-Goals

**Goals:**

- A double gauge round-trips through the sink's JSON text without losing `is_double`.
- A flat-schema reader parses a sink record back into an equal `MetricRecord`.

**Non-Goals:**

- No change to the canonical nested `from_json`/`to_json` round-trip.
- No change to histogram/statistics double fields (their field names already imply `double`).
- No batch-level reader in this change (record-level only); a `.jsonl` line parser can be added later if a replay consumer appears.

## Decisions

### D1. Type-preserving double formatting for the gauge value

In `render_record`, write a double gauge with a trailing `.0` when the `std::to_chars` shortest form has no `.`, `e`, or `E` (i.e. it looks like an integer). A small sink-local helper formats the double into a scratch, checks the text, and appends `.0` when needed:

```text
5.0  -> "5"   (integer-like) -> "5.0"
5.5  -> "5.5" (has '.')      -> "5.5"
1e20 -> "1e+20" (has 'e')    -> "1e+20"
```

Histogram and statistics double fields keep `append_double` (shortest form) because the reader reads them as `double` regardless of the JSON number's textual form (`is_number()`).

**Why a sink-local helper and not a `FixedWriter` change:** `FixedWriter` is shared with the JSON sinks, whose consumers want the shortest form; the type-preserving `.0` is specific to the sink's int/double gauge union.

### D2. Flat reader `from_json_sink_record`

Add `void from_json_sink_record(const nlohmann::json& j, MetricRecord& out) noexcept` in `snapshot_format.cpp`, distinct from the canonical `from_json` to avoid an overload collision. It reads:

- identity: `meter` → `meter_name`, `version` → `meter_version`, `metric` → `metric_name`, `unit` → `unit` (via the bounded `detail::copy_name` path);
- policies: `kind`/`concurrency`/`access`/`reset` (via `core::mandate::read_enum`);
- payload by `kind`:
  - Counter: `value` → `scalar.counter`.
  - Gauge: `value` → `scalar.gauge_int`/`is_double = false` when `is_number_integer()`, else `scalar.gauge_double`/`is_double = true`.
  - DescriptiveStatistics: `count`/`min`/`max`/`mean`/`std`/`ignored_samples`/`dropped_samples`.
  - State: `value` (string) → `state.value`.
  - Histogram kinds: `count`/`sum`/`min`/`max`/`p50`/`p90`/`p99`/`p999`/`ignored_samples`/`zero_count`/`effective_scale`/`configured_scale`/`bucket_count`/`buckets_lower[]`/`buckets_count[]`.

It is `noexcept` and uses the same type-checked `read_*` helpers as the canonical `from_json`, so it is safe under `JSON_NOEXCEPTION=1`.

### D3. Round-trip test

Extend `tests/metrics/sinks_test.cpp`: write a batch with a counter, an int gauge, a whole-number double gauge (`5.0`), a fractional double gauge (`5.5`), a statistics record, and a histogram record; parse the emitted line's records with `from_json_sink_record`; and assert each `MetricRecord` equals the original, including `is_double` for the double gauges.

## Risks / Trade-offs

- **[Format change]** whole-number double gauges now emit `5.0` instead of `5`. → Mitigation: both are valid JSON numbers, so JSON consumers are unaffected; the change is confined to the gauge `value` text.
- **[Reader drift]** `from_json_sink_record` must stay in lockstep with `render_record`. → Mitigation: the round-trip test pins both, so a field added to one but not the other fails the test.
- **[Overload collision]** the flat reader must not collide with the canonical `from_json(MetricRecord)`. → Mitigation: a distinct function name (`from_json_sink_record`).

## Migration Plan

1. Add the gauge double `.0` helper in `render_record`; run the sink tests.
2. Add `from_json_sink_record`; build.
3. Add the round-trip test; run Debug + ASan.
4. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.
