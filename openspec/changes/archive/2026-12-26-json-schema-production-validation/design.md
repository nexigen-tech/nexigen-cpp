# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 8aaa0dd2` (after
`json-schema-conformance`): 19 modules, 633 headers (580 public + 53 detail),
274 `src/` `.cpp`, 23 CLI tools, 227 capabilities, 1 828 requirements, 5 493
scenarios, 108 ADRs, 400 archived changes; scenario map 2 655 / 5 493 =
48.33 % (70 ratchet gates + 227 risk floors); 13 platform contracts; 15 JSON
schemas at `schemas_version 1` (41 valid / 68 invalid examples,
`migration_candidates=0`); generated test descriptors cover 15 schemas, 849
nodes, 631 fields, 299 required; parity fixtures 75 files / 76 manifest rows.

Existing tooling:

- `cmake/json_schema_engine.py` (~1.1k lines): shared Python catalog/schema
  metadata validation, supported draft 2020-12 subset validator with
  deterministic `(path, keyword)` failures, example validation and
  compatibility diff helpers;
- `cmake/generate_json_schema_contracts.py` (~797 lines): deterministic
  generator emitting only test-support outputs
  `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
  (5 425 lines) and `tools/json-contracts/generated/json_schema_descriptors.tsv`;
- `cmake/check_json_schema_compatibility.py` (153 lines) and
  `cmake/check_json_contract_generated.py` (138 lines) gates;
- `tools/json-contracts/` build-tree-only STATIC
  `nexigen_json_contract_support` (validator header 144 lines + source 402
  lines), `tests/support/json_conformance.hpp` and
  `tests/support/descriptor_schema_check.hpp`;
- `tests/contracts/json_schema_conformance_test.cpp` (567 lines) and
  `tools/nexigen-observe/tests/json_schema_conformance_test.cpp` (309 lines)
  calling real emitters/parsers;
- `quality/json-schemas.tsv` 15 schemas: observe-http-api, observe-sse-events,
  observe-host-snapshot, observe-ui-preferences, observe-config,
  metrics-bridge-config (v2), suite-manifest, logging-config, metrics-config,
  tracing-config, recorder-config, chrono-config, supervision-config,
  application-config, probe-config (11 `config` kind schemas);
- production config parsers: observe `ObserveConfig::from_json_strict`
  (`tools/nexigen-observe/src/model/config.cpp`), `MetricsBridgeConfig`
  and `SuiteManifest`/`RecorderConfig` in `src/exec/...`, logging/metrics/
  tracing/chrono/supervision/application settings loaders in their modules,
  probe config in `tools/nexigen-probe/src/probe_config_json.cpp`;
- tool-support / layering rules: rule 3.7 allows build-tree-only `tools/`
  infrastructure; production modules may include only public headers of
  lower-rank modules (owner-private generated headers under `src/<module>/`
  stay inside the owning module and do not create module edges);
- public-surface gates count only installed headers under `include/nexigen/`;
  `source_cpp` fact counts production `src/` `.cpp` files.

## Goals / Non-Goals

**Goals:**

- Generate private owner-local C++ validators for all 11 config schemas and
  integrate them into production inbound JSON parsing without changing public
  headers, module ranks, targets, CLI tools, `source_cpp` or hot paths.
- Preserve exact existing acceptance/rejection/diagnostics/defaults and
  `additionalProperties: true` leniency for all config parsers.
- Make schema field coverage mechanical for all 15 schemas: every property
  path has emitter/parser probe coverage, config schemas both directions,
  enabled by a field-coverage manifest, probe registry and gate.
- Keep generated production validators parity-checked against the shared
  Python/C++ engine and test-support descriptors.

**Non-Goals:**

- No change to schema catalog rows, versions, field sets, `schemas_version`,
  platform contracts or payloads (schemas stay 15 v1; `metrics-bridge-config`
  stays v2; contracts stay 13).
- No generated production `to_json`/emitters or replacement of hand-written
  field projection/semantic validation; outbound is covered by conformance +
  field-coverage probes.
- No public `include/nexigen/` headers, installed targets, modules/ranks, CLI
  tools, `source_cpp` additions or production dependency on
  `tools/json-contracts/`, Python or schema files at runtime.
- No new JSON Schema keywords/versions, no network/CLI schema endpoints, no
  changes to parser diagnostic text or error-code behavior, no threshold or
  floor lowering.

## Decisions

### D1. Production generated outputs

Extend `cmake/generate_json_schema_contracts.py` to emit, after validating the
complete catalog+schema input through `cmake/json_schema_engine.py`:

1. Existing test-support outputs unchanged in path/semantics (drift-checked):
   - `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
   - `tools/json-contracts/generated/json_schema_descriptors.tsv`
