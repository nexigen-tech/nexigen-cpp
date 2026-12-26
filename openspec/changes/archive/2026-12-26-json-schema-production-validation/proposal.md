# Proposal

## Why

`json-schema-conformance` (ADR 0109) turned registered schemas into executable
test contracts: `quality/json-schemas.tsv` (15 schemas), deterministic
generated C++ descriptors (`tools/json-contracts/`), one shared Python/C++
subset validator with 75 parity fixtures, and two conformance test executables
that call real emitters/parsers. However the schemas are still **test-only**:

- generated descriptors and the C++ validator are linked only by test
  executables (`nexigen_json_schema_conformance_tests`,
  `nexigen_observe_json_schema_conformance_tests`); production C++ parsers
  remain hand-written and never validate against the schema (`ObserveConfig`,
  `MetricsBridgeConfig`, `ProbeConfig`, suite manifest, logging/metrics/
  tracing/chrono/supervision/application settings, recorder config);
- outbound drift is only caught where a conformance adapter happens to emit
  or parse a field; there is no mechanical check that every schema property is
  exercised by a probe, so a new schema field can be added without any emitter
  or parser probe (and a new C++ field can remain invisible if an adapter does
  not inspect it);
- `tools/json-contracts/` is build-tree-only test support, so production
  modules cannot (and must not) include it under layering rules.

This change brings the schema contract into production: the generator also
emits private owner-local validation headers for the 11 registered config
schemas, each production parser validates raw JSON through its owner's
generated validator before projection, and a field-coverage manifest + gate
prove every schema property has an emitter and/or parser probe. Production
modules get no public headers, no new module/rank, no `source_cpp` or CLI
change and no runtime dependency on Python/schema files; `-fno-exceptions` and
`JSON_NOEXCEPTION=1` remain mandatory. Existing accepted/rejected JSON
documents and diagnostics stay unchanged.

Baseline on clean `HEAD 8aaa0dd2` (after `json-schema-conformance`): 19
modules, 633 headers (580 public + 53 detail), 274 `src/` `.cpp`, 23 CLI
tools, 227 capabilities, 1 828 requirements, 5 493 scenarios, 108 ADRs, 400
archived changes; `quality/scenario-map.tsv` 2 655 / 5 493 = 48.33 % (70
ratchet gates + 227 risk floors); 13 platform contracts; 15 JSON schemas at
`schemas_version 1` (41 valid / 68 invalid examples,
`migration_candidates=0`); generated descriptors cover 15 schemas, 849 nodes,
631 fields, 299 required; 75 parity fixture files / 76 manifest rows.

## What Changes

- **Extend the generator `cmake/generate_json_schema_contracts.py` with
  private production validation output.** In addition to test-support
  descriptors/manifest, emit one deterministic header-only validator per owner
  that owns registered `config` schemas:
  - `src/exec/generated/json_schema_validation.hpp` (`suite-manifest`,
    `metrics-bridge-config`, `recorder-config`);
  - `src/logging/generated/json_schema_validation.hpp` (`logging-config`);
  - `src/metrics/generated/json_schema_validation.hpp` (`metrics-config`);
  - `src/tracing/generated/json_schema_validation.hpp` (`tracing-config`);
  - `src/chrono/generated/json_schema_validation.hpp` (`chrono-config`);
  - `src/app/generated/json_schema_validation.hpp` (`supervision-config`,
    `application-config`);
  - `tools/nexigen-observe/src/generated/json_schema_validation.hpp`
    (`observe-config`);
  - `tools/nexigen-probe/src/generated/json_schema_validation.hpp`
    (`probe-config`).
  Each header contains compact descriptor tables and bounded non-throwing
  `validate_<schema>(const nlohmann::json&, ValidationFailure&) noexcept`
  functions generated from the schema subset; private headers are included
  only by owning module/tool `.cpp` parser translation units (never public/
  installed headers). Add generated manifest
  `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  (`# production_descriptors 1`, columns owner/schema/version/header/symbol/
  nodes/fields/required/sha256); `--check` and
  `cmake/check_json_contract_generated.py` verify both test-support and
  production generated outputs stay fresh.
- **Integrate generated validators into production inbound JSON parsing.**
  Update the owning parser translation units for the 11 config schemas so
  raw JSON is validated against the generated owner validator before existing
  projection and semantic/cross-field checks: `ObserveConfig`,
  `MetricsBridgeConfig`, `ProbeConfig`, `SuiteManifest`, `RecorderConfig`,
  and logging/metrics/tracing/chrono/supervision/application settings
  loaders. Preserve `additionalProperties: true` leniency where the schema
  allows it, current defaults, diagnostics, `core::Result`/`bool` failure
  semantics, redaction and strictness; existing config/parser test suites and
  conformance examples must stay green unchanged.
