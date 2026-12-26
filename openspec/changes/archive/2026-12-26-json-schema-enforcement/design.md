# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 290d9d58` (after
`json-schema-production-validation`): 19 modules, 633 headers (580 public +
53 detail), 274 `src/` `.cpp`, 23 CLI tools, 228 capabilities, 1 833
requirements, 5 517 scenarios, 109 ADRs, 401 archived changes; scenario map
2 679 / 5 517 = 48.56 % (70 ratchet gates + 228 risk floors); 13 platform
contracts; 15 JSON schemas at `schemas_version 1` (41 valid / 68 invalid
examples, `migration_candidates=0`); test descriptors 849 nodes / 631 fields
/ 299 required; production validators 11 schemas / 8 owners; field coverage
964 paths / 1 399 rows / 26 probes; parity corpus 75 files / 76 rows.

Current generated production headers (all under owner-private paths):
`src/exec/generated/json_schema_validation.hpp` (suite-manifest,
metrics-bridge-config, recorder-config), `src/logging/...`,
`src/metrics/...`, `src/tracing/...`, `src/recorder/...` (recorder mirror),
`src/chrono/...`, `src/app/...` (supervision/application),
`tools/nexigen-observe/src/generated/...`, `tools/nexigen-probe/src/generated/...`.
Existing integration gaps inspected:

- `src/logging/settings.cpp::merge_document`,
  `src/metrics/metrics_settings.cpp::merge_metrics_document`,
  `src/tracing/tracing_settings.cpp::merge_tracing_document`,
  `src/chrono/settings.cpp::merge_document`,
  `src/app/supervision_settings.cpp::merge_document` call
  `static_cast<void>(generated_json_schema::validate_<schema>(...))` and
  discard the result, retaining legacy per-field diagnostics/partial profiles;
- `src/app/supervision_settings.cpp::from_json` returns early on validator
  failure, while `merge_document` ignores it;
- `src/exec/suite/suite_manifest.cpp` has hand-coded
  `normalize_manifest_dependency_states`/`normalize_manifest_app_dependencies`,
  plus a `manifest_has_required_schema_shape` pre-check before validation;
- `src/exec/instance/manifest_accessor.cpp` repeats dependency-state
  normalization before `from_json`;
- `src/exec/suite/recorder_config.cpp` has a hand-coded
  `empty_session_root`/`minLength` exception so manifest parsing can derive
  the per-suite default, while `src/recorder/recorder_daemon_config_json.cpp`
  enforces the full schema;
- `quality/json-schema-field-coverage.tsv` has only `emitter`/`parser`
  directions (1 399 rows: 964 paths, config paths both directions,
  outbound-only emitter); probe registry has 26 probes/fixtures;
  `check_json_schema_field_coverage.py` requires `emitter`/`parser` only;
- `cmake/check_json_contract_generated.py` validates generated production
  headers/manifest but does not reject ignored validator return values or
  ad-hoc parser normalizers;
- shared subsets/parity engine: `cmake/json_schema_engine.py` (~1.2k lines),
  `tools/json-contracts/` test support, generated production headers contain
  bounded `ValidationFailure{path[256], keyword[64]}` and inline validators.

## Goals / Non-Goals

**Goals:**

- Make every production inbound JSON loader consume generated validation
  results; eliminate `static_cast<void>(validate...)` and similar ignores.
- Declare partial and context-specific profiles/normalizers explicitly in
  `quality/json-schema-profiles.tsv`; generate profile validators and
  normalization/allow-empty helpers from one schema+profile source.
- Preserve existing acceptance/rejection, partial best-effort merge behavior,
  defaults, diagnostics, error codes and redaction; add structured
  path/keyword/source diagnostics without duplicate messages.
- Move suite-manifest lowercase normalization and recorder manifest
  empty-`session_root` allowance to generated helpers/profiles; gate against
  reintroducing ad-hoc parser special cases.
- Extend field coverage/parity/conformance with `parser-partial` and
  profile/normalizer fixtures; add static enforcement gate.

