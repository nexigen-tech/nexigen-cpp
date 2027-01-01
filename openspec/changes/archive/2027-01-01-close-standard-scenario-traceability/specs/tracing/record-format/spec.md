# Spec Delta

## MODIFIED Requirements

### Requirement: SpanAttribute deserialization is all-or-nothing

`SpanAttribute::from_json` SHALL reject the whole attribute if the key is missing or oversized, the type tag is unknown or not in the canonical case-sensitive vocabulary (`Int64`, `Uint64`, `Double`, `Bool`, `String`), or the value type does not match the tag. A rejected attribute SHALL leave the destination unchanged. A string value that exceeds the inline capacity SHALL be rejected and SHALL be counted through a process-wide diagnostic counter so the loss is visible.

#### Scenario: Int64 attribute round-trips

- **WHEN** a JSON object with `"key"="x"`, `"type"="Int64"`, `"value"=-7` is parsed
- **THEN** the attribute stores key `"x"`, type `Int64`, and value `-7` while a lowercase `"int64"` tag is rejected unchanged

#### Scenario: String longer than inline capacity is rejected whole

- **WHEN** the JSON `value` string exceeds `attribute_inline_text_capacity`
- **THEN** the destination `SpanAttribute` is unchanged and the diagnostic drop counter increments

### Requirement: Validated tracer provider config reads the background pool safely

`ValidatedTracerProviderConfig::from_json` SHALL validate numeric fields against the generated schema and the builder bounds, SHALL read an optional `background_cpus` CPU array into the provider's background pool, and SHALL ignore the legacy `worker_thread` object and `core_mask` value. It SHALL leave unspecified fields at their current values and reject out-of-range values with `InvalidArgument`.

#### Scenario: Background CPU array sets the pool

- **WHEN** `background_cpus` is present as a valid CPU array
- **THEN** the parsed provider config carries that set and other fields keep their current values

#### Scenario: Legacy core_mask is ignored

- **WHEN** only `core_mask` is present as an unsigned number
- **THEN** the background pool stays unchanged instead of deriving CPUs from the mask

#### Scenario: Out-of-range poll interval is clamped

- **WHEN** `worker_poll_interval_us` exceeds `UINT32_MAX`
- **THEN** schema validation rejects the document with `InvalidArgument` before any clamping occurs, and values within the valid range are parsed normally
