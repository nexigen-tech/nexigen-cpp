# ADR 0110: JSON schema production validation — private generated validators, parser integration and field coverage

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `json-schema-production-validation`
- **Specs:** `quality/json-schema-production-validation`
- **Decision:** Bring the registered JSON schemas into production inbound
  parsing without adding a public surface or runtime schema dependency:
  extend `cmake/generate_json_schema_contracts.py` to emit deterministic,
  build-tree-only private C++ validator headers per owner module/tool for the
  11 `config` schemas plus the production descriptor inventory manifest
  `tools/json-contracts/generated/json_schema_production_descriptors.tsv`;
  include each generated header only from its owner `.cpp` parser translation
  units (observe, probe, exec suite manifest/metrics bridge/recorder, logging,
  metrics, tracing, chrono, supervision/application settings, recorder
  daemon); validate raw JSON before existing projection and semantic checks
  while preserving current acceptance, best-effort diagnostics, defaults,
  redaction and `additionalProperties: true` leniency; add the strict
  field-coverage manifest `quality/json-schema-field-coverage.tsv`, probe
  registry `tests/contracts/fixtures/field-coverage-probes.tsv`, fixture
  documents and gate `cmake/check_json_schema_field_coverage.py` covering all
  15 schemas (config emitter+parser, outbound emitter); and parity-check the
  generated production validators over the shared 75-fixture corpus. This
  record names `quality/json-schema-production-validation`,
  `json-schema-production-validation` and `json-schema-contracts`.
- **Gates:** `openspec validate json-schema-production-validation --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
  `python3 tests/quality/json_contract_generated_gate_test.py`,
  `python3 tests/quality/json_schema_field_coverage_gate_test.py`,
  `python3 tests/quality/json_schema_engine_test.py`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the sequential eight-cell test matrix.
- **Follows:** ADR 0099, ADR 0104, ADR 0107, ADR 0109

## Context

`json-schema-conformance` (ADR 0109) made the registered schemas executable
test contracts through generated test-support descriptors, one shared
Python/C++ subset validator and real-emitter/parser conformance targets. The
schemas remained test-only: production parsers were still hand-written and
did not invoke generated validation, and no mechanical check proved every
schema property had an emitter or parser probe. `tools/json-contracts/` is
build-tree-only test support that production modules must never include.

Baseline on clean `HEAD 8aaa0dd2`: 19 modules, 633 headers (580 public + 53
detail), 274 `src/` `.cpp`, 23 CLI tools, 227 capabilities, 1 828
requirements, 5 493 scenarios, 108 ADRs, 400 archived changes; 13 platform
contracts; 15 schemas at `schemas_version 1` (41 valid / 68 invalid examples,
`migration_candidates=0`); generated test descriptors cover 15 schemas, 849
nodes, 631 fields, 299 required; 75 parity fixture files / 76 manifest rows.

## Decision

### D1. Private generated production validators

`cmake/generate_json_schema_contracts.py` keeps its existing deterministic
test-support outputs and additionally emits one header-only bounded
non-throwing validator per production owner, in the owner's private
`generated/` directory:

```
src/exec/generated/json_schema_validation.hpp        # suite-manifest, metrics-bridge-config, recorder-config
src/logging/generated/json_schema_validation.hpp     # logging-config
src/metrics/generated/json_schema_validation.hpp     # metrics-config
src/tracing/generated/json_schema_validation.hpp     # tracing-config
src/recorder/generated/json_schema_validation.hpp    # recorder-config mirror for recd.json
src/chrono/generated/json_schema_validation.hpp      # chrono-config
src/app/generated/json_schema_validation.hpp         # supervision-config, application-config
tools/nexigen-observe/src/generated/json_schema_validation.hpp  # observe-config
tools/nexigen-probe/src/generated/json_schema_validation.hpp    # probe-config
```

Each header defines `ValidationFailure` (fixed path/keyword buffers) and
`validate_<schema>(const nlohmann::json&, ValidationFailure&) noexcept`
over compact descriptor tables with the same deterministic first-failure
traversal as `cmake/json_schema_engine.py` and the test-support validator.
Headers include only `<nlohmann/json.hpp>` and standard library headers, are
never installed or placed under `include/nexigen/`, and are included only by
owning `.cpp` parser translation units. The production manifest starts with
`# production_descriptors 1` and carries owner/schema/version/header/symbol/
nodes/fields/required/sha256 rows sorted by owner/schema. Any invalid
schema/keyword/metadata/ref input fails generation before any output is
written; `--check` and `check_json_contract_generated.py` compare all
test-support and production outputs and report per-owner validator counts.

### D2. Production parser integration and behavior preservation

The generated validator is called on the raw parsed document before existing
projection/semantic checks in the owning parser translation units:

