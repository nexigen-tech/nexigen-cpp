# JSON schema production validation

This page describes the production schema-validation workflow established by
ADR 0110, completed by ADR 0111, consolidated by ADR 0123, compiled as
paired owner outputs by ADR 0126 and decomposed into bounded private
generator modules by ADR 0127 (`json_contract_model.py` 190,
`json_contract_compiler.py` 428, `json_contract_render.py` 515,
`json_contract_guard.py` 439, facade 111 lines; helper <=600/facade <=200). It complements
`docs/agents/json-schema-conformance.md` (generated test descriptors, parity
corpus, conformance probes), `docs/agents/json-schemas.md` (catalog, examples,
compatibility) and `docs/agents/json-schema-enforcement.md` (profile registry,
generated profile validators/normalizers and the enforcement gate), and
extends rule 8.7 in `docs/agents/architecture-rules.md`.

## Generated owner layout

`cmake/generate_json_schema_contracts.py --root . --write` emits, alongside
the test-support descriptor header/manifest:

| Owner | Header | Schemas |
|---|---|---|
| `exec` | `src/exec/generated/json_schema_validation.hpp` | `suite-manifest`, `metrics-bridge-config`, `recorder-config` |
| `com` | `src/com/generated/json_schema_validation.hpp` | `telemetry-spool-config` |
| `logging` | `src/logging/generated/json_schema_validation.hpp` | `logging-config` |
| `metrics` | `src/metrics/generated/json_schema_validation.hpp` | `metrics-config`, `metric-provider-config`, `metric-daemon-config`, `iceoryx2-metric-sink-config` |
| `tracing` | `src/tracing/generated/json_schema_validation.hpp` | `tracer-provider-config`, `trace-daemon-config`, `iceoryx2-trace-sink-config`, `tracing-config` |
| `recorder` | `src/recorder/generated/json_schema_validation.hpp` | `recorder-config` mirror for `recd.json` |
| `chrono` | `src/chrono/generated/json_schema_validation.hpp` | `chrono-config` |
| `app` | `src/app/generated/json_schema_validation.hpp` | `supervision-config`, `application-config` |
| `tools/nexigen-observe` | `tools/nexigen-observe/src/generated/json_schema_validation.hpp` | `observe-config` |
| `tools/nexigen-probe` | `tools/nexigen-probe/src/generated/json_schema_validation.hpp` | `probe-config` |

Each of the ten headers (nine owner targets plus the recorder mirror) is
private (`src/` or tool-local, never under `include/nexigen/`, never installed,
no CMake target or link edge) and paired with a sibling compiled
`src/<owner>/generated/json_schema_validation.cpp` unit in the same directory. Since
ADR 0123 the validation engine is one hand-written private runtime declared in
existing `include/nexigen/core/json_field.hpp`
(`nexigen::core::detail::json_schema`) and compiled once in
`src/core/json_field.cpp` (linked through the existing `nexigen_core`
archive). Since ADR 0126 the declaration-only header includes
`<nexigen/core/json_field.hpp>`, aliases `ValidationFailure` to the shared
runtime type, keeps per-schema markers and declares every validator/normalizer:

```cpp
using ValidationFailure =
    ::nexigen::core::detail::json_schema::ValidationFailure;
[[nodiscard]] bool validate_<schema>(const nlohmann::json& value,
                                     ValidationFailure& failure) noexcept;
```

The compiled unit includes `"json_schema_validation.hpp"`, owns the `constexpr`
descriptor tables in its owner `detail` namespace (retaining `// fields:`,
`// property:`, `// node:` and `// profile:` markers) and defines every
`validate_*`/`normalize_*` out of line, delegating to
`detail::validate_descriptor(...)` or `detail::normalize_lowercase_path(...)`.
Generated headers contain no tables, `constexpr`, `namespace detail`, function
bodies or engine tokens; neither output may contain `validate_node(`,
`PathBuffer`, `struct ValidationFailure {`, `struct SchemaDescriptor {`,
`struct NodeDescriptor {`, `inline bool validate_descriptor(` or
`kMaxRefDepth`. Measured paired lines are 390 declaration-header lines
(ceiling 800, replacing the old 6 000 combined header ceiling) plus 5 426
compiled-unit lines (ceiling 8 000), 5 816 combined (`engine_copies=0`); ADR
0126 records per-owner counts (app 33/214, chrono 42/542, com 24/134,
exec 53/1304, logging 60/1109, metrics 51/487, recorder 28/421, tracing
51/495, observe 24/332, probe 24/388).

