# Spec Delta

## REMOVED Requirements

### Requirement: Production schema validation uses one shared private runtime

**Reason**: Replaced by the declaration-header/compiled-unit runtime
requirement so generated production headers stay declaration-only and tables
live in owner compiled units.

**Migration**: Use `Generated production schema validation uses one shared private runtime`
with declaration-only headers and paired owner `.cpp` units; no public API
migration is required.

## ADDED Requirements

### Requirement: Generated production schema validation uses one shared private runtime

Production config-schema validation SHALL use one hand-written private runtime
declared in existing `nexigen/core/json_field.hpp` and compiled once in
`src/core/json_field.cpp`; generated owner headers SHALL contain only
shared-runtime aliases and declarations, while compiled generated owner units
own descriptor tables and out-of-line `validate_*`/`normalize_*` definitions
with no engine definitions and no new public header/module/target/CLI.

#### Scenario: Shared runtime lives in the existing core header and unit

- **WHEN** `include/nexigen/core/json_field.hpp`, `src/core/json_field.cpp` and `nexigen_core` are inspected
- **THEN** `nexigen::core::detail::json_schema` declares the descriptor types, constants, `ValidationFailure`, `validate_descriptor` and `normalize_lowercase_path`, their definitions exist once in `src/core/json_field.cpp`, `nexigen_core` provides them, and every owner module/tool target that includes a generated validator already links `nexigen_core` without new targets or module edges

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

## MODIFIED Requirements

### Requirement: The shared runtime preserves layout, diagnostics and cold-path guarantees

The shared runtime SHALL preserve `ValidationFailure` layout (`char
path[256]`, `char keyword[64]`), first-failure path/keyword order,
`noexcept`/`-fno-exceptions` behavior, bounded depth/ref/limits,
partial/allow-empty/lowercase profile semantics, and cold-path
no-file/no-Python/no-schema-runtime guarantees without hot-path or allocation
changes.

#### Scenario: Failure layout and first-failure order are preserved

- **WHEN** strict, partial and manifest validators fail on type, required, additionalProperties, enum, const, branch, bound, length, pattern and array errors
- **THEN** their bounded `path`/`keyword` buffers and deterministic first-failure order match the baseline generated-validator results and the Python oracle

#### Scenario: Full, partial, manifest and lowercase profiles match baseline

- **WHEN** parity and loader tests exercise `full`, `partial`, `manifest`, `allow_empty` and `lowercase` profiles through compiled owner units and the shared runtime
- **THEN** every previously accepted document remains accepted, every invalid document is rejected with the same path/keyword and structured diagnostics, and the suite-manifest normalizer/recorder manifest profile produce identical JSON

#### Scenario: Hostile and deep documents fail bounded without throwing

- **WHEN** hostile JSON values, oversized paths/keywords and deeply nested or cyclic reference inputs reach the shared runtime through generated owner units
- **THEN** validation returns normally under `-fno-exceptions`/`JSON_NOEXCEPTION=1`, emits bounded paths/keywords without throwing, aborting, reading schema files or invoking Python, and respects the `kMaxRefDepth` bound

#### Scenario: Hot paths, runtime binaries and diagnostics stay unchanged

- **WHEN** latency, allocation-trap, rpath/install, link-graph and parser diagnostics suites run
- **THEN** no validation code enters real-time hot paths, no Python/schema-file runtime dependency is added, production targets link only the existing `nexigen_core` archive plus their generated owner units, and existing error codes/diagnostics/redaction/defaults stay unchanged

### Requirement: The validation profile registry is a versioned platform contract

`quality/json-schema-profiles.tsv` SHALL be a versioned platform contract
`json-schema-profiles` (kind `json-schema-profiles`, source marker
`schema_profiles N`) synchronized with its registry row; semantic profile
changes SHALL require a higher version and new ADR-backed contract row, while
version decreases, removals and marker drift fail closed.

#### Scenario: Profile contract row and source marker stay synchronized

- **WHEN** `quality/platform-contracts.tsv` and `quality/json-schema-profiles.tsv` are inspected
- **THEN** a unique `json-schema-profiles` row exists with kind `json-schema-profiles`, source `quality/json-schema-profiles.tsv`, version matching `# schema_profiles N`, matching marker, accepted ADR describing the contract, and the contract gate reports 14 contracts with every marker valid

