# ADR 0111: JSON schema enforcement — declared profiles, consumed validation and generated normalizers

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `json-schema-enforcement`
- **Specs:** `quality/json-schema-enforcement`
- **Decision:** Complete the schema-first enforcement model without changing
  schemas, contracts, public headers, targets, CLI, modules or `source_cpp`
  counts. Declare validation profiles in the strict registry
  `quality/json-schema-profiles.tsv` (partial/override, context-specific
  `manifest`/`full`, allow-empty and lowercase normalizer paths), generate
  profile validators and normalizers from the same schemas, consume every
  production validation result (mapping failures into existing diagnostics or
  error paths), move suite-manifest dependency normalization and recorder
  manifest empty-`session_root` handling into generated helpers, add
  `parser-partial` field coverage/probes and parity fixtures, and enforce the
  rule with `cmake/check_json_schema_enforcement.py`. This record names
  `quality/json-schema-enforcement`, `json-schema-enforcement` and
  `json-schema-contracts`.
- **Gates:** `openspec validate json-schema-enforcement --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
  `python3 cmake/check_json_schema_enforcement.py --root . --report`,
  the JSON quality gate fixture tests, existing config/parser suites,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the eight-cell test matrix.
- **Follows:** ADR 0099, ADR 0104, ADR 0107, ADR 0109, ADR 0110

## Context

ADR 0110 generated private owner-local validators for the 11 config schemas
and integrated them into strict parsers, but best-effort settings loaders
(`logging`, `metrics`, `tracing`, `chrono`, `supervision`) discarded the
validator return with `static_cast<void>(...)` because legacy partial
override/profile documents are not full-schema documents. Production parser
code also carried hand-coded schema special cases: suite-manifest dependency
state lowercase normalization in `suite_manifest.cpp` and
`manifest_accessor.cpp`, and a recorder manifest empty-`session_root`
`minLength` exception in `recorder_config.cpp`. Field coverage recorded only
`emitter`/`parser` directions, so partial semantics had no mechanical
coverage or gate against ignored validation results or reintroduced ad-hoc
normalizers.

Baseline on clean `290d9d58` (after `json-schema-production-validation`):
19 modules, 633 headers (580 public + 53 detail), 274 `source_cpp`, 23 CLI
tools, 228 capabilities, 1 833 requirements, 5 517 scenarios, 109 ADRs, 401
archived changes; 13 platform contracts; 15 JSON schemas at
`schemas_version 1` (41 valid / 68 invalid examples,
`migration_candidates=0`); generated test descriptors 849 nodes / 631 fields /
299 required; production validators 11 schemas / 8 owners; field coverage 964
paths / 1 399 rows / 26 probes; parity corpus 75 files / 76 manifest rows.

## Decision

### D1. Strict profile registry

`quality/json-schema-profiles.tsv` (`# schema_profiles 1`, header
`# schema\tprofile\trequired\tallow_empty\tlowercase`) declares 13 profiles:
`partial` (`relaxed`) for all 11 config schemas, `suite-manifest` `full`
(`enforced`, lowercase
`apps[].startup_configs[].dependencies[].state`) and `recorder-config`
`manifest` (`enforced`, allow-empty `session_root`). Parsing validates exact
columns, unique `(schema, profile)`, known config schemas, profile tokens
(`full|partial|manifest`), `partial` must be `relaxed`, mandatory partial
coverage for every config schema, and resolution of every path through schema
properties to string-valued nodes (`allow_empty` minLength/string,
`lowercase` enum/string). The generator, drift gate and enforcement gate
share this parser in `cmake/json_schema_engine.py`; any invalid declaration
fails without rewriting outputs.

### D2. Generated profile validators, normalizers and manifest v2

`cmake/generate_json_schema_contracts.py` preserves `validate_<schema>(...)`
and additionally emits `validate_<schema>_<profile>(...)` for every profile
row: `required=relaxed` ignores required checks recursively while preserving
types/enums/bounds/lengths/patterns/arrays/additionalProperties/branches;
`allow_empty` compiles a profile-specific descriptor view with `minLength`
removed at the declared paths. Profiles with `lowercase` paths emit
`normalize_<schema>_<profile>(nlohmann::json&) noexcept` that lowercases only
declared string leaves through bounded fixed loops with no exceptions.
`tools/json-contracts/generated/json_schema_production_descriptors.tsv`
becomes `# production_descriptors 2` with per-schema/profile rows carrying
owner, schema, version, profile, header, validator symbol, normalizer symbol
(`-` when absent), nodes/fields/required and deterministic SHA-256.
Production outputs remain private, owner-local and deterministic.

### D3. Every loader consumes validation results

