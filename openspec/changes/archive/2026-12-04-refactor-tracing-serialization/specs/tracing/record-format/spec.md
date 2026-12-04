# Spec Delta

## MODIFIED Requirements

### Requirement: SpanAttribute deserialization is all-or-nothing

`SpanAttribute::from_json` SHALL reject the whole attribute if the key is missing or oversized, the type tag is unknown, or the value type does not match the tag. A rejected attribute SHALL leave the destination unchanged. A string value that exceeds the inline capacity SHALL be rejected and SHALL be counted through a process-wide diagnostic counter so the loss is visible.

#### Scenario: Int64 attribute round-trips

- **WHEN** a JSON object with `"key"="x"`, `"type"="int64"`, `"value"=-7` is parsed
- **THEN** the attribute stores key `"x"`, type `Int64`, and value `-7`

#### Scenario: String longer than inline capacity is rejected whole

- **WHEN** the JSON `value` string exceeds `attribute_inline_text_capacity`
- **THEN** the destination `SpanAttribute` is unchanged and the diagnostic drop counter increments