**Non-Goals:**

- No public headers, installed targets, modules/ranks, CLI, `source_cpp`,
  schema/contract version or field changes; schemas stay 15
  (`schemas_version 1`, `metrics-bridge-config` v2), platform contracts stay
  13.
- No production runtime schema-file/Python dependency, no replacement of
  semantic/cross-field validation, no generated `to_json`/emitters.
- No new JSON Schema keywords/versions beyond already supported subset;
  normalizers/profiles are external declarative metadata, not schema
  structural changes.
- No lowering of thresholds/floors or change to existing diagnostic text/
  error codes where tests assert them.

## Decisions

### D1. Profile registry `quality/json-schema-profiles.tsv`

Strict TSV with version marker and exact columns:

```tsv
# schema_profiles 1
# schema	profile	required	allow_empty	lowercase
logging-config	partial	relaxed	-	-
metrics-config	partial	relaxed	-	-
tracing-config	partial	relaxed	-	-
chrono-config	partial	relaxed	-	-
supervision-config	partial	relaxed	-	-
application-config	partial	relaxed	-	-
observe-config	partial	relaxed	-	-
metrics-bridge-config	partial	relaxed	-	-
probe-config	partial	relaxed	-	-
suite-manifest	partial	relaxed	-	-
suite-manifest	full	enforced	-	apps[].startup_configs[].dependencies[].state
recorder-config	partial	relaxed	-	-
recorder-config	manifest	enforced	session_root	-
```

Format details:

- first non-empty line `# schema_profiles 1`, exact header
  `# schema<TAB>profile<TAB>required<TAB>allow_empty<TAB>lowercase`;
- `(schema, profile)` unique; `schema` exists in `quality/json-schemas.tsv`
  and has `kind=config`; `profile` matches
  `^[a-z][a-z0-9_]*$`; every config schema has a `partial` row;
- `required` is `enforced` or `relaxed` (`partial` must be `relaxed`);
- `allow_empty` / `lowercase`: `-` or comma-separated JSON dot-paths (with
  `[]` array traversal and union branch titles as in field coverage) that
  resolve through schema `properties` to string-valued nodes; `lowercase`
  paths must have enum/string types; `allow_empty` paths must have `minLength`
  constraint (or string type); no unknown path/token;
- `full` profile may declare normalizers/overrides; `manifest` profile for
  `recorder-config` allows empty `session_root`; unknown profile names are
  allowed only if declared valid generic profile tokens
  (`full|partial|manifest`).

Generator and `check_json_contract_generated.py` validate this registry
against schemas and fail naming schema/profile/path on any mismatch; the
profiles file is also checked by the new enforcement gate.

### D2. Generated profile validators and normals

Extend `cmake/generate_json_schema_contracts.py`:

- Existing full validator symbols `validate_<schema>(...)` are preserved for
  backward compatibility; for each profile row emit
  `validate_<schema>_<profile>(const nlohmann::json&, ValidationFailure&) noexcept`
  (or non-const where normalization applies).
- `partial` profile semantics: same descriptor tables as full, with every
  object node's `required` set ignored recursively during validation; `$ref`,
  `allOf`/`anyOf`/`oneOf`, types, `enum`/`const`, bounds, lengths, patterns,
  arrays and `additionalProperties` remain enforced. No new schema keywords
  are needed.
- `manifest`/profile seed overrides: generator applies profile `allow_empty`
  to relax `minLength` lower bound to 0 for those string paths in that
  profile's descriptor view; all other constraints unchanged.
- Normalizers: for each profile with `lowercase` paths, emit bounded
  `normalize_<schema>_<profile>(nlohmann::json&) noexcept` that lowercases
  string values only at declared paths (missing/wrong-type paths untouched so
  validation reports them), using fixed loops over parsed JSON without
  exceptions; for `allow_empty` profiles emit no mutation helper unless
  needed (profile validator handles relaxation).
