# ADR 0123: Shared private JSON-schema validation runtime

- **Status:** Accepted
- **Date:** 2026-12-27
- **Change:** `consolidate-json-schema-runtime`
- **Specs:** `quality/json-schema-runtime`, `quality/json-schema-production-validation`, `quality/json-schema-enforcement`, `quality/json-schema-conformance`
- **Decision:** Extract the duplicated inline JSON-schema validation engine from
  all ten owner-generated production headers into one hand-written private
  runtime declared in the existing `include/nexigen/core/json_field.hpp`
  (`nexigen::core::detail::json_schema`) and defined once in
  `src/core/json_field.cpp`; reduce generated headers to compact descriptor
  tables, aliases and thin wrappers; register `quality/json-schema-profiles.tsv`
  as the versioned `json-schema-profiles` platform contract with
  baseline-aware semantic compatibility enforcement. No public header, public
  signature, schema, example, profile-row semantics, diagnostic or hot path
  changes.

## Context

Production JSON-schema validation was duplicated across ten owner-generated
headers (`src/{app,chrono,com,exec,logging,metrics,recorder,tracing}/generated/json_schema_validation.hpp`
and `tools/{nexigen-observe,nexigen-probe}/src/generated/json_schema_validation.hpp`):
11 136 lines total, of which 5 960 lines were the identical 596-line inline
validation engine copied into every owner. Every semantic fix had to be
regenerated into ten copies, risking drift, and each owner parser TU parsed the
same engine. The profile registry `quality/json-schema-profiles.tsv`
(`# schema_profiles 1`, 26 rows for 24 config schemas) drove loader
acceptance and diagnostics but was not registered as a versioned platform
contract with baseline-aware change checks.

## Decision

### Shared runtime location, layout and ABI

- `include/nexigen/core/json_field.hpp` is the single existing core header
  that already carries shared cold-path JSON field helpers and is listed as an
  accepted `public-surface.tsv` row; it hosts `nexigen::core::detail::json_schema`
  declarations: constants (`kNoIndex`, 11 `kFlagHas*`, 7 `kType*`,
  `kMaxRefDepth = 512U`), `LiteralKind`, `LiteralDescriptor`,
  `PropertyDescriptor`, `NodeDescriptor`, `SchemaDescriptor`,
  `ValidationFailure { char path[256]{}; char keyword[64]{}; }`,
  `validate_descriptor(..., bool relax_required) noexcept` and
  `normalize_lowercase_path(...) noexcept`.
- `src/core/json_field.cpp` contains the engine definitions moved verbatim
  (`PathBuffer`, `fail`, node/string helpers, type and literal checks, number,
  string, array, property, additional-property, object and branch checks,
  lowercase normalization) with the same `noexcept`, includes, bounded
  buffers and first-failure order. It compiles once into `nexigen_core`; every
  owner target already links `nexigen_core`, so no new target, module edge or
  link dependency is added.
- `ValidationFailure` keeps its exact layout and field offsets; the owner
  generated alias is the same type. Public headers stay 500 (553 total, 53
  detail), `source_cpp` goes from 274 to 275, `header_ratio` denominator goes
  from 508 to 509 and the value drops from 0.984251968503937 to
  **0.9823182711198428** (500/509); the build-budget row cites this ADR.

### Generated owner headers: tables, aliases and wrappers only

`cmake/generate_json_schema_contracts.py::render_production_header` no longer
emits the engine. Each of the ten owner headers includes
`<nexigen/core/json_field.hpp>`, aliases `ValidationFailure` and the
descriptor types/constants to `::nexigen::core::detail::json_schema`, keeps
its `constexpr` schema/profile descriptor tables and emits thin
`validate_<schema>`/`validate_<schema>_<profile>` wrappers calling the shared
`validate_descriptor` plus `normalize_<schema>_<profile>` wrappers calling
`normalize_lowercase_path`. Markers/table ordering and manifest format
`# production_descriptors 2` stay unchanged.

