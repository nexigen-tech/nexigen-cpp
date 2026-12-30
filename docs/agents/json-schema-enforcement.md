# JSON schema enforcement

This page documents the completed schema-first enforcement model established by
ADR 0111, extended with the versioned profile contract by ADR 0123 and paired
compiled owner outputs by ADR 0126. It complements `docs/agents/json-schema-production-validation.md`
(private generated validators and field coverage), `docs/agents/json-schema-conformance.md`
(descriptor parity and conformance probes) and `docs/agents/json-schemas.md`
(catalog, examples and compatibility). Rule 8.7 in
`docs/agents/architecture-rules.md` makes these rules part of platform contract
governance.

## Profile registry

`quality/json-schema-profiles.tsv` is the strict declarative profile registry:

```tsv
# schema_profiles 1
# schema	profile	required	allow_empty	lowercase
logging-config	partial	relaxed	-	-
...
suite-manifest	full	enforced	-	apps[].startup_configs[].dependencies[].state
recorder-config	manifest	enforced	session_root	-
```

- First non-empty line is `# schema_profiles N` for any positive N; the
  current file is version 1, and the header is exact. The file is the
  versioned `json-schema-profiles` platform contract (owner
  `tools/nexigen-observe`, source `quality/json-schema-profiles.tsv`, marker
  `schema_profiles N`, accepted ADR) synchronized with its registry row.
- Every `config` schema in `quality/json-schemas.tsv` has a `partial` row with
  `required=relaxed`; profile names are `full`, `partial` or `manifest`.
- `required` is `enforced` or `relaxed`.
- `allow_empty` and `lowercase` are `-` or comma-separated canonical property
  paths (dotted properties, `[]` array traversal, union branch titles) that
  resolve through schema properties to string-valued nodes. `allow_empty`
  relaxes `minLength` to zero for that profile only; `lowercase` paths get a
  generated in-place normalizer.
- Any unknown schema/profile/token/path, duplicate row or missing config
  `partial` row fails generation and both enforcement gates before outputs are
  rewritten.
- Any semantic row change (`required`, `allow_empty`, `lowercase`, added or
  removed row) requires a higher `# schema_profiles N`, a matching higher
  contract-row version/marker and a new accepted ADR naming
  `platform-contracts` and `json-schema-profiles`. Version decreases, row
  removals, marker drift and malformed headers fail closed.

## Generated validators and normalizers

`cmake/generate_json_schema_contracts.py` emits paired private owner outputs:
declaration-only `src/<owner>/generated/json_schema_validation.hpp` headers declaring the
symbols below (shared-runtime include/alias plus schema markers) and sibling
compiled `src/<owner>/generated/json_schema_validation.cpp` units owning the `constexpr`
descriptor tables and out-of-line definitions calling
`nexigen::core::json_schema::validate_descriptor` and
`normalize_lowercase_path` (the engine lives once in `src/core/json_field.cpp`,
ADR 0123; paired outputs and two-tier 800/8 000 ceilings are ADR 0126; the
generator is a thin facade over bounded private model/compiler/render/guard
`json_contract_*` modules, ADR 0127). Beside
the existing full
`validate_<schema>(const nlohmann::json&, ValidationFailure&) noexcept`:

- `validate_<schema>_<profile>(const nlohmann::json&, ValidationFailure&) noexcept`
  for every profile row. A relaxed profile ignores `required` checks
  recursively while enforcing types, enums/consts, bounds, lengths, patterns,
  arrays, `additionalProperties` and branches identically to the full
  validator. A profile with `allow_empty` uses a generated descriptor view
  whose declared paths have `minLength` relaxed.
- `normalize_<schema>_<profile>(nlohmann::json&) noexcept` for every profile
  with `lowercase` paths. It lowercases only string values at the declared
  paths (missing/wrong-typed nodes remain for validation to report) using
  bounded fixed loops without exceptions or allocations.

`tools/json-contracts/generated/json_schema_production_descriptors.tsv`
(`# production_descriptors 3`) carries one deterministic row per
schema/profile with owner, schema, version, profile, header, source, validator
symbol, optional normalizer symbol (`-`), nodes/fields/required counts and
SHA-256. Generated headers/units remain private, owner-local and
build-tree-only; they are never installed or included across modules. The
enforcement gate verifies declarations in the header and definitions in the
compiled unit for every row.

## Loader integration and diagnostics

- **Strict/atomic parsers** (`ObserveConfig`, probe config,
  `MetricsBridgeConfig`, recorder daemon `recd.json`, strict suite-manifest
  load and application settings) keep full validation and existing
  failure/error codes; every generated validator return is inspected.
- **Best-effort settings loaders** (`logging`, `metrics`, `tracing`, `chrono`,
  `supervision`) call the generated `partial` validator before projection.
  On failure they record a bounded structured diagnostic through the existing
  `SettingsDiagnostics` stream with source, `failure.path` and
  `"schema: " + failure.keyword`, unless a legacy per-field diagnostic already
  names the same path (no duplicate for one path/keyword). Existing per-field
  diagnostics, partial acceptance, defaults, merge order and redaction stay
  unchanged.
