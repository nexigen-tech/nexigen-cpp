# External JSON schema contracts

External JSON documents are governed by one versioned schema registry,
`quality/json-schemas.tsv`. The authoritative decisions are ADR 0107 (catalog/examples) and ADR 0109
(generated descriptors and conformance), the capabilities are
`quality/json-schema-contracts` and `quality/json-schema-conformance`, and the
compiler-free gates are `cmake/check_json_schema_compatibility.py`,
`cmake/check_json_contract_generated.py`,
`cmake/check_json_schema_field_coverage.py` and
`cmake/check_json_schema_enforcement.py`. ADR 0123 adds the shared private
validation runtime (`nexigen::core::detail::json_schema` in existing
`include/nexigen/core/json_field.hpp`, compiled once in
`src/core/json_field.cpp`) and registers `quality/json-schema-profiles.tsv` as
the versioned `json-schema-profiles` platform contract (14 contracts). ADR 0126
pairs each declaration-only generated owner header with a private compiled
`src/<owner>/generated/json_schema_validation.cpp` unit for descriptor tables and wrapper
definitions (manifest `# production_descriptors 3` with `source`; headers
≤800 lines, units ≤8 000 lines). Rule 8.7 in
`docs/agents/architecture-rules.md` makes the registry part of platform
contract governance. The generator, descriptor layout, parity subset and
conformance adapter/probe workflow are documented in
`docs/agents/json-schema-conformance.md`; production validation and field
coverage are documented in `docs/agents/json-schema-production-validation.md`;
declared validation profiles, generated normalizers and the enforcement gate
are documented in `docs/agents/json-schema-enforcement.md`.

## Catalog schema

`quality/json-schemas.tsv` starts with `# schemas_version N` (currently 1)
followed by the exact eight-column header:

```tsv
# schema	owner	version	schema_file	kind	consumers	status	adr
```

Rows are validated strictly:

- `schema`: unique identifier matching `^[a-z][a-z0-9-]+$`;
- `owner`: existing module (`include/nexigen/<owner>`) or `tools/<tool>`;
- `version`: positive integer schema major version;
- `schema_file`: repo-relative POSIX path matching
  `schemas/(observe|config)/<schema>.schema.json`;
- `kind`: `http-json`, `sse-events`, `snapshot-json`, `ui-preferences` or
  `config`;
- `consumers`: non-empty unique comma-separated lower-case tokens
  (`^[a-z][a-z0-9_-]*$`);
- `status`: `stable` or `experimental`;
- `adr`: existing Accepted ADR under `docs/adr/` whose text names
  `json-schema-contracts` and the schema id.

Blank lines and full-line `#` comments after the header are ignored; empty
fields, surrounding whitespace, duplicate ids and malformed rows fail.

The catalog is synchronized with the `json-schema-catalog` row in
`quality/platform-contracts.tsv` (`json-schema-catalog`, version 1, source
`quality/json-schemas.tsv`, marker `schemas_version 1`, ADR
`0107-json-schema-contracts.md`). Existing platform-contract `json-schema`
rows sharing a schema id must agree on version; unregistered legacy
`json-schema` rows are reported as migration candidates until migrated.

## Schema files and supported subset

Each schema is a two-space-indented JSON object under `schemas/observe/` or
`schemas/config/`:

- `$schema` is exactly `https://json-schema.org/draft/2020-12/schema`;
- `$id` is `https://nexigen.local/schemas/<observe|config>/<schema>.schema.json`;
- root `type` is `object`;
- `x-nexigen-schema` is exactly `<schema>@<version>`;
- only local `#/...` references are allowed and must resolve under `$defs`;
- the supported keyword subset is `type`, `properties`, `required`,
  `additionalProperties`, `items`, `prefixItems`, `enum`, `const`, `oneOf`,
  `anyOf`, `allOf`, `$ref`, `minimum`, `maximum`, `minLength`, `maxLength`,
  `pattern`, `minItems`, `maxItems`, plus annotation-only `description`,
  `title`, `default`, `examples` and `format`;
- unknown keywords and any `x-nexigen-*` metadata other than
  `x-nexigen-schema` fail the gate.