#### Scenario: Profile semantic change requires version bump and new ADR

- **WHEN** a baseline-aware fixture changes a profile row (`required`, `allow_empty` or `lowercase` semantics) or adds/removes a profile
- **THEN** the enforcement gate fails without a higher `# schema_profiles N` and the platform-contract gate fails without a new ADR-backed row version; with both updated in the same change the gates pass

#### Scenario: Version decrease, removal, marker drift or malformed header fails

- **WHEN** a fixture decreases the profile version, removes the contract row, changes the marker without updating the source, or passes a malformed/unknown profile version or token
- **THEN** the enforcement or contract gate exits non-zero naming the file, version, marker, row or token, and generation fails without rewriting any output

#### Scenario: Existing 26-profile behavior and normalizer semantics are unchanged

- **WHEN** all 26 profile rows for the 24 config schemas and the single lowercase normalizer are regenerated and exercised through compiled owner units
- **THEN** their effective required/allow-empty/lowercase mappings and generated validator/normalizer behavior are byte-identical to the pre-change profiles and no schema or catalog version changes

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
- **THEN** every owner declaration header references the single `nexigen::core::detail::json_schema` runtime, every compiled owner unit owns its tables/definitions, the report prints `production_runtime=nexigen/core/json_field.hpp`, `production_engine_copies=0`, `production_header_lines`, `production_unit_lines` and `production_lines`, header total is at most 800 lines and unit total at most 8 000 lines, and generator/gate tests cover missing include, header table/body leakage, forbidden engine tokens and over-threshold cases

#### Scenario: COM-free, tools-off and link-graph configurations stay valid

- **WHEN** the project configures/builds COM-free and tools-off (tests/probe disabled as applicable), and link-graph/ownership gates run
- **THEN** the shared core runtime is always built once in `nexigen_core`, enabled owner generated units compile in their existing targets, COM-free/tools-off conformance closes observe/probe/com validators through generated unit sources without adding tool targets, no generated header is installed or included cross-module, no new CMake target/link edge appears, and configure baselines match the updated owner targets

### Requirement: Traceability, ADR and final verification record the runtime consolidation

Capability `quality/json-schema-runtime` SHALL bind 20 scenarios at floor
100.0; ADR 0123 and ADR 0126 and documentation SHALL record the shared runtime,
paired generated outputs and profile contract; facts, specs, glossaries and
the final sequential full-matrix verification SHALL be updated.

#### Scenario: Traceability, floors and facts record the runtime consolidation

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py` and `check_architecture_docs.py --show-facts` run after archive
- **THEN** `quality/json-schema-runtime` is bound at floor 100.0 (20/20), all 243 capabilities meet floors, scenario map/floors are regenerated, and facts are modules 19, headers 553 (500 public + 53 detail), `source_cpp` 283, CLI 23, capabilities 244, requirements 1 911, scenarios 5 836, ADRs 125, archived changes 417 and 14 platform contracts

#### Scenario: ADR, rules and documentation record the shared runtime and profile contract

- **WHEN** ADR 0123, ADR 0126, `docs/agents/json-schema-production-validation.md`, `json-schema-enforcement.md`, `json-schema-conformance.md`, `json-schemas.md`, `platform-contracts.md`, rule 8.7, AGENTS, architecture docs, quality-gates, CHANGELOG, glossaries and generated facts are inspected
- **THEN** they record the single core runtime location/layout, declaration-only headers plus compiled generated units, two-tier generated ceilings, profile contract `json-schema-profiles` version/ADR workflow, rejected alternatives and migration, and `check_docs_links.py` passes

#### Scenario: Final sequential verification and full matrix pass

- **WHEN** strict OpenSpec validation, static quality gates, targeted schema/conformance/parser tests, CI tier, both coverage tiers and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` run sequentially in this final wave
- **THEN** all steps/cells pass with zero failures and only existing named skips, temporary-copy negative fixtures fail closed for engine reintroduction, profile version/marker drift, missing shared runtime and header table leakage, facts/archives/amendments are current and the worktree is clean