- **Suite manifest** normalizes dependency `state` with the generated
  `normalize_suite_manifest_full` helper before validation in
  `suite_manifest.cpp` and `manifest_accessor.cpp`; no local lowercase loops
  remain. `SuiteManifest::from_json` validates with the generated partial
  profile; strict file loading still enforces full validation.
- **Recorder manifest context** uses the generated `manifest` profile
  (`validate_recorder_config_manifest`) in `RecorderConfig::from_json`, which
  accepts an empty `session_root` so `SuiteManifest` can derive the per-suite
  default; the recorder daemon keeps full `validate_recorder_config` and still
  rejects empty `session_root`.

## Coverage and enforcement gates

- `quality/json-schema-field-coverage.tsv` requires `emitter`, `parser` and
  `parser-partial` rows for every property path of all 24 config schemas
  (outbound schemas remain `emitter`); `tests/contracts/fixtures/field-coverage-probes.tsv`
  registers partial fixtures `<schema>_parse_partial.json` validated through
  generated partial validators in both conformance targets.
- Shared parity fixtures under `tests/contracts/fixtures/parity/` exercise
  full, partial, manifest and lowercase-normalization modes in Python
  (`cmake/json_schema_engine.py`) and C++ (generated validators/normalizers).
- `cmake/check_json_schema_enforcement.py --root . [--registry PATH]
  [--profiles PATH] [--probes PATH] [--baseline PATH] [--git-ref REF]
  [--report]` validates the profile registry against schemas and generated
  outputs, synchronizes the `json-schema-profiles` platform-contract
  version/source/marker/accepted ADR, compares canonical semantic profile rows
  against the baseline (default `git show HEAD:quality/json-schema-profiles.tsv`;
  absent git baseline skips, explicit unreadable/malformed exits 2), scans
  owner production parser TUs for consumed validator results and structured
  failure fields, requires declared normalizers/profile validators, rejects
  legacy hand-coded normalization or allow-empty helpers, and checks
  `parser-partial` coverage/probes/fixtures. It exits 0 clean, 1 violation,
  2 usage/read error and runs in `cmake/quality_gate_runner.py` plus both
  Python CTest branches; `--report` includes profile version/contract/baseline
  sync.

## Adding a profile or normalizer

1. Add the schema property and generated validator path first (regenerate with
   `python3 cmake/generate_json_schema_contracts.py --root . --write`).
2. Add the profile row to `quality/json-schema-profiles.tsv`, bump
   `# schema_profiles N` for any semantic change and update the
   `json-schema-profiles` platform-contract row version/marker with a new
   accepted ADR, then cover the generated validator/normalizer in parity
   fixtures and loader tests.
3. Add `parser-partial` manifest rows, probe registry row and fixture for any
   new property; update the probe fixture with valid partial documents that
   omit required fields and cover all paths.
4. Update `quality/traceability.tsv`, `quality/traceability-risk.tsv`,
   `quality/scenario-map.tsv`/floors, ADR 0111 and related docs/glossaries;
   run `python3 cmake/check_json_schema_enforcement.py --root . --report`,
   the JSON schema gates/tests, `scripts/run-quality-gates.sh` and the
   canonical verification ladder.

## Review checklist

- [ ] Every config schema has a declared `partial` profile and every modified
      loader consumes the generated result (no `static_cast<void>`, `(void)`
      cast, bare call or unused assignment).
- [ ] Best-effort loaders record bounded `failure.path`/`failure.keyword`
      diagnostics without duplicating an existing legacy diagnostic at the same
      path; strict loaders preserve their error paths.
- [ ] Declared lowercase/allow-empty paths have generated normalizers/profile
      validators called by the owner parser; no hand-coded normalization loops
      or recorder empty-`session_root` special cases remain.
- [ ] `quality/json-schema-field-coverage.tsv` has `parser-partial` coverage
      for every config property with registered probes and valid fixtures.
- [ ] Generated production manifest is `# production_descriptors 3` with
      deterministic header/source/validator/normalizer rows; headers are
      declaration-only and compiled units carry tables/definitions with no
      inline engine copy (headers ≤800 lines, units ≤8 000 lines,
      `production_engine_copies=0`); profile registry is synchronized with its
      `json-schema-profiles` platform-contract row and baseline ratchet; no
      public headers, modules, schemas or behavior changed (`source_cpp` 276 =
      shared core runtime + eight generated `src/` units + two COM backend
      units).
- [ ] Rule 8.7/AGENTS, ADR 0111/0126, `docs/agents/json-schema-enforcement.md`,
      related docs/glossaries, facts and scenario floors are current;
      `scripts/run-quality-gates.sh` and the CI/coverage/matrix ladder pass.