- **Add field-coverage contract and gate.** Add
  `quality/json-schema-field-coverage.tsv` (`# field_coverage 1`, strict
  columns `# schema<TAB>path<TAB>direction<TAB>probe`): every property path of
  all 15 schemas is mapped to at least one emitter/parser probe id; every
  `config` schema property requires both `emitter` and `parser` coverage,
  non-config output schemas require `emitter` coverage. Add
  `cmake/check_json_schema_field_coverage.py` validating manifest schema/path
  resolution against schema files, mandatory directions, probe ids against the
  probe registry in `tests/contracts/fixtures/field-coverage-probes.tsv` and
  stale/unknown rows; conformance tests consume the manifest/probe registry
  and fail if a covered path is missing from emitted/parsed fixtures or a
  probe implementation is absent. Add fixture test
  `tests/quality/json_schema_field_coverage_gate_test.py` and register
  `nexigen_json_schema_field_coverage_gate` /
  `nexigen_json_schema_field_coverage_gate_selftest` in both Python branches
  of `tests/CMakeLists.txt` plus `cmake/quality_gate_runner.py`.
- **Keep production validators parity-checked.** Extend the conformance
  targets to exercise generated production validators on the shared parity
  fixture corpus (using private include dirs only in tests) and assert
  identical accept/reject/path/keyword with the Python engine and test-support
  C++ validator; add parser-equivalence checks proving existing valid/invalid
  documents behave the same before/after integration wherever practical.
- **Spec, traceability and docs.** Add capability
  `quality/json-schema-production-validation` with 5 requirements and 24
  scenarios; add `quality/traceability.tsv` row with existing/new test ids
  and `quality/traceability-risk.tsv` row (`standard`, floor `100.0`, 24/24
  bound); regenerated scenario map/floors, ADR **0110** (Accepted,
  2026-12-26), `docs/agents/json-schema-production-validation.md`, updates to
  `json-schema-conformance.md`, `json-schemas.md`, rule 8.7, AGENTS,
  `platform-contracts.md`, `quality-gates.md`, `architecture.md`,
  `observe.md`, `exec-manifest.md`, `CHANGELOG.md`, glossaries, generated
  facts/overviews, Russian `.doc` and append-only amendments.
- **No public or runtime contract change:** no schema field/version changes
  (schemas stay 15, `schemas_version 1`, platform contracts 13), no new public
  header/target/CLI/module, no change to public JSON payloads/acceptance/
  diagnostics/defaults, no threshold/floor lowering. Production generated
  outputs are private headers only, so `source_cpp` stays 274 and public
  headers stay 580; `to_json`/emitters stay hand-written and outbound coverage
  is enforced by field coverage + conformance.

## Capabilities

### New Capabilities

- `quality/json-schema-production-validation`: private generated production
  validators for the 11 config schemas, inbound parser integration preserving
  behavior, field-coverage manifest/gate/probes across all 15 schemas, parity
  and equivalence tests, traceability and docs (5 requirements, 24
  scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** cold config/manifest load only; generated
  validators are bounded non-throwing checks over already-parsed
  `nlohmann::json`, no schema file/Python/runtime dependency; observed
  real-time hot paths and runtime binaries' steady state unaffected (0 ns on
  hot paths, 0 bytes steady-state). Tests/gates are cold Python/C++ tooling.
- **Code/tooling:** `cmake/generate_json_schema_contracts.py` extended,
  `cmake/json_schema_engine.py` shared semantics unchanged,
  `cmake/check_json_contract_generated.py` extended for production outputs,
  new `cmake/check_json_schema_field_coverage.py`, generated private headers
  in 8 owner locations, production parser integration in existing `.cpp`
  TUs, `quality/json-schema-field-coverage.tsv`,
  `tests/contracts/fixtures/field-coverage-probes.tsv`, conformance targets
  extended, new field-coverage gate fixture test and CTests,
  `cmake/quality_gate_runner.py` (+gate), `quality/traceability.tsv`,
  `quality/traceability-risk.tsv`, regenerated scenario map/floors.
  No new public header/module/target/CLI and no `source_cpp` change.
- **Specs/docs/records:** new `quality/json-schema-production-validation`
  spec; ADR 0110 + `docs/adr/README.md`; rule 8.7 + AGENTS pointer;
  `docs/agents/json-schema-production-validation.md`; updates to
  `json-schema-conformance.md`, `json-schemas.md`, `platform-contracts.md`,
  `quality-gates.md`, `architecture.md`, `observe.md`, `exec-manifest.md`,
  `CHANGELOG.md`, GLOSSARY docs, generated facts/overview, Russian `.doc`
  and append-only amendments.
- **Gates:** `openspec validate json-schema-production-validation --strict`;
  `openspec validate --specs --strict` (228/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`);
  `python3 cmake/check_json_contract_generated.py --root . --report`
  (test + production generated outputs fresh);
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`
  (all schema properties covered, probe registry valid);
  `python3 tests/quality/json_schema_field_coverage_gate_test.py`;
  `scripts/run-quality-gates.sh`; existing conformance/config tests;
  sequential `scripts/validate.sh --tier ci --j 64`, both coverage tiers and
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 274; CLI tools 23; capabilities **227 -> 228**;
  requirements **1 828 -> 1 833**; scenarios **5 493 -> 5 517**; ADRs
  **108 -> 109**; archived changes **400 -> 401**; contracts 13; schemas 15.