`ValidationFailure` holds bounded fixed `path` and `keyword` buffers with the
same deterministic first-failure order as `cmake/json_schema_engine.py` and
the test-support validator. ADR 0111 extends each header with declared profile
validators `validate_<schema>_<profile>(...)` (recursive required relaxation
or allow-empty descriptor views from `quality/json-schema-profiles.tsv`) and
generated lowercase normalizers `normalize_<schema>_<profile>(json&) noexcept`;
their definitions and profile descriptor tables live in the paired unit.
`tools/json-contracts/generated/json_schema_production_descriptors.tsv`
(`# production_descriptors 3`) records one row per schema/profile with
owner/schema/version/profile/header/source/validator_symbol/normalizer_symbol/
nodes/fields/required/sha256 (12 columns); generation writes nothing if any
schema, keyword, metadata, local ref or profile declaration is invalid.
`check_json_contract_generated.py` byte-compares and parity-checks all
test-support and production paired outputs, enforces the shared include/alias,
declaration/definition, table/body and two-tier line-ceiling guards, and
reports per-owner validator/profile/normalizer counts, `header=`/`source=`
paths plus `production_runtime=nexigen/core/json_field.hpp;
production_engine_copies=0; production_header_lines=390;
production_unit_lines=5426; production_lines=5816` (28 schemas / 24 config,
24 production validators, 26 profiles, 1 normalizer, 9 owner targets / 10
pairs). `quality/json-schema-profiles.tsv` is the versioned
`json-schema-profiles` platform contract synchronized with the enforcement
gate's baseline-aware profile ratchet (ADR 0123).

## Parser integration rules

- Include only the owning module/tool's private generated header from its
  parser `.cpp`; never include another module's `generated/` header, never
  include `tools/json-contracts/` from production code.
- Validate the raw parsed document before projection, default merge and
  cross-field/semantic validation. Never replace existing semantic checks.
- Preserve exact acceptance/rejection behavior, defaults, redaction, error
  codes and diagnostics; lenient schemas (`additionalProperties: true`) accept
  unknown keys as before, and loaders that provide best-effort partial results
  keep that diagnostics/projection behavior.
- `ObserveConfig` and probe config run strict validation before staged
  projection; exec manifest/bridge/recorder section parsing keeps lenient
  unknown-key behavior; logging/metrics/tracing/chrono/supervision/application
  loaders validate before constructing settings; `RecorderDaemonConfig`
  (`recd.json`) validates through `src/recorder/generated/`.
- Best-effort settings loaders (`logging`, `metrics`, `tracing`, `chrono` and
  supervision merge paths) call the generated `partial` profile validator; on
  failure they record a bounded structured diagnostic with source,
  `failure.path` and `"schema: " + failure.keyword` through the existing
  `SettingsDiagnostics` stream (no duplicate when a legacy per-field
  diagnostic already names the same path), while legacy per-field diagnostics,
  partial-profile acceptance and `InvalidArgument` results stay unchanged.
  No loader discards or casts away a validator return.
- Suite-manifest dependency-state normalization calls the generated
  `normalize_suite_manifest_full` helper before validation in
  `suite_manifest.cpp` and `manifest_accessor.cpp`; local lowercase loops are
  removed. `from_json` uses the generated partial profile when the legacy
  top-level envelope is present (retaining acceptance of partial documents
  that previously bypassed schema validation), while strict loading keeps full
  validation. `RecorderConfig::from_json` calls the generated `manifest` profile
  `validate_recorder_config_manifest` (accepting empty `session_root` for the
  per-suite default), while `load_recorder_daemon_config` keeps full
  `validate_recorder_config` and rejects empty `session_root`.
- Validators and normalizers are cold-path only: no schema file reads, no
  Python, no runtime schema objects, no allocation-heavy hot-path involvement;
  the shared runtime adds one compiled core unit and the paired
  `src/<owner>/generated/json_schema_validation.cpp` units add eight `src/` owner units
  (`source_cpp` 275 → 283; two tool-local units live in `tools/`); no public
  header, module, target, CLI, schema or public API changes (`public_headers`
  stays 500/553/53, 14 platform contracts) and each unit compiles in its
  existing owner target.

## Field-coverage manifest and probes

- `quality/json-schema-field-coverage.tsv` (`# field_coverage 1`,
  `# schema<TAB>path<TAB>direction<TAB>probe`) lists every property path of all
  28 registered schemas reachable through `properties`, `items` (`[]`),
  `prefixItems` (`[n]`), local `$ref` and union branches (titled branch
  prefixes). Config schemas (24) require `emitter`, `parser` and
  `parser-partial` rows (1 141 paths, 2 365 rows total); outbound schemas
  require `emitter`.
- `tests/contracts/fixtures/field-coverage-probes.tsv`
  (`# coverage_probes 1`, probe/schema/direction/test_target/fixture) registers
  each probe id once (76 probes, including 24 `parser-partial` probes with
  `<schema>_parse_partial.json` fixtures validated through generated partial
  validators); full fixture document arrays live under
  `tests/contracts/fixtures/field-coverage/`.