2. New private production headers (only for schema rows with `kind=config`),
   grouped by `owner`:
   - `src/exec/generated/json_schema_validation.hpp` (`suite-manifest`,
     `metrics-bridge-config`, `recorder-config`, owner `exec`);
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
3. New production inventory manifest
   `tools/json-contracts/generated/json_schema_production_descriptors.tsv`:
   `# production_descriptors 1`; header
   `# owner<TAB>schema<TAB>version<TAB>header<TAB>symbol<TAB>nodes<TAB>fields<TAB>required<TAB>sha256`;
   deterministic ordering by owner/schema, SHA-256 over schema + normalized
   descriptor data.

Header contract (generated, `#pragma once`, no timestamps/paths):

- namespace per owner: `nexigen::<module>::generated_json_schema`,
  `nexigen::observe::generated_json_schema`,
  `nexigen::tools::probe::generated_json_schema`;
- small POD `struct ValidationFailure { const char* path; const char* keyword; };`
  in an owner-local namespace/unique generated type or a shared inline
  struct definition repeated per header (no cross-module include);
- `[[nodiscard]] inline bool validate_<symbol>(const nlohmann::json& value,
  ValidationFailure& failure) noexcept` per owned schema, using compact
  descriptor tables and deterministic traversal matching
  `cmake/json_schema_engine.py` (same `$ref`/type/const/enum/bounds/string/
  array/object/allOf/anyOf/oneOf order and display paths);
- header includes only `<nlohmann/json.hpp>` and standard headers; compiled
  into owning `.cpp` parser translation units included exactly once per
  owner (or generated functions `inline` so multiple owner TUs are safe);
  `source_cpp` stays 274 and no generated output lives under `include/`.

Generator on any schema/keyword/metadata error writes neither test-support nor
production outputs; `--check` compares all generated files and fails naming
owner/schema/stale file.

### D2. Production parser integration

Integrate generated validators in the owning `.cpp` translation units before
existing projection/validation; validation returns `false`/`Status` mapped to
the parser's existing failure mode (no new diagnostics unless tests allow
preserving text exactly; current tests pin behavior):

| Owner | Schemas | Integration point (discover exact TU in implementation) |
|---|---|---|
| `tools/nexigen-observe` | `observe-config` | `ObserveConfig` strict JSON parser (`src/model/config.cpp`) before `from_json_strict` projection; preserve token redaction and validation_error text |
| `exec` | `suite-manifest`, `metrics-bridge-config`, `recorder-config` | manifest and section `from_json`/`load_suite_manifest` entry points before field projection/semantic validation; keep lenient unknown-key acceptance |
| `logging` | `logging-config` | logging settings loader `from_json` before constructing `Settings`; skip/merge defaults exactly as before |
| `metrics` | `metrics-config` | metrics settings loader (`Settings`/sinks) before projection |
| `tracing` | `tracing-config` | tracing settings loader before projection |
| `chrono` | `chrono-config` | chrono settings loader before projection |
| `app` | `supervision-config`, `application-config` | app settings snapshot loaders before projection/default merge |
| `tools/nexigen-probe` | `probe-config` | probe JSON config parser (`src/probe_config_json.cpp`) before projection; preserve `schema_version` handling |

Rules:

- Validate the raw `nlohmann::json` document with the generated validator
  first; when it fails, return the parser's existing error/false path (a
  validation failure must not partially mutate outputs—staged parse semantics
  remain);
- After validation succeeds, existing projection/default/cross-field/semantic
  validation runs unchanged; generated validation never replaces semantic
  checks (socket paths, thread specs, resource limits, token pairing, etc.);
- Lenient schemas (`additionalProperties: true`) accept unknown keys exactly
  as before; strict schemas reject unknown keys where parsers already do;
- `to_json`/emitters stay hand-written; no runtime schema files/Python
  parsing and no dynamic allocation beyond what `nlohmann::json` document
  already owns;
- Build integration: owning `.cpp` adds
  `#include "generated/json_schema_validation.hpp"` (or relative path from
  source dir); CMake compiles existing owner targets unchanged; no new
  target/link dependency. Generated headers included only from source files
  of that owner; tests may include them privately for parity checks.

### D3. Python/C++/production parity

- Extend `tests/contracts/json_schema_conformance_test.cpp` (or a companion
  test TU in `tests/contracts/`) and
  `tools/nexigen-observe/tests/json_schema_conformance_test.cpp` to include
  owner generated production headers via test-only include dirs and run the
  75 parity fixtures through the production validators, asserting identical
  accept/reject and failing path/keyword as Python engine/test-support
  validator.
- Keep shared parity corpus `tests/contracts/fixtures/parity/` as oracle;
  generator and both validators share subset semantics documented in
  `docs/agents/json-schema-conformance.md`.
