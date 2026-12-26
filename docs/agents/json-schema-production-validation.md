# JSON schema production validation

This page describes the production schema-validation workflow established by
ADR 0110. It complements `docs/agents/json-schema-conformance.md` (generated
test descriptors, parity corpus, conformance probes) and
`docs/agents/json-schemas.md` (catalog, examples, compatibility), and extends
rule 8.7 in `docs/agents/architecture-rules.md`.

## Generated owner layout

`cmake/generate_json_schema_contracts.py --root . --write` emits, alongside
the test-support descriptor header/manifest:

| Owner | Header | Schemas |
|---|---|---|
| `exec` | `src/exec/generated/json_schema_validation.hpp` | `suite-manifest`, `metrics-bridge-config`, `recorder-config` |
| `logging` | `src/logging/generated/json_schema_validation.hpp` | `logging-config` |
| `metrics` | `src/metrics/generated/json_schema_validation.hpp` | `metrics-config` |
| `tracing` | `src/tracing/generated/json_schema_validation.hpp` | `tracing-config` |
| `recorder` | `src/recorder/generated/json_schema_validation.hpp` | `recorder-config` mirror for `recd.json` |
| `chrono` | `src/chrono/generated/json_schema_validation.hpp` | `chrono-config` |
| `app` | `src/app/generated/json_schema_validation.hpp` | `supervision-config`, `application-config` |
| `tools/nexigen-observe` | `tools/nexigen-observe/src/generated/json_schema_validation.hpp` | `observe-config` |
| `tools/nexigen-probe` | `tools/nexigen-probe/src/generated/json_schema_validation.hpp` | `probe-config` |

Each header is private (`src/` or tool-local, never under `include/nexigen/`,
never installed, no CMake target or link edge), includes only
`<nlohmann/json.hpp>` and standard headers, and exposes one inline, bounded,
non-throwing function per schema:

```cpp
using ValidationFailure = ...::generated_json_schema::ValidationFailure;
[[nodiscard]] bool validate_<schema>(const nlohmann::json& value,
                                     ValidationFailure& failure) noexcept;
```

`ValidationFailure` holds bounded fixed `path` and `keyword` buffers with the
same deterministic first-failure order as `cmake/json_schema_engine.py` and
the test-support validator. `tools/json-contracts/generated/json_schema_production_descriptors.tsv`
(`# production_descriptors 1`) records owner/schema/version/header/symbol/
node/field/required/sha256 rows; generation writes nothing if any schema,
keyword, metadata or local ref is invalid. `check_json_contract_generated.py`
byte-compares and parity-checks all test-support and production outputs and
reports per-owner validator counts.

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
  supervision merge paths) evaluate their generated validator without
  short-circuiting their legacy per-field diagnostics: the legacy sanitizer
  and diagnostics remain authoritative for partial-profile acceptance and
  `InvalidArgument` results, while strict or committing parsers return their
  existing failure path immediately on validator failure.
- Validators are cold-path only: no schema file reads, no Python, no runtime
  schema objects, no allocation-heavy hot-path involvement.

## Field-coverage manifest and probes

- `quality/json-schema-field-coverage.tsv` (`# field_coverage 1`,
  `# schema<TAB>path<TAB>direction<TAB>probe`) lists every property path of all
  15 registered schemas reachable through `properties`, `items` (`[]`),
  `prefixItems` (`[n]`), local `$ref` and union branches (titled branch
  prefixes). Config schemas (11) require both `emitter` and `parser` rows;
  outbound schemas require `emitter`.
- `tests/contracts/fixtures/field-coverage-probes.tsv`
  (`# coverage_probes 1`, probe/schema/direction/test_target/fixture) registers
  each probe id once; full fixture document arrays live under
  `tests/contracts/fixtures/field-coverage/`.
- `cmake/check_json_schema_field_coverage.py --root . --report` shares
  traversal with `cmake/json_schema_engine.py`, rejects missing/stale/duplicate/
  malformed rows, unknown or mismatched/unused probes, missing mandatory
  directions, and reports per-schema path/row counts. Fixture scenarios live in
  `tests/quality/json_schema_field_coverage_gate_test.py`.
- Both conformance tests read the manifest and probe registry, validate each
  probe fixture through the generated descriptors, execute parser probes on
  real loaders, and fail when a probe implementation is missing or a covered
  path is absent from its fixture. The gate runs in
  `cmake/quality_gate_runner.py` and both Python branches of
  `tests/CMakeLists.txt` (`nexigen_json_schema_field_coverage_gate`,
  `nexigen_json_schema_field_coverage_gate_selftest`, skip-return-77 fallback).

## Regeneration and compatibility workflow

1. Change the schema/example as described in `docs/agents/json-schemas.md`,
   including version/ADR rules for breaking changes.
2. Run `python3 cmake/generate_json_schema_contracts.py --root . --write`
   (never hand-edit generated headers/manifests).
3. Update `quality/json-schema-field-coverage.tsv` and the probe registry/
   fixtures for any added/renamed/removed property; keep config schemas
   covered in both emitter and parser directions.
4. Run `python3 cmake/check_json_schema_compatibility.py --root . --report`,
   `python3 cmake/check_json_contract_generated.py --root . --report`,
   `python3 cmake/check_json_schema_field_coverage.py --root . --report`,
   the gate fixture tests, Python engine test and both conformance CTests.
5. Keep production parser behavior and diagnostics unchanged; update traceability,
   scenario map/floors, ADR 0110 and related docs.

## Review checklist

- [ ] Every registered `config` schema has a private owner generated header
      and its owning parser calls the generated validator before projection.
- [ ] No generated production header is under `include/nexigen/`, installed,
      linked as a separate target, or included by a non-owning module/tool.
- [ ] Generated test and production outputs are fresh; manifest owner/header/
      symbol/count/sha256 rows match the catalog.
- [ ] Every schema property path is in the coverage manifest with required
      directions; probe ids resolve to the registry and conformance fixtures.
- [ ] Existing config/parser suites, conformance parity corpus and
      compatibility gates are green; no acceptance/default/diagnostic change.
- [ ] Rule 8.7/AGENTS, ADR 0110, `docs/agents/json-schema-*.md`,
      architecture/observe/exec/quality-gate docs, glossaries and generated
      facts are current; `scripts/run-quality-gates.sh` passes.