Strict parsers use `additionalProperties: false` where unknown keys are
rejected (`observe-config`, `metrics-bridge-config`,
`observe-ui-preferences`, `observe-host-snapshot`). Lenient parsers
(`suite-manifest`, logging/metrics/tracing settings, `recorder-config`) keep
`additionalProperties: true` so validation never rejects a document the
current parser accepts. Schema files describe current emitters/parsers; they
do not change payloads, routes, events, defaults or parser strictness.

## Golden examples

Examples live beside the schemas:

```
schemas/examples/<schema>/valid/<name>.json
schemas/examples/<schema>/invalid/<name>.json
schemas/examples/<schema>/invalid/<name>.expect.json
```

Every valid example must validate against the current schema; every invalid
example must fail validation. An optional `.expect.json` object
(`{"path": "...", "keyword": "..."}`) pins the deterministic failing path and
keyword (for example `$`/`oneOf` for a union or `logging.level`/`enum` for a
property). The gate validates examples with a built-in stdlib-only subset
validator, so no external Python packages are required. Optional
`compat-v<N>/valid/` directories may preserve previous major payloads for
future migrations and are not validated against the current schema.

C++ tests stay schema-free at runtime but pin semantic fields and load the
same golden examples (`NEXIGEN_SCHEMA_EXAMPLE_DIR`) for observe HTTP/SSE,
host snapshot, live model, strict observe config, suite manifest, telemetry
profile (`logging.json`, `metrics.json`, `tracing.json`), `recd.json`,
`metrics_bridge` section and recorder config; `ui_static_test.py` checks the
browser-local preference examples.

## Compatibility rules

The gate compares against a baseline catalog and schema files from
`--baseline PATH` (file or directory) or `git show <git-ref>:...` (default
`HEAD`).

Breaking changes require a higher `version` and a **different** accepted ADR
naming the schema and `json-schema-contracts`:

- property removal or rename, `type` change, new `required` property;
- `enum` value removal, or enum value addition on a `stable` schema
  (additions on `experimental` schemas are additive);
- `const` add/remove/change;
- `oneOf`/`anyOf` branch removal or narrowing (including removed HTTP routes
  and SSE event definitions);
- `additionalProperties` true/absent to false or adding a constraint;
- tightening `minimum`/`maximum`/`minLength`/`maxLength`/`minItems`/`maxItems`;
- adding/changing `pattern`, removing `$defs` entries or changing `$ref`;
- catalog metadata changes (`owner`, `schema_file`, `kind`, `consumers`,
  `status`), removed rows, or version decreases.

Compatible/additive changes pass at the same version and are reported as
compatible:

- new optional properties, relaxed numeric/length/item bounds, removed
  `required` entries, enum additions on `experimental` schemas, added
  `oneOf`/`anyOf` branches, `additionalProperties` false to true, `$defs`
  additions, and description/title/default/examples/format-only edits.

Unchanged rows and new schema rows with valid metadata, schema, examples and
ADR pass; a missing baseline schema file is treated as a new schema.

## Migration workflow

1. Capture the current emitted/parsed document and describe it in the schema
   file matching parser strictness.
2. Add representative valid/invalid examples under
   `schemas/examples/<schema>/` (and expected-error metadata where useful).
3. Add or update the catalog row with owner, version, kind, consumers, status
   and an accepted ADR naming the schema and `json-schema-contracts`.
4. For a breaking change, raise `version`, update `x-nexigen-schema`, create
   the new accepted ADR, and update the `json-schema-catalog` platform-contract
   row/version marker when `schemas_version` changes.
5. Regenerate the C++ descriptors, paired owner headers/compiled units and
   manifests with `python3 cmake/generate_json_schema_contracts.py --root .
   --write` (bounded private `json_contract_*` modules behind the CLI facade,
   ADR 0127), add or update shared parity fixtures under
   `tests/contracts/fixtures/parity/`, add a real-emitter/parser conformance
   probe (see `docs/agents/json-schema-conformance.md`), update
   `quality/json-schema-profiles.tsv` for partial/manifest/normalizer
   declarations, and update `quality/json-schema-field-coverage.tsv` plus the
   probe registry/fixtures for every added/renamed property (including
   `parser-partial`; see `docs/agents/json-schema-production-validation.md`
   and `docs/agents/json-schema-enforcement.md`).