- `ObserveConfig::from_json_strict` and probe JSON configuration validate
  strictly before staged projection (preserving token redaction and existing
  diagnostics);
- `SuiteManifest` file loading and `MetricsBridgeConfig`/`RecorderConfig`
  section parsing validate schema types/required/bounds while preserving
  `additionalProperties: true` unknown-key acceptance and existing semantic
  validation;
- logging, metrics, tracing, chrono, supervision and application settings
  loaders evaluate the owner validator before constructing settings values;
  best-effort diagnostics, partial nested profiles, defaults and environment
  precedence stay byte-identical;
- `recd.json` (`RecorderDaemonConfig`) validates through `recorder`'s
  generated header before existing field projection and `validate()`.

No validator replaces semantic/cross-field checks; no public header, target,
CLI tool, module/rank or `source_cpp` count changes; production targets link
no Python or schema runtime dependency; real-time hot paths stay untouched
(validators run only on cold config/manifest loads). Validators are bounded
fixed-buffer non-throwing code compiled under `-fno-exceptions` and
`JSON_NOEXCEPTION=1`.

### D3. Field-coverage manifest, probes and gate

`quality/json-schema-field-coverage.tsv` (`# field_coverage 1`, strict
`schema<TAB>path<TAB>direction<TAB>probe`) enumerates every property path of
all 15 schemas through properties, `items` (`[]`), `prefixItems` (`[n]`),
local `$ref` and union branches (titled branch prefixes). Every `config`
schema property requires both `emitter` and `parser` coverage; outbound
schemas require `emitter` coverage. `tests/contracts/fixtures/field-coverage-probes.tsv`
(`# coverage_probes 1`, probe/schema/direction/test_target/fixture) is the
probe registry; full fixture documents live under
`tests/contracts/fixtures/field-coverage/`. Conformance tests read both
registries, validate fixtures through generated descriptors, execute parser
probes on real loaders, and fail on missing/extra probes or covered paths
missing from fixtures. `cmake/check_json_schema_field_coverage.py` shares path
traversal with `cmake/json_schema_engine.py` and fails uncovered, stale,
duplicate, malformed, mismatched or unknown rows/probes; it is registered in
`cmake/quality_gate_runner.py` and both Python branches of
`tests/CMakeLists.txt` (`nexigen_json_schema_field_coverage_gate` and
`_selftest`, skip-return-77 fallback), with fixture scenarios in
`tests/quality/json_schema_field_coverage_gate_test.py`.

### D4. Parity, gates, traceability and docs

Both conformance targets include the owner generated production headers
through test-only relative includes and run all parity fixtures through them,
asserting identical accept/reject and path/keyword with the Python oracle and
test-support validator; parser-equivalence checks cover the existing config
examples and test suites without changing acceptance or diagnostics. New
capability `quality/json-schema-production-validation` (5 requirements, 24
scenarios) gets traceability/risk rows (`standard`, floor `100.0`, 24/24
bound), rule 8.7/AGENTS updates, `docs/agents/json-schema-production-validation.md`,
updates to the JSON schema, architecture, quality-gate, observe, exec and
platform-contract docs, CHANGELOG, glossaries, generated facts and Russian
`.doc` amendments.

## Rejected alternatives

- Hand-written validators per parser would duplicate the subset engine and
  drift from schema files.
- Making production modules depend on `tools/json-contracts/` or adding a new
  public module/header would add public surface, rank edges and an install
  contract; private owner-local generated headers keep layering clean.
- Loading schema files or Python at runtime would add cold runtime
  dependencies and failure modes outside the build; generation is build-time
  only and drift-checked.
- Generating production `to_json`/serializers now would replace hand-written
  emitters and change payload code paths; outbound coverage is enforced by
  conformance probes and field coverage instead.
- Static-only conformance without field coverage cannot detect a new schema
  property that no emitter or parser probe exercises.

## Verification

- `check_json_contract_generated.py --root . --report` verifies deterministic
  test-support and production headers/manifests and reports 11 production
  validators across 8 owners; fixture tests cover stale production header,
  hand-edited descriptor, manifest owner/header/symbol/sha mismatch, missing
  header and no partial writes on invalid schema input.
- `check_json_schema_field_coverage.py --root . --report` reports 15 schemas,
  964 property paths, 1399 manifest rows and 26 probes (11 config schemas
  emitter+parser; 4 outbound schemas emitter); fixture tests cover uncovered
  new property, missing emitter/parser coverage, stale path, unknown probe,
  unused probe, duplicate rows and registry mismatch.
- Both conformance CTests exercise generated production validators over the
  shared parity fixtures and field-coverage probe fixtures; existing config
  and parser suites stay green unchanged.
- After archive: 19 modules, 633 headers (580 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, 228 capabilities, 1 833 requirements, 5 517
  scenarios, 109 ADRs, 401 archived changes; 13 contracts; 15 schemas.
