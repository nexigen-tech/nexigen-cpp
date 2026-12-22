# Spec Delta

## MODIFIED Requirements

### Requirement: nlohmann_json build integration

The build SHALL obtain nlohmann::json — the only permitted JSON library, exactly v3.12.0
(mandate 12 in `openspec/config.yaml`) — via `find_package(nlohmann_json 3.12.0 EXACT
QUIET)` with a pinned v3.12.0 FetchContent fallback, link it as an INTERFACE dependency
reachable from `nexigen::core` (and transitively from `nexigen::chrono` and
`nexigen::logging`), and publicly define `JSON_NOEXCEPTION=1` so every consumer compiles
under the project-wide `-fno-exceptions` mandate.

#### Scenario: Configure succeeds without a system package

- **WHEN** the project is configured on a machine with no nlohmann_json installed
- **THEN** FetchContent provides the header-only dependency and configuration completes

#### Scenario: An installed package of a different version does not win over the pin

- **WHEN** the project is configured on a machine where nlohmann_json is installed at a version other than 3.12.0 (for example 3.11.x)
- **THEN** `find_package` with `EXACT` rejects it and configuration falls back to the pinned v3.12.0 FetchContent archive

#### Scenario: JSON headers compile without exceptions

- **WHEN** any translation unit includes a nexigen enum header and compiles with `-fno-exceptions`
- **THEN** compilation succeeds with `-Werror` because `JSON_NOEXCEPTION=1` is defined publicly

### Requirement: Manifest and config deserialization uses a shared field vocabulary

Cold-path `from_json` readers SHALL use shared `nexigen::core::detail` helpers
(`read_string`, `read_bool`, `read_signed<T>`, `read_unsigned<T>`, `read_object`,
`collect_array`, `collect_object_array`, `read_fixed_string`, `read_fixed_bytes`) and
`nexigen::core::mandate::read_enum` for optional string, bool, integer, object and
object arrays. New code SHALL NOT add probe lambdas or `find` → `is_<type>` → `get`
chains. Duplicate `sys_helpers.hpp` readers SHALL be removed and call sites migrated.

#### Scenario: Missing field leaves the destination untouched

- **WHEN** a helper is asked for a field absent from the JSON object
- **THEN** it writes nothing to the destination and reports the field as absent to the caller

#### Scenario: Wrong-typed field is ignored

- **WHEN** a helper is asked for a string but the field holds a number, or for a boolean but the field holds a string
- **THEN** the destination keeps its previous value and no exception path is taken

#### Scenario: Object and array composition keep the current semantics

- **WHEN** a deserializer composes helpers for a nested object or an array of objects
- **THEN** it applies the same accept/reject rule the type applies today: a non-object element rejects the whole collection, while a missing or wrong-typed individual field preserves that element's default value

#### Scenario: The field vocabulary has a single definition site

- **WHEN** the field-extraction helpers are searched across the public headers
- **THEN** `read_string`, `read_bool`, `read_signed<T>`, `read_unsigned<T>`, `read_object`, `collect_array`, `collect_object_array`, `read_fixed_string` and `read_fixed_bytes` are defined only in `nexigen::core::detail`, and `read_enum` only in `nexigen::core::mandate`

#### Scenario: Enum fields are read through the shared reader

- **WHEN** a manifest or config deserializer reads an enum-typed field of a JSON object
- **THEN** it obtains the value through `nexigen::core::mandate::read_enum` rather than a hand-written `find` → `is_string` → `from_string` chain
