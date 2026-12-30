# JSON schema conformance

This page describes the executable JSON schema contract workflow established by
ADR 0109. It complements `docs/agents/json-schemas.md` (catalog, examples and
compatibility rules), `docs/agents/json-schema-production-validation.md`
(private production validators and field coverage) and rule 8.7 in `docs/agents/architecture-rules.md`.

## Layout

```
quality/json-schemas.tsv                    # catalog (28 schemas, schemas_version 1)
schemas/{observe,config}/<schema>.schema.json
schemas/examples/<schema>/{valid,invalid}/
cmake/json_schema_engine.py                 # shared stdlib-only validation engine
include/nexigen/core/json_field.hpp         # shared private C++ runtime declarations (ADR 0123)
src/core/json_field.cpp                     # single compiled C++ validation engine (ADR 0123)
cmake/check_json_schema_compatibility.py    # catalog/examples/compatibility gate
cmake/generate_json_schema_contracts.py     # deterministic descriptor CLI facade (ADR 0127)
cmake/json_contract_{model,compiler,render,guard}.py  # bounded private generator modules
cmake/check_json_contract_generated.py      # generated drift gate
tools/json-contracts/
  CMakeLists.txt                            # build-tree-only nexigen_json_contract_support
  include/nexigen/tools/contracts/
    json_schema_validator.hpp               # descriptor vocabulary + validator API
    generated_json_schema_descriptors.hpp   # GENERATED, committed, drift-checked
  src/json_schema_validator.cpp             # C++ subset validator
  generated/json_schema_descriptors.tsv     # GENERATED inventory manifest
tests/contracts/fixtures/parity/            # shared Python/C++ parity corpus + manifest
tests/support/json_conformance.hpp          # test-side conformance check helpers
```

`nexigen_json_contract_support` (`nexigen::tools::contracts`) is a
build-tree-only STATIC test support target linking only `nexigen_core` and
`nlohmann_json::nlohmann_json`. It has no install rules, no public
`include/nexigen/` header and no module rank row; production modules never
include or link it. Only the conformance test executables link it.

## Supported keyword subset and parity

The Python engine (`cmake/json_schema_engine.py`), the C++ validator over
generated descriptors and the shared compiled production runtime
(`nexigen::core::json_schema` in `include/nexigen/core/json_field.hpp`
/ `src/core/json_field.cpp`) implement the same fixed draft 2020-12 subset:

- metadata and structure: `$schema`, `$id`, `$defs`, `$ref` (local `#/...`
  only), `type`, `properties`, `required`, `additionalProperties` (boolean or
  schema), `items`, `prefixItems`, `oneOf`, `anyOf`, `allOf`;
- values: `enum`, `const`, `minimum`, `maximum`, `minLength`, `maxLength`,
  `pattern`, `minItems`, `maxItems`;
- annotations ignored for validation: `description`, `title`, `default`,
  `examples`, `format`;
- `x-nexigen-schema` is the only permitted `x-nexigen-*` metadata.

Validation order is deterministic in both engines: `$ref` first, then `type`
(early return on mismatch), `const`, `enum`, numeric bounds, string
length/pattern, array item bounds/`prefixItems`/`items`, object
`required`/`properties`/`additionalProperties`, `allOf`, `anyOf`, `oneOf`.
Failures report a display JSON path (`$` at root, dotted properties,
zero-based array indexes) and the failing keyword; the first failure is the
parity oracle. Both engines are exercised by the shared fixture corpus under
`tests/contracts/fixtures/parity/`:
`tests/quality/json_schema_engine_test.py` validates Python decisions and the
C++ `nexigen_json_schema_conformance_tests` target validates the same fixtures
through generated descriptors.

## Generator and descriptors

`python3 cmake/generate_json_schema_contracts.py --root . --write [--report]`
loads the catalog and every schema through `cmake/json_schema_engine.py`,
validates the complete input before touching outputs, and emits deterministic
bytes (no timestamps or host paths):

- `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
  — per-schema tables sorted by schema id: string pool, scalar literal table,
  enum-literal list, property rows, required names, node lists, and normalized
  node rows covering types, `$ref` node links, `const`/`enum`, bounds,
  lengths, patterns, array `items`/`prefixItems`, unions and
  `additionalProperties` mode/schema;
- `tools/json-contracts/generated/json_schema_descriptors.tsv` — manifest with
  `# json_descriptors 1`, header
  `# schema	version	kind	nodes	fields	required	examples_sha256` and one
  row per schema sorted by id; the SHA-256 covers the canonical schema file
  bytes plus normalized descriptor JSON.

`python3 cmake/generate_json_schema_contracts.py --root . --check` compares
committed outputs and exits non-zero naming the schema, stale file, field and
descriptor source schema file. Malformed schemas, metadata drift, unsupported
keywords and non-local `$ref`s fail before any output is rewritten.