- Add parser-equivalence checks: for each integrated config parser, existing
  test suites plus conformance valid/invalid examples must produce identical
  acceptance decisions; keep golden diagnostics/error codes unchanged. Any
  divergence found is fixed in the generated validator/parser integration
  without schema changes (non-goal), or raised explicitly if it would require
  a schema version change.

### D4. Field-coverage manifest, probe registry and gate

- `quality/json-schema-field-coverage.tsv` (`# field_coverage 1`, strict TSV):

  ```tsv
  # field_coverage 1
  # schema	path	direction	probe
  observe-http-api	status	emitter	observe_http_health
  observe-config	logging.directory	emitter	observe_config_emit_full
  observe-config	logging.directory	parser	observe_config_parse
  ...
  ```

  Rules: `schema` exists in catalog; `path` is a canonical property path
  traversed from schema root through `properties`, `items` (`[]`),
  `prefixItems` (`[n]`), and union branch titles (`<branch-title>.` /
  `$defs` name) resolving to an existing schema property; `direction` is
  `emitter` or `parser`; `probe` matches `^[a-z][a-z0-9_]+$` and exists in
  `tests/contracts/fixtures/field-coverage-probes.tsv`. Every schema property
  path must appear at least once; every `config` schema property must have
  both `emitter` and `parser` rows; non-config schemas require `emitter`.
- `tests/contracts/fixtures/field-coverage-probes.tsv` (`# coverage_probes 1`,
  columns `# probe<TAB>schema<TAB>direction<TAB>test_target<TAB>fixture`):
  registry of probe ids, target CTest/binary and fixture/probe function name;
  conformance tests implement/provide each listed probe id (table in test
  source) and fail if a manifest probe is missing/extra.
- `cmake/check_json_schema_field_coverage.py` (`--root`, `--registry`,
  `--probes`, `--report`; exit 0/1/2) validates manifest schema/path/probe
  resolution, duplicate rows, mandatory direction coverage, stale/unknown
  paths/probes, probe registry consistency and report counts; shares schema
  traversal/path logic with `cmake/json_schema_engine.py`. Add fixture test
  `tests/quality/json_schema_field_coverage_gate_test.py` (temp fixture trees,
  never mutating repo) with `@scenario` annotations; register
  `nexigen_json_schema_field_coverage_gate` (real root) and
  `nexigen_json_schema_field_coverage_gate_selftest` in both Python branches
  of `tests/CMakeLists.txt`; add `check_json_schema_field_coverage` to
  `cmake/quality_gate_runner.py`.

Conformance probes consume the manifest/probe registry: emitter probes produce
full fixtures where every covered optional/required path is present and
validate via generated descriptors; parser probes exercise covered paths in
valid/invalid documents. A new schema property without manifest row/probe
fails the coverage gate; a stale row or missing probe implementation fails.

### D5. Gates, tests, traceability, ADR and docs

- Extend `cmake/check_json_contract_generated.py` (`--root`, `--report`) to
  cover test-support and production generated outputs via generator `--check`
  and production manifest validation; report per-owner validator counts; keep
  fixture test `tests/quality/json_contract_generated_gate_test.py` updated
  for production stale/hand-edit/owner/header errors.
- New capability `quality/json-schema-production-validation` (5 requirements,
  24 scenarios); traceability row listing existing/new test ids (generated
  drift gate/selftest, field-coverage gate/selftest, parity/conformance test
  targets, config/parser tests, observe/model/UI tests); risk row `standard`,
  floor `100.0`, measured 24/24; scenario map/floors updated at closeout.
- Rule 8.7 extended (or adjacent 8.8 wording) requiring generated private
  production validators for every `config` schema, field-coverage manifest and
  probes for every schema property; AGENTS pointer; new
  `docs/agents/json-schema-production-validation.md` (generated owner layout,
  parser integration rules, field-coverage manifest/probes, regeneration
  workflow, compatibility/equivalence rules, review checklist); update
  `docs/agents/json-schema-conformance.md`, `json-schemas.md`,
  `platform-contracts.md`, `quality-gates.md`, `architecture.md`,
  `observe.md`, `exec-manifest.md`, `CHANGELOG.md`, glossaries,
  generated facts/overviews, Russian `.doc` and append-only amendments.
- Add ADR **0110** (Accepted, 2026-12-26) recording production validator
  generation, parser integration, behavior-preservation/equivalence policy,
  field-coverage manifest/gate/probes, rejected alternatives (hand-written
  validators per parser, production dependency on
  `tools/json-contracts/` or a new public module, runtime schema loading,
  generated `to_json`/serializers now, static-only conformance without field
  coverage) and verification.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, capabilities 227 -> **228**,
  requirements 1 828 -> **1 833**, scenarios 5 493 -> **5 517**, ADRs 108 ->
  **109**, archived changes 400 -> **401**; contracts 13; schemas 15.
