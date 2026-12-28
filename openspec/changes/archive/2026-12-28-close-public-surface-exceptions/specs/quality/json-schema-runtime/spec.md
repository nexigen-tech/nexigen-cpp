# Spec Delta

## MODIFIED Requirements

### Requirement: Generator and gates enforce the shared runtime and compact generated surface

The generator, manifests and gates SHALL emit and verify paired deterministic
owner headers/units, require shared runtime aliases in declaration headers and
tables/definitions in compiled units, reject edited output or engine copies,
report zero engine copies plus header/unit volume, and keep manifest,
field-coverage, conformance and contract gates green.

#### Scenario: Regeneration is deterministic and refreshes all outputs

- **WHEN** `generate_json_schema_contracts.py --root . --write` runs twice, then `--check` and `check_json_contract_generated.py --root . --report` run
- **THEN** all ten production headers, ten compiled units, production manifest v3 and test-support descriptors are byte-identical across runs, include no timestamps/host paths, report the same 24 validators/26 profiles/1 normalizer/9 owners and pass freshness/parity checks

#### Scenario: Hand edits and engine reintroduction fail closed

- **WHEN** a fixture edits a declaration in a generated header, a table row in a compiled unit, drops the shared runtime include, or reintroduces an inline `validate_node`/`PathBuffer`/`kMaxRefDepth` engine block into either owner output
- **THEN** the drift/guard gate fails naming the owner, schema, file and offending symbol, token or table field, and generation leaves outputs untouched on invalid input

#### Scenario: Shared-runtime guard and report show one runtime and zero engine copies

- **WHEN** the generated-output guard and report run
- **THEN** every owner declaration header references the single `nexigen::core::json_schema` runtime, every compiled owner unit owns its tables/definitions, the report prints `production_runtime=nexigen/core/json_field.hpp`, `production_engine_copies=0`, `production_header_lines`, `production_unit_lines` and `production_lines`, header total is at most 800 lines and unit total at most 8 000 lines, and generator/gate tests cover missing include, header table/body leakage, forbidden engine tokens and over-threshold cases

#### Scenario: COM-free, tools-off and link-graph configurations stay valid

- **WHEN** the project configures/builds COM-free and tools-off (tests/probe disabled as applicable), and link-graph/ownership gates run
- **THEN** the shared core runtime is always built once in `nexigen_core`, enabled owner generated units compile in their existing targets, COM-free/tools-off conformance closes observe/probe/com validators through generated unit sources without adding tool targets, no generated header is installed or included cross-module, no new CMake target/link edge appears, and configure baselines match the updated owner targets

### Requirement: Generated production schema validation uses one shared private runtime

Production config-schema validation SHALL use one hand-written private runtime
declared in existing `nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers SHALL contain only
shared-runtime aliases and declarations, while compiled generated owner units
own descriptor tables and out-of-line `validate_*`/`normalize_*` definitions
with no engine definitions and no new public header/module/target/CLI.

#### Scenario: Shared runtime lives in the existing core header and unit

- **WHEN** `include/nexigen/core/json_field.hpp`, `src/core/json_field.cpp` and `nexigen_core` are inspected
- **THEN** `nexigen::core::json_schema` declares the descriptor types, constants, `ValidationFailure`, `validate_descriptor` and `normalize_lowercase_path`, their definitions exist once in `src/core/json_field.cpp`, `nexigen_core` provides them, and every owner module/tool target that includes a generated validator already links `nexigen_core` without new targets or module edges

#### Scenario: Generated production headers are declaration-only

- **WHEN** the ten owner generated `json_schema_validation.hpp` headers are inspected
- **THEN** each includes `<nexigen/core/json_field.hpp>`, aliases `ValidationFailure` to the shared type, contains per-schema markers and declarations of every `validate_<schema>`, profile validator and normalizer symbol, and contains no `constexpr` table, descriptor array, `namespace detail` table alias, function body or `validate_node`/`PathBuffer`/`kMaxRefDepth` engine copy

#### Scenario: Generated header volume drops below the compact ceiling

- **WHEN** the ten generated production headers and ten compiled units are counted after regeneration
- **THEN** the header total is at most 800 lines (down from 5 446 headers), the compiled unit total is at most 8 000 lines, each pair has one compiled definition per owner, the regenerated manifest is `# production_descriptors 3` with source paths and updated header/source bytes, and measured totals are recorded in ADR 0126

#### Scenario: Validation behavior and parity stay identical

- **WHEN** the Python oracle engine, conformance parity corpus, all 28 schemas, 24 validators, 26 profiles and 1 normalizer run against the shared C++ runtime through compiled owner units
- **THEN** accept/reject decisions, first-failure `path` and `keyword` order, allow-empty descriptor views, lowercase normalization, profile `sha256` values and all 62 valid / 114 invalid golden examples match the pre-change behavior byte-for-byte

#### Scenario: Surface, privacy and layering stay unchanged

- **WHEN** public-surface, install-surface, build-budget, header-size, json-free, layering and link-graph gates run
- **THEN** public headers stay 500 (553 total, 53 detail), `source_cpp` is 283 (eight new owner generated units), `header_ratio` lowers to 500/522 = 0.9578544061302682, modules stay 19 and CLI 23, no new public header/target/module/edge is added, generated headers/units remain private owner-local and never installed or cross-module included, and direct JSON carriers stay 6
