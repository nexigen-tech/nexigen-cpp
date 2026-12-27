# Proposal

## Why

Production JSON-schema validation is duplicated across **10 owner-generated
headers** (`src/{app,chrono,com,exec,logging,metrics,recorder,tracing}/generated/json_schema_validation.hpp`
and `tools/{nexigen-observe,nexigen-probe}/src/generated/json_schema_validation.hpp`):

- the headers total **11 136 lines**; **596 lines per header** (**5 960 lines**
  overall) are an identical inline validation engine (descriptor structs,
  `ValidationFailure`, `PathBuffer`, flags/type bits, `validate_node`,
  `validate_descriptor` and normalizer traversal) copied into every owner;
- only **5 176 lines** are schema/profile descriptor tables and wrappers;
- every fix or semantic tightening of validation must be regenerated into all
  10 copies, risking drift between modules/tools, and each owner parser TU
  parses/compiles the same engine copy;
- `quality/json-schema-profiles.tsv` (`# schema_profiles 1`, 26 profile rows
  for 24 config schemas) drives loaders' acceptance/diagnostic behavior but is
  not registered as a platform contract: versions/ADR-backed changes and
  semantic profile changes are not mechanically enforced against a baseline.

This change **extracts the one shared validation engine into a single
non-generated private C++ runtime in `nexigen_core`**, reduces each generated
owner header to compact descriptor tables plus aliases/wrappers, and registers
the profile registry as a versioned `json-schema-profiles` platform contract
with baseline-aware version/ADR enforcement. It is a cold-path/internal
architecture cleanup: no public header, schema, example, validator profile
semantics, diagnostic, runtime format, public API or hot-path behavior changes.
The existing public header `nexigen/core/json_field.hpp` (already the accepted
shared cold-path JSON helper/carrier row) hosts the declarations, and
`src/core/json_field.cpp` provides the single compiled definition; no new
public header is added (net-zero surface rule, AGENTS/ADR 0122).

Baseline on clean `HEAD 54dc53a8` (`compress-public-surface`): 19 modules, 553
headers (500 public + 53 detail), 274 `source_cpp`, 23 CLI tools, 240
capabilities, 1 891 requirements, 5 756 scenarios, 121 ADRs, 413 archived
changes; scenario map 2 936 / 5 756 = 51.01 % (70 gates + 240 floors); 13
platform contracts; 28 JSON schemas (24 config), 62 valid / 114 invalid
examples, `migration_candidates=0`; 24 production validators, 26 profiles, 1
normalizer, 9 owners; JSON reach 1.4 % (7/500), direct carriers 6, JSON-free
219, closure >50 = 2, `header_ratio` 0.984251968503937 (500/508), public
headers 500, `public-surface.tsv` 6 rows; `core/json_field.hpp` is 543 lines.

## What Changes

- **One shared private C++ validator runtime.** Add
  `nexigen::core::detail::json_schema` declarations to the existing
  `include/nexigen/core/json_field.hpp` (constants/flags/type bits,
  `LiteralKind`, `LiteralDescriptor`, `PropertyDescriptor`, `NodeDescriptor`,
  `SchemaDescriptor`, `ValidationFailure` with `char path[256]`/`char
  keyword[64]`, `validate_descriptor`, `normalize_lowercase_path`) and move
  the engine definitions verbatim into a new compiled unit
  `src/core/json_field.cpp`, linked once through existing `nexigen_core`.
  `source_cpp` 274→275; `header_ratio` 500/508→**500/509 = 0.9823182711198428**
  (budget lowered in the same change with ADR 0123); public headers stay
  500/553/53 and `public-surface.tsv` stays six rows (row reason updated for
  the shared runtime); JSON reach/direct carriers/JSON-free/closure values stay
  unchanged; `core/json_field.hpp` stays under the 1000-line header ceiling.
- **Compact owner-generated headers.** `generate_json_schema_contracts.py`
  removes the 596-line inline engine from `render_production_header`: each of
  the 10 owner headers includes `<nexigen/core/json_field.hpp>`, aliases
  `ValidationFailure`/descriptor types to the shared runtime, keeps only its
  `constexpr` descriptor tables and thin `validate_*`/`validate_*_*profile`/
  `normalize_*` wrappers calling the shared runtime, and keeps its owner
  namespace/symbols. All 10 headers and the production manifest
  (`# production_descriptors 2`, refreshed SHA-256) are regenerated
  deterministically; combined generated line count drops from **11 136 to
  ≤ 6 000** (expected ~5 500). A guard in the generator/`check_json_contract_generated`
  requires the shared include, forbids inline engine tokens
  (`validate_node`/`PathBuffer`/`struct SchemaDescriptor`/`struct ValidationFailure`/
  `kMaxRefDepth`/inline `validate_descriptor`) and reports `engine_copies=0`
  plus generated line count.
- **Versioned validation profile platform contract.** Add platform-contract
  row `json-schema-profiles` (`owner=tools/nexigen-observe`, kind
  `json-schema-profiles`, version 1, source `quality/json-schema-profiles.tsv`,
  marker `schema_profiles 1`, ADR 0123); contracts 13→14. Add the kind to
  `check_contract_compatibility.py`/docs; make `json_schema_engine.parse_profiles`
  accept any positive `# schema_profiles N`; extend
  `check_json_schema_enforcement.py` with profile/contract sync (version,
  source, marker, accepted ADR) and baseline-aware semantic compatibility
  (`--baseline`/`--git-ref`, default HEAD): any row change (`required`,
  `allow_empty`, `lowercase`, add/remove) requires a higher profile version and
  an ADR-backed platform-contract row update; version decrease/removal/marker
  drift fails closed. `quality/json-schema-profiles.tsv` stays at version 1
  with its 26 rows semantically unchanged.
