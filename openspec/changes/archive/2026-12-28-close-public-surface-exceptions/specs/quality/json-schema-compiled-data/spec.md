# Spec Delta

## MODIFIED Requirements

### Requirement: Generated production schema data is compiled in owner-local units

Production schema descriptor tables and `validate_*`/`normalize_*` definitions
SHALL live in private owner-local generated
`generated/json_schema_validation.cpp` units, one per owner including the
recorder mirror; generated headers SHALL contain only shared-runtime
includes/aliases, schema markers and matching declarations.

#### Scenario: Each owner has a declaration header and compiled unit

- **WHEN** generated owner production outputs are listed
- **THEN** ten `generated/json_schema_validation.hpp` and ten sibling `generated/json_schema_validation.cpp` pairs exist for app, chrono, com, exec, logging, metrics, recorder (mirror), tracing, observe and probe, with matching `nexigen::<owner>::generated_json_schema` namespaces, schema/profile symbols and deterministic paths

#### Scenario: Generated headers are declaration-only

- **WHEN** each generated production `.hpp` is inspected
- **THEN** it includes `<nexigen/core/json_field.hpp>`, aliases `ValidationFailure` to the shared `nexigen::core::json_schema` type, retains per-schema markers and declares every `validate_<schema>`, profile validator and normalizer symbol, and contains no `constexpr` tables, `kNodes_`/`kSchema_`/`kStrings_` data, `namespace detail` tables, function bodies or engine tokens

#### Scenario: Compiled units own descriptor tables and definitions

- **WHEN** each generated production `.cpp` is inspected
- **THEN** it includes its owner header, defines the owner `constexpr` descriptor tables with `// fields:`, `// property:`, `// node:` and `// profile:` markers, defines every declared validator/normalizer out of line with `noexcept` delegating to `detail::validate_descriptor`/`detail::normalize_lowercase_path`, and contains no inline validation engine or `validate_node`/`PathBuffer`/`kMaxRefDepth` copy

#### Scenario: Generated units stay private and owner-local

- **WHEN** layering, install-surface, public-surface and CMake ownership checks run
- **THEN** no generated production file exists under `include/nexigen/` or is installed, owner parser translation units include only their own header, each generated `.cpp` belongs to its existing owner target, no cross-module generated include or new target, module, CLI tool or link edge appears, and the recorder mirror stays in `nexigen::recorder` without including exec