`python3 cmake/check_json_contract_generated.py --root . [--report]` wraps
the check, verifies manifest rows/counts/hashes against compiled descriptors,
requires the shared runtime include/alias and declaration/definition symbols
in the paired owner header/`src/<owner>/generated/json_schema_validation.cpp` unit,
rejects tables/bodies in headers and inline engine tokens in either output,
and enforces the two-tier 800-line header / 8 000-line compiled-unit ceilings.
It reports per-owner header/source paths, the schema/descriptor/node/field
inventory plus `production_runtime=nexigen/core/json_field.hpp;
production_engine_copies=0; production_header_lines=390;
production_unit_lines=5426; production_lines=5816`. It is registered in
`cmake/quality_gate_runner.py` and as the CTest
`nexigen_json_contract_generated_gate` (selftest
`json_contract_generated_gate_test.py`).

## Conformance adapters and probes

Each conformance target links the owning production targets and calls real
emitters and parsers, not copies:

- `tests/contracts/json_schema_conformance_test.cpp` (`nexigen_json_schema_conformance_tests`,
  COM-free compatible): parity fixtures, descriptor-vs-schema metadata drift
  check, `metrics-bridge-config` strict parser, `suite-manifest` lenient
  parser, logging/metrics/tracing/recorder/chrono/supervision/application
  settings emitters and loaders, probe config when probe is built, and
  failure-diagnostic checks naming schema id, emitter/fixture, path and
  keyword.
- `tools/nexigen-observe/tests/json_schema_conformance_test.cpp`
  (`nexigen_observe_json_schema_conformance_tests`, built when observe is
  enabled): `ObserveEnvelope` route payloads, `ApiError`, all eight SSE event
  payloads, `HostSnapshot`, UI preference profiles, strict `ObserveConfig`
  loading and probe config when available.

Emitters build the real production JSON document (`to_json`, `make_envelope_json`,
model view emitters, generated settings snapshots) and validate it through
`contracts::validate_json(schema_id, document)`. Strict parsers accept every
valid home example and reject every invalid one; lenient parsers keep
`additionalProperties: true` extra fields. Failure output uses
`contracts::format_failure`, so a failing adapter prints the schema id, source
emitter/fixture name, JSON path and keyword. To author a probe: choose the
owned production structure/loader, emit or load the document, call
`check_document`/`conformance_failure`, add valid/invalid examples under
`schemas/examples/<schema>/`, and add a parity fixture when engine semantics
change.

## Production validation and field coverage

ADR 0110 extends the same generator to emit deterministic private
owner-local paired outputs (`src/<owner>/generated/json_schema_validation.hpp`
declarations plus sibling `src/<owner>/generated/json_schema_validation.cpp` tables and
definitions, `tools/nexigen-observe/src/generated/...`,
`tools/nexigen-probe/src/generated/...`) and the production inventory
`tools/json-contracts/generated/json_schema_production_descriptors.tsv`.
ADR 0111 adds declared profile validators
(`validate_<schema>_<profile>`) and lowercase normalizers
(`normalize_<schema>_<profile>`) from `quality/json-schema-profiles.tsv`; the
production manifest is `# production_descriptors 3` with one row per
schema/profile and a `source` column. ADR 0123 reduces the shared engine to one
compiled private core runtime, and ADR 0126 moves the ten generated headers'
descriptor tables and wrapper definitions into paired compiled units:
declaration-only headers total 390 lines (ceiling 800), compiled units total
5 426 lines (ceiling 8 000, combined 5 816), `engine_copies=0`, and
`quality/json-schema-profiles.tsv` stays the versioned
`json-schema-profiles` platform contract (14 contracts) with baseline-aware
semantic compatibility in `check_json_schema_enforcement.py`; `source_cpp` is
276 (266 + eight generated `src/` units + two COM backend units) and public headers stay 480/534/54. Owners
validate raw JSON through `validate_<schema>(const nlohmann::json&,
ValidationFailure&) noexcept` (strict) or declared profiles (best-effort
partial, manifest context) before projection while preserving existing
acceptance, defaults, redaction, lenient unknown-key behavior and best-effort
diagnostics; every result is consumed and best-effort failures record bounded
`failure.path`/`failure.keyword` diagnostics. Generated production headers and
compiled units stay private and are never installed or included across
modules. The field-coverage manifest `quality/json-schema-field-coverage.tsv`,
probe registry `tests/contracts/fixtures/field-coverage-probes.tsv`, fixtures
under `tests/contracts/fixtures/field-coverage/` and
`cmake/check_json_schema_field_coverage.py` prove every schema property path
has coverage (config schemas `emitter`/`parser`/`parser-partial`, outbound
schemas `emitter`). Both conformance targets exercise production validators,
profile validators, normalizers and `parser-partial` probes on the shared
parity corpus (86 files / 87 manifest rows); see
`docs/agents/json-schema-production-validation.md` and
`docs/agents/json-schema-enforcement.md`.