- **Preserve behavior and external contracts.** No change to the 28 schemas
  (24 config), 62/114 examples, `migration_candidates=0`, 24 validators, 26
  profiles, 1 normalizer, descriptor nodes 1 073/fields 803/required 299,
  `ValidationFailure` layout, first-failure `path`/`keyword`, diagnostics,
  defaults/redaction, runtime formats or hot paths. Python/C++ parity,
  conformance probes, field coverage (1 141 paths/2 365 rows/76 probes) and
  production parser suites stay green.
- **Guardrail/tests/docs/traceability.** Update generator gate and fixture
  tests (`json_contract_generated_gate_test`, `json_schema_enforcement_gate_test`,
  `json_schema_engine_test`, platform-contract gate tests), configure-baseline
  fixtures for the new `nexigen_core` source, and tests asserting
  `source_cpp`/generated-header internals. Add/annotate 20 scenarios for new
  capability `quality/json-schema-runtime` (floor 100.0), ADR 0123
  (`0123-shared-json-schema-runtime.md`), MODIFIED deltas for production
  validation/enforcement/conformance specs, rule 8.7/AGENTS, all JSON-schema
  and platform-contract docs, quality-gates/architecture docs, CHANGELOG,
  glossaries, facts and archived amendments. Final wave runs the sequential CI
  tier, both coverage tiers and the canonical full eight-cell
  `scripts/run-test-matrix.sh -j 64`.

## Capabilities

### New Capabilities

- `quality/json-schema-runtime`: single shared private core runtime, compact
  generated tables/wrappers and volume ceiling, preserved layout/behavior/
  cold-path guarantees, versioned profile contract and baseline compatibility,
  generator/gate guards, and final traceability/verification (5 requirements,
  20 scenarios).

### Modified Capabilities

- `quality/json-schema-production-validation`: generated owner headers become
  tables/wrappers over the shared core runtime; counts update to 500/553
  public headers, `source_cpp` 275, 24 config schemas, 14 platform contracts
  and ADR 0123.
- `quality/json-schema-enforcement`: profile registry becomes versioned
  `json-schema-profiles` platform contract with baseline-aware version/ADR
  checks; generated profile validators/normalizers delegate to the shared
  runtime; counts update to 24 config schemas/14 contracts/`source_cpp` 275.
- `quality/json-schema-conformance`: C++ parity/conformance runs through the
  single shared compiled runtime and compact generated wrappers; docs/ADR 0123
  updated.

## Impact

- **Performance/latency/memory:** validation remains cold-path only; each
  owner parser TU stops parsing ~596 duplicated lines; one compiled engine
  replaces 10 inline copies in the source/binary generation model; no
  hot-path, allocation, latency or schema-runtime object change. Cold
  validation calls go through `nexigen_core` (already linked by every owner).
- **Public API (non-breaking):** no new public header (500 public/553 total/
  53 detail stay); existing `include/nexigen/core/json_field.hpp` gains
  `nexigen::core::detail::json_schema` declarations (its accepted
  `public-surface.tsv` row reason updated, still 6 rows/500 headers);
  `source_cpp` 274→275; `header_ratio` 0.984→0.982 (500/509); no public
  signature/layout/format change.
- **Platform contracts:** 13→14 rows with new `json-schema-profiles` contract
  (kind/source/marker/ADR 0123); existing 13 rows unchanged; 28 JSON schemas
  unchanged.
- **Code/tooling:** `include/nexigen/core/json_field.hpp`,
  `src/core/json_field.cpp` (new), generator `render_production_header`,
  all 10 generated owner headers and production manifest (regenerated),
  `cmake/check_json_schema_enforcement.py`, `cmake/json_schema_engine.py`,
  `cmake/check_contract_compatibility.py`, `cmake/public-surface.tsv` reason,
  `quality/build-budget.tsv` ratio row, configure-baseline fixtures, quality
  tests/conformance tests/docs. No new public header/module/target/CLI.
- **Specs/docs/records:** new capability spec, 3 MODIFIED spec deltas, ADR
  0123, `docs/agents/{json-schema-production-validation,json-schema-enforcement,json-schema-conformance,json-schemas,platform-contracts,architecture-rules}.md`,
  AGENTS, `openspec/config.yaml` (if layout/WORKFLOW text needs sync),
  quality-gates/architecture/README/project overview/brief/Russian doc/
  CHANGELOG/glossaries/facts and archived amendments.
- **Gates:** strict OpenSpec validations; `check_json_contract_generated
  --report` (`engine_copies=0`, ≤6 000 generated lines, 24/26/1/9 counts);
  `check_json_schema_enforcement --report` (14 contracts/profile sync/baseline);
  `check_json_schema_compatibility` (28/24, 62/114, migration 0);
  `check_json_schema_field_coverage` (1 141/2 365/76);
  `check_contract_compatibility` (14); `check_build_budget` (500/0.9823/1.4 %/
  6/2); `check_public_surface` (500/6); `check_header_size` (0); `check_layering`,
  install/packaging, configure baseline, targeted schema/conformance/parser
  suites, quality gates, CI tier, both coverage tiers and full eight-cell
  sequential `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers 553 (500 public + 53
  detail); `source_cpp` **274 → 275**; CLI 23; capabilities **240 → 241**;
  requirements **1 891 → 1 896**; scenarios **5 756 → 5 776**; ADRs
  **121 → 122**; archived changes **413 → 414**; platform contracts 14;
  schemas 28.
