# Spec Delta

## MODIFIED Requirements

### Requirement: Invalid sink configuration degrades to best effort

Legacy `sink` blocks are outside the chrono provider contract: a `sink` value that is not an object, a non-string `path`, or any other sink content SHALL be ignored without a diagnostic, SHALL NOT open, create, or validate any path, and MUST NOT abort or throw; the remaining provider fields SHALL still load.

#### Scenario: Non-object sink keeps the previous sink

- **WHEN** the settings file sets `sink` to a number or array
- **THEN** the value is ignored without a diagnostic, no sink configuration is materialized, and the loader still populates merged provider fields

#### Scenario: Wrong path type keeps the previous path

- **WHEN** the settings file sets `sink.path` to a number
- **THEN** no diagnostic is recorded and no sink path is configured

#### Scenario: Sink path is not touched during load

- **WHEN** a settings file names a sink path whose directory does not exist
- **THEN** loading succeeds without creating the file or directory and the path is not retained

### Requirement: Sink configuration is part of chrono settings serialization

`chrono::Settings` `to_string()` and `to_json` output SHALL report only provider fields, loaded flags and diagnostics, omitting any sink member; `to_string()` reports `sink=none` and its `std::formatter` rendering SHALL equal `to_string()`. `chrono::Settings` SHALL provide `to_json` only and SHALL NOT provide `from_json`; `make_validated_provider_config` SHALL leave any legacy sink content out of `ValidatedProviderConfig`.

#### Scenario: Chrono sink renders and serializes

- **WHEN** `to_string()`, `std::format("{}", settings)`, and `to_json` are evaluated on a `chrono::Settings` loaded from a file carrying a legacy `sink` block
- **THEN** the text reports `sink=none`, the formatted text equals `to_string()`, and the JSON contains no sink fields

#### Scenario: Applying settings ignores the sink

- **WHEN** `make_validated_provider_config` maps settings loaded with a legacy `sink` block into a `ValidatedProviderConfig`
- **THEN** the provider config receives only the provider fields and no sink data

#### Scenario: Loader output still has no from_json

- **WHEN** the test translation unit checks for `from_json` on `chrono::Settings`
- **THEN** the overload remains absent and a compile-time assertion pins that contract

### Requirement: Chrono settings carry the file sink configuration

`chrono::Settings` SHALL NOT contain a `sink` member: legacy `sink` blocks in the settings file SHALL be ignored. A default-constructed settings value renders `sink=none` and omits sink from JSON; an empty path or absent sink block SHALL NOT be a diagnostic.

#### Scenario: Sink loads from the settings file

- **WHEN** the chrono settings file sets `sink.path` to `chrono.jsonl` and `sink.append` to `false`
- **THEN** the loader ignores the legacy sink block without a diagnostic and still loads the merged provider settings

#### Scenario: Absent sink block leaves an unconfigured sink

- **WHEN** the settings file contains no `sink` object
- **THEN** the merged settings report no sink configuration and provider defaults apply

#### Scenario: Empty path is accepted as unconfigured

- **WHEN** the settings file sets `sink.path` to an empty string
- **THEN** the loader records no diagnostic and still populates the merged provider settings

### Requirement: Sink fields follow file precedence

Legacy sink fields SHALL NOT be merged; the documented `NEXIGEN_CHRONO_*` environment overrides SHALL apply only to provider options and SHALL NOT materialize sink data. Sink configuration is outside the chrono settings contract and instance-directory fallback is handled by `app/telemetry-layout`.

#### Scenario: File sets the sink path

- **WHEN** the chrono settings file sets `sink.path` to `b.jsonl`
- **THEN** the loader records no diagnostic and the merged provider settings remain unchanged by the ignored sink path

#### Scenario: Absent sink field keeps the default

- **WHEN** the settings file sets only `sink.path`
- **THEN** no sink fields are materialized and the merged provider defaults remain

#### Scenario: Environment overrides do not touch the sink

- **WHEN** a file sets `sink.path` and `NEXIGEN_CHRONO_COLLECT_INTERVAL_NS` is also set
- **THEN** the interval override applies to `options` and no sink data is produced or modified