## Regeneration workflow

Descriptor regeneration is explicit and deterministic; no production target runs the generator.

1. Edit the schema file under `schemas/` (and catalog row when its metadata
   changes), keeping metadata, local refs and the supported subset valid.
2. Update golden valid/invalid examples and any parity fixture in
   `tests/contracts/fixtures/parity/`.
3. Run `python3 cmake/generate_json_schema_contracts.py --root . --write`
   to regenerate descriptor headers/manifests, paired production owner
   declaration headers/compiled units and profile descriptors from
   `quality/json-schema-profiles.tsv` (declaration errors leave all outputs
   untouched).
4. Run `python3 cmake/check_json_schema_compatibility.py --root . --report`,
   `python3 cmake/check_json_contract_generated.py --root . --report`,
   `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
   `python3 cmake/check_json_schema_enforcement.py --root . --report`,
   `python3 tests/quality/json_contract_generated_gate_test.py`,
   `python3 tests/quality/json_schema_field_coverage_gate_test.py`,
   `python3 tests/quality/json_schema_enforcement_gate_test.py`,
   `python3 tests/quality/json_schema_engine_test.py`,
   `python3 tests/quality/json_schema_runtime_test.py`,
   `python3 tests/quality/json_schema_compiled_data_test.py`,
   `python3 tests/quality/json_schema_compiled_data_ownership_test.py` and the
   conformance CTests (split suites/support <=500 lines, ADR 0127).
5. Keep `docs/agents/json-schemas.md` compatibility classification, ADR
   records (0107/0109/0110/0111/0123/0126) and
   `docs/agents/json-schema-enforcement.md` current; run
   `scripts/run-quality-gates.sh`.

## Migration procedure

- **Breaking schema change:** raise the catalog `version`, update the schema
  file `x-nexigen-schema`, add a new accepted ADR naming the schema and
  `json-schema-contracts`, regenerate descriptors/manifest, update examples,
  parity fixtures and conformance probes, then run the compatibility and drift
  gates.
- **Platform-contract `json-schema` row migration:** update the row version
  (higher than baseline), point `source` at the schema file, set `marker` to the
  exact `"x-nexigen-schema": "<schema>@<version>"` literal present in the
  file, cite a new accepted ADR naming `platform-contracts` and the contract,
  and keep the catalog `json-schema-catalog` row synchronized. The
  `metrics-bridge-config` row was migrated in ADR 0109 to version 2 with
  source `schemas/config/metrics-bridge-config.schema.json` and marker
  `"x-nexigen-schema": "metrics-bridge-config@2"`; contracts are 14 (including
  `json-schema-profiles` from ADR 0123) and `migration_candidates=0`.
- **New external schema:** add a catalog row (owner, version 1, schema file,
  kind, consumers, stable, accepted ADR), valid/invalid examples, a store/runtime
  adapter probe in the conformance test, then regenerate descriptors and
  update traceability/scenario map floors.

## Review checklist

- [ ] Every registered schema still has a catalog row, draft 2020-12 metadata,
      valid/invalid examples and a real-emitter/parser conformance probe.
- [ ] Generated descriptor header and manifest are committed and fresh
      (`check_json_contract_generated.py --root . --report` exits 0); no
      generated artifact exists under `include/nexigen/` or install rules.
- [ ] Python gate imports `cmake/json_schema_engine.py`; no duplicate local
      validator remains; parity fixtures and both conformance CTests agree on
      accept/reject, path and keyword.
- [ ] Strict/lenient parser behavior matches schema strictness and emitted
      documents preserve field names/values.
- [ ] Breaking changes bumped the schema version and added a new accepted ADR;
      the `json-schema-catalog` row and any migrated `json-schema` platform row
      agree on version/marker; `migration_candidates=0`.
- [ ] Production owner validators, declared profile validators/normalizers,
      consumed validation results/diagnostics, field-coverage rows/probes
      (including `parser-partial`) and paired generated production outputs are
      fresh; declaration headers include the shared core runtime and carry no
      tables/bodies/engine tokens, compiled units own tables/definitions and
      carry no inline engine copy (`engine_copies=0`, headers ≤800 lines,
      units ≤8 000 lines, manifest v3 `source`); the profile registry and its
      `json-schema-profiles` platform-contract row/baseline are synchronized;
      `check_json_schema_enforcement.py --root . --report`,
      `tests/quality/json_schema_runtime_test.py` and
      `tests/quality/json_schema_compiled_data_test.py` and
      `tests/quality/json_schema_compiled_data_ownership_test.py` pass;
      generator modules stay bounded/acyclic via `json_contract_*` (ADR 0127);
      traceability,
      scenario map/floors, ADR 0109/0110/0111/0123/0126, rule 8.7/AGENTS and
      docs are updated; `scripts/run-quality-gates.sh` and the validation
      ladder pass.
