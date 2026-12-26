# Proposal

## Why

`json-schema-production-validation` (ADR 0110) generated private owner-local C++
validators for the 11 config schemas, integrated them into strict parsers, and
added a 964-path / 1 399-row field-coverage manifest with 26 probes. One
important gap remained in the delivered enforcement model:

- best-effort settings loaders (`logging`, `metrics`, `tracing`, `chrono`,
  `supervision`) call `validate_<schema>(...)` but discard the returned bool
  (`static_cast<void>(...)`) because their legacy merge accepts partial
  override/profile documents that the full schema (with required fields)
  rejects — so validation is effectively a no-op there;
- production parser code accumulated schema-specific special cases to make
  full-document validation fit existing behavior: hand-coded lowercase
  normalization of dependency `state` in `suite_manifest.cpp` and
  `manifest_accessor.cpp`, and a special-case exception for empty
  `session_root` in `RecorderConfig::from_json` (daemon enforces `minLength`,
  manifest derives the default later);
- field coverage records only `emitter` / `parser` full probes, so partial
  override semantics have no mechanical coverage or gate against ignored
  validation results.

This change completes the schema-first enforcement model: declare validation
profiles (`partial`, context-specific `manifest`/`full` with declarative
normalizer/allow-empty paths) in a strict registry, generate profile
validators and normalizers from the same schemas, make every loader consume
validation results (mapping failures into existing diagnostics/error paths),
move parser special cases into generated helpers, add `parser-partial` field
coverage/probes and a static enforcement gate that rejects discarded validator
results or legacy ad-hoc normalization.

No public API/headers/modules/CLI/`source_cpp` change, no schema/contract
version change, and existing valid documents/diagnostics/error codes stay
unchanged.

Baseline on clean `HEAD 290d9d58` (after `json-schema-production-validation`):
19 modules, 633 headers (580 public + 53 detail), 274 `src/` `.cpp`, 23 CLI
tools, 228 capabilities, 1 833 requirements, 5 517 scenarios, 109 ADRs, 401
archived changes; `quality/scenario-map.tsv` 2 679 / 5 517 = 48.56 % (70
ratchet gates + 228 risk floors); 13 platform contracts; 15 JSON schemas at
`schemas_version 1` (41 valid / 68 invalid examples,
`migration_candidates=0`); generated test descriptors 849 nodes / 631 fields
/ 299 required; production validators 11 schemas / 8 owners; field coverage
964 paths / 1 399 rows / 26 probes; parity corpus 75 files / 76 manifest rows.

## What Changes

- **Add profile registry `quality/json-schema-profiles.tsv`.** Strict TSV
  (`# schema_profiles 1`) declaring named validation profiles per config
  schema with required-relaxation, declarative allow-empty paths and
  lowercase-normalization paths. Initial profiles:
  - a `partial` profile (`required=relaxed`, no overrides) for every one of
    the 11 config schemas (`observe-config`, `metrics-bridge-config`,
    `suite-manifest`, `logging-config`, `metrics-config`, `tracing-config`,
    `recorder-config`, `chrono-config`, `supervision-config`,
    `application-config`, `probe-config`);
  - a `full` profile for `suite-manifest` with declarative lowercase
    normalization of dependency `state` paths;
  - a `manifest` profile for `recorder-config` allowing empty `session_root`
    (manifest context), with `partial` for merge profiles and the existing
    `full` profile still enforcing `minLength` for the recorder daemon.
  `cmake/generate_json_schema_contracts.py` validates profiles against the
  catalog/schema properties (existing paths, string-property types for
  lowercase/allow-empty, known profile/token kinds) and fails without writing
  outputs on any invalid declaration. `quality/json-schema-profiles.tsv` is
  checked by the generator/drift and enforcement gates; schemas/contracts
  stay unchanged.
- **Extend generator with profile validators and normalizer helpers.** Each
  owner header emits profile-specific functions alongside existing
  `validate_<schema>` full validators:
  `validate_<schema>_partial(nlohmann::json&, ValidationFailure&) noexcept`
  (or const overload with required checks ignored recursively for objects
  while types/enums/bounds/patterns/arrays/additionalProperties stay
  identical), optional `validate_<schema>_manifest`, and generated
  `normalize_<schema>_<profile>(nlohmann::json&) noexcept` helpers for
  declared lowercase/allow-empty paths. Generator also emits
  `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  at `# production_descriptors 2` with rows per schema/profile including
  validator symbol, optional normalizer symbol, owner/header and descriptor
  counts/hash; description/versioning of the manifest is checked by
  `check_json_contract_generated.py`.
- **Consume validation results in every production loader.**
  - Strict/atomic parsers keep full validation and existing false/`Status`
    failure behavior while proving the return value is consumed.
  - Best-effort `merge_document`/`from_json` loaders (`logging`, `metrics`,
    `tracing`, `chrono`, `supervision`) call the generated `partial` validator
    on the document; on failure they record bounded structured diagnostics
    (`failure.path`, `failure.keyword`, source) through the existing
    `SettingsDiagnostics` stream (no duplicate for an identical legacy
    diagnostic) instead of discarding the result, while preserving legacy
    per-field diagnostics, partial acceptance, defaults/merge behavior and
    redaction.
  - No call site may cast-call a validator ignoring its return.
