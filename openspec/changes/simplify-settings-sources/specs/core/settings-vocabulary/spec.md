# Spec Delta

## MODIFIED Requirements

### Requirement: Settings source enumerates the merge layers

The system SHALL provide a `SettingsSource` enum with `Local`, `Environment`, and
`Computed` enumerators identifying which source produced a setting value or a
diagnostic: the optional local settings file, the environment overrides, or a
derived capacity check. It SHALL provide `to_string`/`from_string` with the
canonical lowercase names `local`, `environment`, `computed`, non-throwing ADL
`to_json`/`from_json` under `JSON_NOEXCEPTION=1`, and a `std::formatter`
specialization.

#### Scenario: Source names round-trip through text and JSON

- **WHEN** each `SettingsSource` value is rendered with `to_string`, formatted with
  `std::format`, written with `to_json`, and read back with `from_json`
- **THEN** the canonical lowercase name is recovered and the enumerator round-trips
  to the original value

#### Scenario: Unknown source spelling leaves the target unchanged

- **WHEN** `from_string` or `from_json` receives a name that is not a canonical
  enumerator spelling
- **THEN** `from_string` returns false (or `from_json` leaves the target unchanged)
  and no exception path is taken

### Requirement: Settings vocabulary is cold path only

`SettingsSource`, `SettingsPath`, and `SettingsDiagnostic` SHALL be cold-path
configuration types used only during initialization, diagnostics, and
serialization. They MAY allocate (`std::string`); they SHALL NOT be constructed,
read, or serialized on a producer, tick, snapshot, or sink hot path.

#### Scenario: Hot paths are untouched

- **WHEN** a subsystem is initialized from loaded settings and then runs its
  steady-state loop
- **THEN** no settings-vocabulary type is constructed or serialized inside the loop

## ADDED Requirements

### Requirement: Settings location names the single settings file

The system SHALL provide a `SettingsPath` struct with a single `file` string
member naming the settings file of one subsystem; an empty path SHALL disable the
file source. It SHALL provide member and free `to_string()`, a `std::formatter`
specialization, and non-throwing ADL `to_json`/`from_json` under
`JSON_NOEXCEPTION=1`.

#### Scenario: Location renders its file

- **WHEN** `to_string()` is called on a `SettingsPath` naming a logging file
- **THEN** the text contains that file path

#### Scenario: Location round-trips through JSON

- **WHEN** a `SettingsPath` is written with `to_json` and read back with `from_json`
- **THEN** the file path equals the original

#### Scenario: Hostile JSON leaves the location unchanged

- **WHEN** `from_json` receives a non-object, a mistyped field, or the legacy
  `global_file` key
- **THEN** the target is left unchanged and no exception path is taken

## REMOVED Requirements

### Requirement: Settings paths carry an explicit global/local pair

**Reason**: The settings model is reduced to one optional file per subsystem plus
environment overrides; the global layer and the two-file pair no longer exist.

**Migration**: Replace `SettingsPaths` with `SettingsPath`, drop the global file
from configuration and CLI, and read diagnostics that named `global` as the single
`local` file source.
