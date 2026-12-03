# Spec Delta

## MODIFIED Requirements

### Requirement: Trace daemon configuration diagnostics

The configuration SHALL provide cold-path `to_string`, `std::formatter`, and a non-throwing JSON round-trip under `JSON_NOEXCEPTION=1`. Malformed input SHALL leave the parsed values unchanged, and a field that is missing or wrongly typed SHALL keep its prior value rather than being reset to the default.

#### Scenario: Configuration round-trips through JSON

- **WHEN** a valid configuration is serialized and parsed back
- **THEN** every field equals the original value and a hostile document leaves the parsed values unchanged

#### Scenario: Missing fields keep their prior value

- **WHEN** a configuration holding non-default values is parsed from a valid JSON object that omits some fields
- **THEN** the omitted fields keep their prior values and the present fields are updated

#### Scenario: Formatter matches the member diagnostic

- **WHEN** `std::format("{}", config)` and `config.to_string()` are evaluated
- **THEN** both produce the same text naming the services, interval, capacity, and directory
