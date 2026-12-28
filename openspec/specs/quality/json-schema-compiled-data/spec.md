# quality/json-schema-compiled-data Specification

## Purpose
Move production JSON-schema descriptor tables and validator/normalizer
definitions into paired private owner-local compiled units, keep generated
headers declaration-only, and enforce compact surfaces, ownership and behavior
without changing schemas or public contracts (ADR 0126).

## Requirements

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
- **THEN** it includes `<nexigen/core/json_field.hpp>`, aliases `ValidationFailure` to the shared `nexigen::core::detail::json_schema` type, retains per-schema markers and declares every `validate_<schema>`, profile validator and normalizer symbol, and contains no `constexpr` tables, `kNodes_`/`kSchema_`/`kStrings_` data, `namespace detail` tables, function bodies or engine tokens

#### Scenario: Compiled units own descriptor tables and definitions

- **WHEN** each generated production `.cpp` is inspected
- **THEN** it includes its owner header, defines the owner `constexpr` descriptor tables with `// fields:`, `// property:`, `// node:` and `// profile:` markers, defines every declared validator/normalizer out of line with `noexcept` delegating to `detail::validate_descriptor`/`detail::normalize_lowercase_path`, and contains no inline validation engine or `validate_node`/`PathBuffer`/`kMaxRefDepth` copy

#### Scenario: Generated units stay private and owner-local

- **WHEN** layering, install-surface, public-surface and CMake ownership checks run
- **THEN** no generated production file exists under `include/nexigen/` or is installed, owner parser translation units include only their own header, each generated `.cpp` belongs to its existing owner target, no cross-module generated include or new target, module, CLI tool or link edge appears, and the recorder mirror stays in `nexigen::recorder` without including exec

### Requirement: Header and compiled generated surfaces have two-tier line ceilings

The generated header surface SHALL stay at or below 800 total lines and the
compiled generated unit surface at or below 8 000 total lines, enforced
fail-closed by the generator/gate; headers SHALL reject descriptor tables or
function bodies and both outputs SHALL reject inline validation-engine tokens.

#### Scenario: Measured header and unit volumes stay below ceilings

- **WHEN** `check_json_contract_generated.py --root . --report` runs on the regenerated tree
- **THEN** the ten declaration headers total at most 800 lines (expected near 400), the ten compiled units total at most 8 000 lines (expected near 5 370), both are positive and bounded, engine copies are zero, and per-owner measured counts are recorded in ADR 0126

#### Scenario: Oversized header or unit fails closed

- **WHEN** a fixture makes the combined header lines exceed 800 or the combined compiled unit lines exceed 8 000
- **THEN** the generated-output gate exits non-zero naming the header/unit surface, owner, measured line count and ceiling without treating the tree as clean

#### Scenario: Tables or definitions in a header fail closed

- **WHEN** a fixture adds a `constexpr` descriptor table, `kNodes_`/`kSchema_` array, `namespace detail` table alias or inline validator body to a generated production header
- **THEN** the guard exits non-zero naming the owner, header, offending token or body and forbidding generated table/definition content in headers

#### Scenario: Engine reintroduction in either output fails closed

- **WHEN** a fixture reintroduces `validate_node(`, `PathBuffer`, descriptor struct definitions, inline `validate_descriptor`, `kMaxRefDepth` or an inline engine copy into a generated header or compiled unit
- **THEN** the guard exits non-zero naming the owner, file and offending engine token, while valid outputs report `production_engine_copies=0`

### Requirement: Generator emits paired deterministic outputs and manifest v3

The generator SHALL emit deterministic paired owner header/unit outputs and
production manifest `# production_descriptors 3` with a `source` column and
unchanged profile `sha256` digests; check mode SHALL reject stale or
hand-edited outputs and invalid schemas SHALL leave every output untouched.

#### Scenario: Write mode emits paired outputs and manifest v3

- **WHEN** `generate_json_schema_contracts.py --root . --write` runs on the repository
- **THEN** it emits ten production headers and ten compiled units plus unchanged test-support descriptor outputs and `tools/json-contracts/generated/json_schema_production_descriptors.tsv` with header `# production_descriptors 3` and 12 columns including `source`, 26 rows, matching owner header/source paths, and profile `sha256` values equal to baseline

#### Scenario: Paired outputs are deterministic and portable

- **WHEN** the generator runs twice and `--check` / `check_json_contract_generated.py --root . --report` run
- **THEN** all production headers, compiled units, test-support outputs and manifests are byte-identical across runs, contain no host paths or timestamps, report 24 validators/26 profiles/1 normalizer/9 owners plus header/unit/total line counts, and pass freshness checks

#### Scenario: Drift in either paired file or manifest fails closed

- **WHEN** a schema or profile changes without regeneration, or a fixture hand-edits a descriptor row/declaration in a header, a table row in a compiled unit, or the manifest `source`/`header`/`sha256` field
- **THEN** the drift gate exits non-zero naming the schema, owner, stale `.hpp`/`.cpp`/manifest path and field or symbol without rewriting outputs