6. Add golden/schema assertions to the relevant C++/Python tests.
7. Run `python3 cmake/check_json_schema_compatibility.py --root . --report`,
   `python3 cmake/check_json_contract_generated.py --root . --report`,
   `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
   `python3 cmake/check_json_schema_enforcement.py --root . --report`,
   `python3 tests/quality/json_schema_compatibility_gate_test.py`,
   `python3 tests/quality/json_contract_generated_gate_test.py`,
   `python3 tests/quality/json_schema_field_coverage_gate_test.py`,
   `python3 tests/quality/json_schema_enforcement_gate_test.py`,
   `python3 tests/quality/json_schema_engine_test.py`,
   `python3 tests/quality/json_schema_runtime_test.py`,
   `python3 cmake/check_contract_compatibility.py --root . --report`, the
   conformance CTests and `scripts/run-quality-gates.sh`.

The four remaining config schemas (`chrono-config`, `supervision-config`,
`application-config`, `probe-config`) and the `metrics-bridge-config`
platform-contract migration to version 2 schema source were delivered by ADR
0109; later waves added the generated production validators and profiles
(ADR 0110/0111), and ADR 0126 moved their tables and definitions into paired
compiled owner units. The catalog now holds 28 schemas (24 config, 62 valid /
114 invalid examples) and 14 platform contracts; ADR 0123 consolidates the
shared runtime and registers the profile registry as the
`json-schema-profiles` platform contract with baseline-aware semantic change
enforcement (`check_json_schema_enforcement.py --baseline/--git-ref`).
`migration_candidates=0`; the migrated row points at
`schemas/config/metrics-bridge-config.schema.json` with marker
`"x-nexigen-schema": "metrics-bridge-config@2"`. Legacy `json-schema`
platform-contract rows continue to be checked by ADR 0104; the schema catalog
gate additionally checks version agreement when the schema id is registered.

## Review checklist

- [ ] The JSON document is externally visible (HTTP/SSE/UI/config/manifest)
      and has one unique `quality/json-schemas.tsv` row.
- [ ] Schema metadata (`$schema` 2020-12, stable `$id`, root object,
      `x-nexigen-schema`), local-only `$ref`s and the supported keyword subset
      are valid.
- [ ] Strictness matches the current parser (`additionalProperties` false only
      where unknown keys are rejected).
- [ ] Every schema has valid and invalid golden examples; invalid examples
      fail deterministically at the expected path/keyword.
- [ ] Breaking changes bump `version` and cite a new accepted ADR; no version
      decrease or silent removal occurred.
- [ ] `json-schema-catalog` and any shared `json-schema` platform-contract
      rows agree on version; `schemas_version` marker matches.
- [ ] Golden example assertions and real-emitter/parser conformance probes
      bind the schema files to production code; generated descriptors and the
      inventory manifest are regenerated and fresh; shared Python/C++ parity
      fixtures cover the supported subset; traceability/scenario-map entries
      are current.
- [ ] `check_json_schema_compatibility.py --root . --report`,
      `check_json_contract_generated.py --root . --report`,
      `check_json_schema_field_coverage.py --root . --report`,
      `check_json_schema_enforcement.py --root . --report`,
      `json_schema_compatibility_gate_test.py`,
      `json_contract_generated_gate_test.py`,
      `json_schema_field_coverage_gate_test.py`,
      `json_schema_enforcement_gate_test.py`, `json_schema_engine_test.py`,
      `json_schema_runtime_test.py`, the conformance CTests and
      `scripts/run-quality-gates.sh` pass. Generated production headers are
      declaration-only and paired with compiled `src/<owner>/generated/json_schema_validation.cpp`
      units carrying tables/definitions over the shared core runtime
      (`engine_copies=0`, headers ≤800 lines, units ≤8 000 lines, manifest v3);
      profile changes follow the `json-schema-profiles` version/ADR/baseline
      contract.

## Related records

- `docs/adr/0107-json-schema-contracts.md`
- `docs/agents/architecture-rules.md` rule 8.7
- `docs/agents/json-schema-conformance.md`
- `docs/adr/0109-json-schema-conformance.md`
- `docs/adr/0110-json-schema-production-validation.md`
- `docs/adr/0123-shared-json-schema-runtime.md`
- `docs/adr/0126-compiled-schema-data.md`
- `docs/agents/json-schema-production-validation.md`
- `docs/agents/platform-contracts.md`
- `docs/agents/quality-gates.md`
- `quality/json-schemas.tsv`
- `docs/observe.md`
- `docs/exec-manifest.md`