- **Move parser special-case normalization into generated helpers.**
  - `suite_manifest.cpp`/`manifest_accessor.cpp` call the generated
    `normalize_suite_manifest_full` helper before `validate_suite_manifest`
    instead of local lowercase loops; `manifest_has_required_schema_shape` is
    replaced or retained only where profile validation already guarantees the
    same behavior (tests pin identical acceptance).
  - `RecorderConfig::from_json` calls the generated `recorder-config manifest`
    profile validator instead of the hand-coded `empty_session_root`/
    `minLength` exception; recorder daemon keeps full validation.
  - Enforcement gate rejects reintroduced legacy helper names/special-case
    patterns.
- **Extend partial field coverage and conformance probes.** Add
  `parser-partial` direction rows for every property path of all 11 config
  schemas in `quality/json-schema-field-coverage.tsv` and a partial probe +
  fixture for each config schema in `tests/contracts/fixtures/field-coverage-probes.tsv`
  / `field-coverage/` (probe ids, paths and fixtures validated by the coverage
  gate); add partial/normalization parity fixtures to
  `tests/contracts/fixtures/parity/` and conformance/loader tests for
  structured diagnostics, duplicate suppression, partial acceptance and
  generated normalizers.
- **Add static enforcement gate `cmake/check_json_schema_enforcement.py`.**
  Build-free gate (`--root`, `--registry`, `--profiles`, `--probes`,
  `--report`; exit 0/1/2) validates profile registry/generator alignment and
  scans owner production parser sources: every config schema's owner parser
  references its generated profile/full validator; validator return values are
  used (no `static_cast<void>`, `(void)` cast, bare call or ignored result);
  declared normalizers are called where required; legacy hand-coded
  normalization/allow-empty patterns and missing structured diagnostics fields
  fail. Add fixture test
  `tests/quality/json_schema_enforcement_gate_test.py`, register
  `nexigen_json_schema_enforcement_gate` and `..._gate_selftest` in both
  Python branches of `tests/CMakeLists.txt`, and add
  `check_json_schema_enforcement` to `cmake/quality_gate_runner.py`.
- **Spec, traceability and docs.** Add capability
  `quality/json-schema-enforcement` with 5 requirements and 23 scenarios; add
  traceability row and risk row (`standard`, floor `100.0`, 23/23 bound);
  regenerate scenario map/floors; add ADR **0111**
  (`0111-json-schema-enforcement.md`, Accepted, 2026-12-26), new
  `docs/agents/json-schema-enforcement.md`, updates to
  `json-schema-production-validation.md`, `json-schema-conformance.md`,
  `json-schemas.md`, rule 8.7, AGENTS, `platform-contracts.md`,
  `quality-gates.md`, `architecture.md`, `observe.md`, `exec-manifest.md`,
  `CHANGELOG.md`, glossaries, generated facts/overviews, Russian `.doc` and
  append-only amendments.
- **No behavior/surface change:** schemas stay 15 (`schemas_version 1`,
  `metrics-bridge-config` v2), platform contracts 13, public headers 580/53
  (total 633), modules 19, CLI 23, `source_cpp` 274, and existing
  acceptance/diagnostics/defaults/error codes are preserved.

## Capabilities

### New Capabilities

- `quality/json-schema-enforcement`: declared validation profiles and
  generated profile validators/normalizers, consumed validation results in
  every production loader with structured diagnostics, removal of parser
  special-case bridges, partial field coverage/probes, static enforcement
  gate, traceability and docs (5 requirements, 23 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** cold config/manifest loads only; profile
  validators and generated normalizers are bounded non-throwing inline code
  over already-parsed `nlohmann::json`; no runtime Python/schema dependency,
  no hot-path impact, no steady-state allocation change. Gates are cold
  Python.
- **Code/tooling:** new `quality/json-schema-profiles.tsv`, generator
  extensions for profile validators/normalizers and production manifest v2,
  generated owner-header updates (same 9 private headers; no `source_cpp`
  change), loader integrations in logging/metrics/tracing/chrono/supervision/
  exec/recorder/observe/probe parser TUs replacing ignored results and
  hand-coded normalization, `cmake/check_json_schema_enforcement.py`,
  `tests/quality/json_schema_enforcement_gate_test.py`, updates to
  `quality/json-schema-field-coverage.tsv`,
  `tests/contracts/fixtures/field-coverage-probes.tsv` and field-coverage/
  parity fixtures, updates to `cmake/check_json_schema_field_coverage.py`,
  `cmake/check_json_contract_generated.py`, `cmake/quality_gate_runner.py`,
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  scenario map/floors.
- **Specs/docs/records:** new `quality/json-schema-enforcement` spec; ADR 0111
  + `docs/adr/README.md`; `docs/agents/json-schema-enforcement.md`; updates
  to `json-schema-production-validation.md`, `json-schema-conformance.md`,
  `json-schemas.md`, `platform-contracts.md`, `quality-gates.md`,
  `architecture.md`, `observe.md`, `exec-manifest.md`, `CHANGELOG.md`,
  glossaries, generated facts/overview, Russian `.doc` and append-only
  amendments.
- **Gates:** `openspec validate json-schema-enforcement --strict`;
  `openspec validate --specs --strict` (229/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`
  (production manifest v2 with profiles/normalizers);
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`
  (parser-partial coverage included);
  `python3 cmake/check_json_schema_enforcement.py --root . --report`;
  fixture tests; `scripts/run-quality-gates.sh`; existing config/conformance
  tests; sequential `scripts/validate.sh --tier ci --j 64`, both coverage
  tiers and canonical eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 274; CLI tools 23; capabilities **228 -> 229**;
  requirements **1 833 -> 1 838**; scenarios **5 517 -> 5 540**; ADRs
  **109 -> 110**; archived changes **401 -> 402**; contracts 13; schemas 15.