#### Scenario: Invalid schema fails generation without partial writes

- **WHEN** a schema uses an unsupported keyword, non-local `$ref`, malformed metadata or mismatched `x-nexigen-schema`
- **THEN** generation exits non-zero naming schema, file and keyword while existing headers, compiled units, manifests and test-support outputs remain byte-identical

### Requirement: CMake and test ownership preserve existing configurations

Generated owner units SHALL compile into existing owner targets and test link
closure SHALL resolve all owner validators in COM-free and tools-off
configurations; configure baselines and coverage exclusions SHALL match the
new units without adding targets, modules, CLI tools, link edges or install
artifacts.

#### Scenario: Existing owner targets compile generated units

- **WHEN** target source lists and CMake files are inspected
- **THEN** `nexigen_app`, `nexigen_chrono`, `nexigen_exec_manifest`, `nexigen_logging`, `nexigen_metrics`, `nexigen_recorder`, `nexigen_tracing`, `nexigen_observe_model` and `nexigen_probe_core` list their owner generated `.cpp`, `nexigen_com` picks up its unit through its `GLOB_RECURSE`, no generated `.hpp` is a CMake source entry, and no new target/module/CLI/link edge or install rule appears

#### Scenario: Conformance targets resolve generated units in COM-free and tools-off builds

- **WHEN** tests configure and build with COM off and with probe/observe disabled or enabled
- **THEN** `nexigen_json_schema_conformance_tests` and observe conformance compile/link the com, observe and probe generated units as needed without adding tool targets, all ten owner validators resolve in every supported configuration, and no duplicate-definition link failure occurs

#### Scenario: Configure baselines match generated units

- **WHEN** the COM and COM-free configure-baseline fixtures are regenerated and compared
- **THEN** every built owner target's `SOURCES` row includes its generated `.cpp` (com and observe_model only where enabled; probe absent while opt-in is OFF), `check_configure_baseline.py` passes for both fixtures, and packaging/install surface rows are unchanged

#### Scenario: Coverage excludes compiled generated units with valid reasons

- **WHEN** `cmake/coverage-exclusions.tsv` and coverage runs are inspected
- **THEN** the stale generated `.hpp` exclusion rows are replaced by `src/*/generated/json_schema_validation.cpp` and `tools/*/src/generated/json_schema_validation.cpp` rows with ADR 0110/0126 rationale, coverage exclusion validation passes, and both coverage tiers meet unchanged floors

### Requirement: Behavior, budgets, traceability and verification remain green

Validation behavior, profile/normalizer semantics, diagnostics, layout, schemas,
contracts and public surface SHALL remain unchanged while `source_cpp` becomes
283 and `header_ratio` lowers to 500/522; the new capability SHALL bind 20
scenarios at floor 100.0 with ADR 0126 and complete sequential verification.

#### Scenario: Validation behavior and profile semantics stay byte-equivalent

- **WHEN** compatibility, field-coverage and conformance/parity suites run after regeneration
- **THEN** all 28 schemas (24 config), 62 valid/114 invalid examples, 24 validators/26 profiles/1 normalizer, 1 141 paths/2 365 coverage rows/76 probes, node/field/required counts, `ValidationFailure` layout, first-failure path/keyword order, allow-empty/lowercase behavior, diagnostics and `JSON_NOEXCEPTION=1` noexcept behavior equal the baseline

#### Scenario: Surface and build budget update only for compiled generated units

- **WHEN** facts, build-budget, JSON-free, public-surface, closure and header gates run
- **THEN** modules stay 19, headers 553 (500 public + 53 detail), CLI 23, `source_cpp` is 283, `header_ratio` is 500/522 = 0.9578544061302682 (lowered with ADR 0126 from 0.9765625), JSON reach 1.4 % (7/500), direct carriers 6, JSON-free 219, closure >50 = 2, contracts 14 and `public-surface.tsv` 6 rows stay unchanged

#### Scenario: Traceability, facts and documentation bind the change

- **WHEN** traceability, scenario-map, ratchet, facts and docs gates run after archive
- **THEN** `quality/json-schema-compiled-data` is bound 20/20 at floor 100.0 (all capabilities meet floors), facts are modules 19, headers 553 (500+53 detail), `source_cpp` 283, CLI 23, capabilities 244, requirements 1 911, scenarios 5 836, ADRs 125, archived changes 417, ADR 0126/README/CHANGELOG/AGENTS/config/glossary and active schema/quality/architecture docs describe paired outputs and manifest v3, and docs links/spec consistency/facts gates pass

#### Scenario: Final sequential verification and full matrix pass

- **WHEN** implementation verification runs strict OpenSpec validation, static quality gates, targeted schema/config/conformance tests, CI tier, both coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` sequentially one job at a time
- **THEN** every step/cell passes with zero failures and only existing named skips, temporary-copy negative fixtures fail closed, no coverage/ratchet/traceability floor or unchanged budget ceiling is lowered, only generator/generated units/CMake/test-fixture/docs records changed and the worktree is clean
