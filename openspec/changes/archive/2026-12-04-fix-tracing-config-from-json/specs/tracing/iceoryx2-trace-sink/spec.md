# Spec Delta

## MODIFIED Requirements

### Requirement: Sink configuration and diagnostics

`Iceoryx2TraceSinkConfig` SHALL carry the service name, a non-empty application code of at most 16 bytes, and the subscriber buffer depth. It SHALL reject an empty or oversized service name and an empty, oversized, or malformed application code before creating any port. The configuration and the sink SHALL provide cold-path `to_string`, `std::formatter`, and non-throwing JSON; the sink SHALL serialize its state and deliberately omit deserialization. Missing or wrongly typed fields SHALL keep their prior value.

#### Scenario: Invalid configuration is rejected

- **WHEN** the service name is empty, or the application code is empty, malformed, or longer than 16 bytes
- **THEN** validation fails before any publisher or subscriber port is created

#### Scenario: Configuration round-trips through JSON

- **WHEN** a valid configuration is serialized and parsed back
- **THEN** every field equals the original value

#### Scenario: Missing fields keep their prior value

- **WHEN** a configuration holding non-default values is parsed from a valid JSON object that omits some fields
- **THEN** the omitted fields keep their prior values and the present fields are updated

#### Scenario: Sink diagnostics round-trip and format

- **WHEN** the sink's `to_string`, `to_json`, and `std::format("{}", sink)` are evaluated
- **THEN** the text and JSON name the service, application code, published, dropped, and hash-cache counters, the formatter matches `to_string`, and no `from_json` exists for the live sink