Strict parsers preserve full validation and existing false/`Status` failure
codes. Best-effort settings loaders call the generated `partial` validator on
the raw document; on failure they add a bounded structured diagnostic with
source, `failure.path` and `"schema: " + failure.keyword` through
`SettingsDiagnostics` unless an existing legacy diagnostic already names the
same path (no duplicate for one path/keyword). Legacy per-field diagnostics,
partial acceptance, defaults, merge ordering and redaction are unchanged.
`supervision_settings.cpp::from_json` uses partial validation before staging.
Suite-manifest normalization calls `normalize_suite_manifest_full` in
`suite_manifest.cpp`/`manifest_accessor.cpp` and removes local lowercase
helpers; strict loading still validates full, and `from_json` uses the
generated partial profile while retaining the legacy envelope guard for
partial documents that omit required top-level fields (preserving previously
accepted legacy inputs). `RecorderConfig::from_json` calls
`validate_recorder_config_manifest` and removes the `empty_session_root`
exception; `load_recorder_daemon_config` keeps full `validate_recorder_config`
(minLength) and rejects empty `session_root`.

### D4. Partial coverage, probes and parity

`quality/json-schema-field-coverage.tsv` adds `parser-partial` rows for every
property path of all 11 config schemas (964 config paths × third direction:
435 new rows, total 1 834 rows); the probe registry adds 11 partial probes
(total 37 probes) and `<schema>_parse_partial.json` fixtures under
`tests/contracts/fixtures/field-coverage/` validated through generated partial
validators in both conformance targets. The parity corpus adds 11 fixtures
(total 86 files / 87 rows) covering partial acceptance/rejection, lowercase
normalization and recorder manifest empty `session_root`; Python profile
helpers and generated C++ full/partial/profile validators plus normalizers
agree on accept/reject path/keyword. Loader tests add structured diagnostic,
deduplication and normalizer assertions.

### D5. Static enforcement gate

`cmake/check_json_schema_enforcement.py --root DIR [--registry PATH]
[--profiles PATH] [--probes PATH] [--report]` validates the profile registry
against schemas and generated headers/manifest v2, scans owner parser
translation units for consumed generated validator results (rejecting
`static_cast<void>`, `(void)` casts, bare/ignored calls, positive-condition
misuse and unused assignments), requires partial failure branches to expose
`failure.path`/`failure.keyword` or return existing error paths, requires
declared normalizers/profile validators, rejects legacy hand-coded helper
names, and verifies `parser-partial` manifest rows/probes/fixtures for every
config schema. Exit codes are 0/1/2; fixture scenarios live in
`tests/quality/json_schema_enforcement_gate_test.py`; the gate is registered
in `cmake/quality_gate_runner.py` and both Python branches of
`tests/CMakeLists.txt` (`nexigen_json_schema_enforcement_gate` and
`..._selftest`, skip-return-77).

### D6. Traceability, records and docs

New capability `quality/json-schema-enforcement` has 5 requirements and 23
scenarios, bound in `quality/traceability.tsv` and
`quality/traceability-risk.tsv` (`standard`, floor `100.0`, measured 23/23),
with regenerated `quality/scenario-map.tsv` and floors. Rule 8.7 in
`docs/agents/architecture-rules.md`, AGENTS.md pointers,
`docs/adr/README.md`, `docs/agents/json-schema-enforcement.md`, updates to
json-schema/production-validation/conformance/schemas/platform-contracts/
quality-gates/architecture/observe/exec-manifest docs, `CHANGELOG.md`,
glossaries, generated facts/overviews and the paired Russian docs record the
change.

## Rejected alternatives

- Keeping the discarded validation result (`static_cast<void>`) and relying on
  legacy per-field checks would leave generated validation unenforced and could
  not diagnose schema-only failures or bound path/keyword/source data.
- Cloning schemas for partial documents would duplicate schema authority and
  drift; declarative profiles plus generated views keep one schema source.
- Hand-coded lowercase/allow-empty logic in individual parsers reproduces the
  special cases removed here and cannot be mechanically audited; generated
  normalizers/profiles keep behavior declarative.
- Reporting duplicate schema and legacy diagnostics for the same path would
  alter existing diagnostic counts/texts; suppressing same-path duplicates
  preserves compatibility while still exposing schema-only failures.
- Runtime schema loading or Python in production would add cold-path runtime
  dependencies and non-throwing hazards; generation stays build-time only.

## Verification

- `check_json_contract_generated.py --root . --report` reports 15 schemas,
  849 nodes, 631 fields, 299 required, 11 production validators, 13 profiles,
  1 normalizer, 8 owners; fixture tests cover profile manifest v2,
  validator/normalizer emission, drift and no partial writes.
- `check_json_schema_field_coverage.py --root . --report` reports 964 paths,
  1 834 rows, 37 probes and 11 config schemas with emitter/parser/parser-partial
  coverage; fixture tests cover missing partial rows/probes/fixtures and stale
  paths.
- `check_json_schema_enforcement.py --root . --report` reports 13 profiles,
  11 config schemas, 24 validators, 1 normalizer and passes; fixture tests
  reject ignored-result variants, missing validators/normalizers, legacy
  helpers, invalid profiles and coverage gaps.
- Both conformance CTests exercise full/partial/profile parity fixtures,
  normalizers, `parser-partial` probes, strict parser failure preservation and
  best-effort structured diagnostics/dedup/normalizer behavior; existing
  config and parser suites stay green.
- After archive: 19 modules, 633 headers (580 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, 229 capabilities, 1 838 requirements, 5 540
  scenarios, 110 ADRs, 402 archived changes; 13 contracts; 15 schemas.