- Production manifest `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
  becomes `# production_descriptors 2` with header
  `# owner<TAB>schema<TAB>version<TAB>profile<TAB>header<TAB>validator_symbol<TAB>normalizer_symbol<TAB>nodes<TAB>fields<TAB>required<TAB>sha256`
  (normalizer `-` when absent), deterministic sorted rows; drift gate and
  tests updated for v2 while keeping test-support manifest
  `tools/json-contracts/generated/json_schema_descriptors.tsv` unchanged.
- Generator validates all profiles before writing; any invalid profile/path/
  schema leaves both test and production outputs untouched; deterministic
  bytes with no timestamps/paths.

### D3. Production loader integration and structured diagnostics

- **Strict/atomic parsers** (`ObserveConfig`, `ProbeConfig`,
  `MetricsBridgeConfig`, recorder daemon config, `load_suite_manifest`,
  `load_application_settings`) keep full validation and existing failure
  behavior; ensure return is consumed (no ignored calls).
- **Best-effort settings loaders** (`logging`, `metrics`, `tracing`, `chrono`,
  `supervision`): validate parsed document with generated `partial` validator
  (at the point where `merge_document`/`from_json` previously ignored the
  full validator). On failure:
  - do not discard the result; add a bounded structured diagnostic through
    the existing `SettingsDiagnostics` mechanism with source, canonical
    `failure.path` and message including keyword (e.g. existing helper
    `add_diagnostic(settings/out, source, failure.path, "schema: " +
    failure.keyword)`); avoid duplicating an identical path/keyword message
    already emitted by legacy per-field checks;
  - preserve existing legacy best-effort projection/diagnostics for valid
    fields and partial documents; acceptance of previously accepted
    documents and existing error/diagnostic texts remain unchanged where
    tests assert them.
  - `supervision_settings.cpp::from_json` uses partial validation before its
    staged copy/return (wrong-type behavior unchanged; partial missing
    fields do not reject); `merge_document` records structured diagnostics.
- **Suite manifest normalization:** `suite_manifest.cpp` and
  `manifest_accessor.cpp` call generated
  `normalize_suite_manifest_full(json)` (declared lowercase paths) before
  `validate_suite_manifest`; remove local lowercase-loop helpers and the
  redundant shape pre-check where validation already yields identical
  accept/reject; `manifest_accessor` uses the same generated helper instead of
  its own `normalize_*` functions.
- **Recorder manifest exception:** `RecorderConfig::from_json` calls generated
  `validate_recorder_config_manifest` (allow-empty `session_root` profile)
  instead of the hand-coded `empty_session_root`/`minLength` branch;
  `load_recorder_daemon_config` continues to call full
  `validate_recorder_config`. Behavior identical (manifest accepts empty
  session_root, daemon rejects it).
- Validators remain inline generated non-throwing code; `ValidationFailure`
  path/keyword fixed buffers; no schema-file/Python runtime dependency; no
  public headers changed; generated production headers still included only by
  owner parser `.cpp` and coverage-excluded as generated (coverage exclusion
  entries already cover `src/*/generated` and `tools/*/src/generated`).

### D4. Partial field coverage, probes and parity

- `quality/json-schema-field-coverage.tsv`: add `parser-partial` direction
  rows for every property path of all 11 config schemas (same strict schema/
  path/probe rules; `parser-partial` required for config schemas, existing
  `emitter`/`parser` requirements preserved); probe ids reference new partial
  probes for each config schema in
  `tests/contracts/fixtures/field-coverage-probes.tsv` and new partial
  fixture documents under `tests/contracts/fixtures/field-coverage/`
  (`<schema>_parse_partial.json`). Exact row/path/probe counts measured and
  recorded in ADR 0111.
- Conformance probes: emitter probes unchanged; parser probes cover full and
  partial directions; partial probe fixtures omit required fields but include
  valid optional fields and are validated through generated partial
  validators; invalid partial variants test type/bounds/enum rejection.