- `cmake/check_json_schema_field_coverage.py --root . --report` shares path
  traversal with `cmake/json_schema_engine.py`, rejects missing/stale/duplicate/
  malformed rows, unknown or mismatched/unused probes, missing probe fixture
  files, missing mandatory directions (including `parser-partial`), and
  reports per-schema path/row counts. Fixture scenarios live in
  `tests/quality/json_schema_field_coverage_gate_test.py`.
- `cmake/check_json_schema_enforcement.py --root . --report` validates the
  profile registry, profile-contract version/marker/ADR sync and baseline
  semantics (`--baseline`/`--git-ref`), manifest v3 source paths, declarations
  in headers plus definitions in units, consumed validator results, structured
  failure fields, generated normalizer calls, legacy special-case removal and
  `parser-partial` coverage; fixture scenarios live in
  `tests/quality/json_schema_enforcement_gate_test.py`.
  `tests/quality/json_schema_runtime_test.py` binds the 20 scenarios of
  capability `quality/json-schema-runtime` (shared runtime, compact paired
  outputs, guard negatives, profile contract and baselines), and
  the split `tests/quality/json_schema_compiled_data_test.py` (12 scenarios)
  and `tests/quality/json_schema_compiled_data_ownership_test.py` (8 scenarios,
  shared `json_schema_compiled_data_support.py`) bind the 20 scenarios of
  `quality/json-schema-compiled-data` (ADR 0126/0127). Both gates run in
  `cmake/quality_gate_runner.py` and both Python branches of
  `tests/CMakeLists.txt` (`nexigen_json_schema_field_coverage_gate` and
  `_selftest`, `nexigen_json_schema_enforcement_gate` and `_selftest`,
  `nexigen_json_schema_runtime_test`, `nexigen_json_schema_compiled_data_test`,
  `nexigen_json_schema_compiled_data_ownership_test`, skip-return-77 fallback).

## Regeneration and compatibility workflow

1. Change the schema/example as described in `docs/agents/json-schemas.md`,
   including version/ADR rules for breaking changes.
2. Run `python3 cmake/generate_json_schema_contracts.py --root . --write`
   (never hand-edit generated headers/manifests).
3. Update `quality/json-schema-field-coverage.tsv` and the probe registry/
   fixtures for any added/renamed/removed property; keep config schemas
   covered in emitter, parser and parser-partial directions.
4. Declare or adjust validation profiles/normalizers in
   `quality/json-schema-profiles.tsv` and keep loaders consuming the generated
   validators/normalizers.
5. Run `python3 cmake/check_json_schema_compatibility.py --root . --report`,
   `python3 cmake/check_json_contract_generated.py --root . --report`,
   `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
   `python3 cmake/check_json_schema_enforcement.py --root . --report`,
   the gate fixture tests, Python engine test, runtime test and conformance
   CTests.
6. Keep production parser behavior and diagnostics unchanged; update
   traceability, scenario map/floors, ADR 0110/0111/0123/0126 and related docs.

## Review checklist

- [ ] Every registered `config` schema has a private owner generated header;
      its owning parser calls a generated validator before projection and
      consumes the result (no discarded/cast return).
- [ ] Best-effort loaders call the declared `partial` profile and record
      bounded structured `failure.path`/`failure.keyword` diagnostics without
      duplicating same-path legacy diagnostics; generated normalizers/profile
      validators replace parser special cases.
- [ ] Declared profiles/normalizers are in `quality/json-schema-profiles.tsv`;
      `check_json_schema_enforcement.py --root . --report` passes.
- [ ] No generated production header or unit is under `include/nexigen/`,
      installed, linked as a separate target, or included by a non-owning
      module/tool; each `src/<owner>/generated/json_schema_validation.cpp` compiles in its
      existing owner target.
- [ ] Generated test and production paired outputs are fresh; manifest v3
      owner/header/source/symbol/count/sha256 rows match the catalog; every
      declaration header includes `<nexigen/core/json_field.hpp>`, aliases the
      shared runtime and carries no tables/definitions/engine tokens, while its
      compiled unit owns tables/definitions and no inline engine copy; report
      shows `production_engine_copies=0`, headers ≤800 and units ≤8 000 lines
      (390 + 5 426 = 5 816 measured).
- [ ] Every schema property path is in the coverage manifest with required
      directions; probe ids resolve to the registry and conformance fixtures.
- [ ] Existing config/parser suites, conformance parity corpus and
      compatibility gates are green; no acceptance/default/diagnostic change.
- [ ] Rule 8.7/AGENTS, ADR 0110/0123/0126, `docs/agents/json-schema-*.md`,
      architecture/observe/exec/quality-gate docs, glossaries and generated
      facts are current; `scripts/run-quality-gates.sh` passes.