Measured generated owner header lines after regeneration: app 216, chrono 544,
com 136, exec 1 306, logging 1 111, metrics 489, recorder 423, tracing 497,
nexigen-observe 334, nexigen-probe 390 = **5 446 lines total** (down from
11 136; ceiling 6 000, engine copies 0). The generator/gate guard requires
the shared include and alias, rejects inline engine tokens
(`validate_node(`, `PathBuffer`, `struct ValidationFailure {`,
`struct SchemaDescriptor {`, `struct NodeDescriptor {`,
`inline bool validate_descriptor(`, `kMaxRefDepth`) and enforces the line
ceiling.

### Versioned profile contract and baseline ratchet

`quality/platform-contracts.tsv` gains the
`json-schema-profiles` row (`owner=tools/nexigen-observe`,
`kind=json-schema-profiles`, `version=1`,
`source=quality/json-schema-profiles.tsv`, `marker=schema_profiles 1`, this
ADR), taking the registry from 13 to 14 contracts. `parse_profiles` accepts
any positive `# schema_profiles N`; `check_json_schema_enforcement.py`
synchronizes the profile version, source, marker and accepted ADR with the
unique contract row and compares the canonical semantic row map
`(schema, profile) -> (required, allow_empty, lowercase)` against a baseline
(`--baseline PATH` or `git show <git-ref>:quality/json-schema-profiles.tsv`,
default `HEAD`; absent git baseline skips). Any added/removed/changed
semantic row requires a higher profile version plus a new ADR-backed contract
row; version decrease, removal, marker drift and malformed input fail closed.
`quality/json-schema-profiles.tsv` remains version 1 with its 26 rows
unchanged.

## Rejected alternatives

- **Keep ten inline engine copies** — preserves duplication/drift risk and
  keeps 5 960 duplicated lines in the generated surface.
- **Add a new public schema header** — violates the net-zero-or-smaller
  public surface rule (public headers stay 500).
- **Make the runtime header-only inline** — still recompiles the engine copy
  in every owner parser TU and gives no single compiled definition.
- **Per-module compiled copies** — still duplicates semantics and adds
  cross-owner maintenance burden.
- **Change schema or profile semantics while consolidating** — out of scope;
  all 28 schemas, 62/114 examples and 26 profile rows stay byte-equivalent.
- **Bypass the platform-contract registry for the profile file** — leaves
  profile semantics without version/ADR/baseline enforcement.

## Migration and regeneration

1. Add the shared declarations to `include/nexigen/core/json_field.hpp` and
   move engine definitions into `src/core/json_field.cpp`.
2. Update `render_production_header` to emit aliases/tables/wrappers against
   the shared runtime and regenerate all ten headers with
   `python3 cmake/generate_json_schema_contracts.py --root . --write`.
3. Add the `json-schema-profiles` platform-contract row and kind support;
   extend `parse_profiles` and the enforcement gate with contract sync and
   baseline comparison.
4. Update configure-baseline fixtures (`nexigen_core` sources), build-budget
   ratio row, `public-surface.tsv` reason, quality tests, traceability rows
   and docs/facts.

## Verification

`check_json_contract_generated --report` reports 24 production
validators/26 profiles/1 normalizer/9 owners with shared runtime
`production_runtime=nexigen/core/json_field.hpp; production_engine_copies=0;
production_lines=5446`; `check_json_schema_enforcement --report` reports 14
contracts/profile sync; `check_contract_compatibility`, schema compatibility
(28 schemas/24 config, 62 valid/114 invalid, migration 0), field coverage
(1 141 paths/2 365 rows/76 probes), build-budget (500/0.9823182711198428),
public-surface (500/6) and header-size gates pass; targeted conformance,
parity, parser suites, CI tier, both coverage tiers and the canonical
eight-cell `scripts/run-test-matrix.sh -j 64` pass sequentially.