- Parity corpus: add partial-mode and normalization/allow-empty fixtures
  under `tests/contracts/fixtures/parity/` with manifest expectations; Python
  engine and generated C++ full/partial/profile validators + generated
  normalizers agree on accept/reject/path/keyword. `cmake/json_schema_engine.py`
  may expose profile helper functions only for test/gate parity (no runtime
  use by production).
- Extend `check_json_schema_field_coverage.py` to require/validate
  `parser-partial` coverage and the new probe/fixture registry entries;
  update its fixture tests for missing partial row/probe/fixture and stale
  paths.

### D5. Static enforcement gate and integration

`cmake/check_json_schema_enforcement.py --root DIR [--registry PATH]
[--profiles PATH] [--probes PATH] [--report]` (exit 0 clean / 1 violation / 2
usage/read error):

1. Validate `quality/json-schema-profiles.tsv` strict schema/paths per D1
   (via shared schema/profile helpers in `cmake/json_schema_engine.py`) and
   presence of generated profile validator symbols in owner private headers
   and production manifest v2.
2. Scan owner production parser sources (catalog-driven owner `.cpp` parser
   files, excluding generated headers/tests): require every config schema's
   owner parser references its generated full/profile validator (full/partial/
   manifest as applicable); reject calls whose bool return is discarded:
   `static_cast<void>(...validate_...)`, `(void)...validate_...`, bare
   `validate_...(args);` statements, assignment to unused/discarded targets;
   require failure branches use `failure.path`/`failure.keyword` or return
   existing error paths.
3. For every profile with `lowercase`/`allow_empty` declarations: require
   generated normalizer/profile symbol is referenced in owner parser sources;
   reject legacy hand-coded helper names/patterns for those paths (e.g.
   `normalize_manifest_dependency_states`, `normalize_dependency_state`,
   `empty_session_root` special-case) anywhere in production parser TUs.
4. Verify `quality/json-schema-field-coverage.tsv` has `parser-partial` rows/
   probes for all config schemas and profile/manifest coverage is consistent.
5. `--report` prints profiles, config schemas, owner parser files, validators
   checked, normalizers checked and failures; fixture test
   `tests/quality/json_schema_enforcement_gate_test.py` exercises valid tree,
   ignored-result variants, missing validator call, missing normalizer,
   legacy helper regression, bad profile paths and partial-coverage gaps.

### D6. Traceability, rules, ADR and docs

- New capability `quality/json-schema-enforcement` (5 requirements, 23
  scenarios); `quality/traceability.tsv` row listing existing/new test ids
  (enforcement gate/selftest, generated/field-coverage/compatibility gate
  tests, conformance targets, config/parser suites); risk row `standard`,
  floor `100.0` (23/23 bound); scenario map/floors update at closeout per ADR
  0099.
- Rule 8.7 extended (or adjacent 8.8) requiring explicit profiles for partial
  documents, consumed validation results, structured diagnostics, generated
  normalizers instead of parser special cases, and `parser-partial` coverage;
  AGENTS pointer; new `docs/agents/json-schema-enforcement.md` (profile
  registry, generated functions, loader diagnostics mapping, normalizer
  workflow, coverage/gate rules, review checklist); update
  `json-schema-production-validation.md`, `json-schema-conformance.md`,
  `json-schemas.md`, `platform-contracts.md`, `quality-gates.md`,
  `architecture.md`, `observe.md`, `exec-manifest.md`, `CHANGELOG.md`,
  glossaries, generated facts/overview, Russian `.doc` and append-only
  amendments.
- ADR **0111** (`0111-json-schema-enforcement.md`, Accepted, 2026-12-26)
  recording profiles/normalizers, diagnostics mapping, ignored-result/legacy-
  helper removal, partial coverage, rejected alternatives (keep discarded
  validation, duplicate schemas for partial documents, generated emitters,
  runtime schema loading, ad-hoc parser exceptions) and verification.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, capabilities 228 -> **229**,
  requirements 1 833 -> **1 838**, scenarios 5 517 -> **5 540**, ADRs 109 ->
  **110**, archived changes 401 -> **402**; contracts 13; schemas 15.
