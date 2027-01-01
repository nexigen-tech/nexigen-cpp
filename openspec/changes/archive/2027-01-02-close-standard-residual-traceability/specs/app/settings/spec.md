# Spec Delta

## MODIFIED Requirements

### Requirement: Supervision settings are serializable

`SupervisionSettings` SHALL provide member and free `to_string()`, a `std::formatter`
specialization, non-throwing ADL `to_json` and a non-throwing static `from_json` factory
under `JSON_NOEXCEPTION=1`. A missing `supervision.json` file SHALL leave the settings
unloaded with empty fields and no diagnostic.

#### Scenario: Supervision settings render and serialize

- **WHEN** a populated `SupervisionSettings` is rendered with `to_string()`, `std::format("{}", s)`, and `to_json`
- **THEN** the text and JSON name every field (checkpoint, health, claim, function group, trigger) and the formatter output equals `to_string()`

#### Scenario: Missing file leaves supervision unloaded

- **WHEN** no `supervision.json` is present
- **THEN** the loader records `loaded = false`, leaves every field empty, and reports no diagnostic

#### Scenario: Hostile JSON leaves settings unchanged

- **WHEN** static `from_json` receives a non-object or wrong field types, or a document carrying extra fields
- **THEN** invalid input fails atomically without escaping under `JSON_NOEXCEPTION=1`, unknown fields are ignored while every present valid known field parses, and no field is corrupted
