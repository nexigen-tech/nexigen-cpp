# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 90f278f4` (after
`json-schema-contracts` and `coverage-debt-wave5`): 19 modules, 633 headers
(580 public + 53 detail), 274 `src/` `.cpp`, 23 CLI tools, 226 capabilities,
1 823 requirements, 5 469 scenarios, 107 ADRs, 399 archived changes; scenario
map 2 631 / 5 469 = 48.11 % (70 ratchet gates + 226 risk floors); 13 platform
contracts; `quality/json-schemas.tsv` has 11 schemas at `schemas_version 1`
(32 valid / 48 invalid example files, `migration_candidates=0`); host facts
71 v1; host metrics 87 v1.

Existing JSON schema tooling:

- `cmake/check_json_schema_compatibility.py` (~1.2k lines) parses catalog,
  validates schema metadata/local refs/keyword subset, contains a built-in
  Python subset validator (`validate_instance`), validates golden examples,
  diffs schema changes against baseline and checks platform-contract sync;
- `quality/json-schemas.tsv` rows: observe-http-api, observe-sse-events,
  observe-host-snapshot, observe-ui-preferences, observe-config,
  metrics-bridge-config, suite-manifest, logging-config, metrics-config,
  tracing-config, recorder-config;
- `tests/support/schema_example.hpp` only compares golden JSON *shape* against
  emitted documents, not schema semantics; no C++ validator exists;
- `quality/platform-contracts.tsv` row `metrics-bridge-config` is still
  version 1, source `include/nexigen/exec/suite/metrics_bridge_config.hpp`,
  marker `struct MetricsBridgeConfig`, ADR 0104, while the catalog has
  `schemas/config/metrics-bridge-config.schema.json`;
- external JSON emit/parse sites inspected: observe model/http/sse/host/UI
  (`tools/nexigen-observe/...`), exec manifest and generated settings
  (`src/exec/control/execution_manager.cpp`,
  `src/exec/suite/suite_telemetry_profile.cpp`,
  `include/nexigen/exec/suite/*_config.hpp`), application settings
  (`logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
  `supervision.json`, `application.json`), recorder/config, metrics bridge
  section and probe config (`tools/nexigen-probe/src/probe_config_json.cpp`);
- tool-support precedent: `tools/host-facts/` and `tools/can-support/`
  (build-tree-only STATIC target, tool-local `include/nexigen/tools/...`,
  no installed headers, no rank row, rule 3.7), and the generated-assets
  pattern in `tools/nexigen-observe/CMakeLists.txt`.

## Goals / Non-Goals

**Goals:**

- Generate deterministic C++ descriptors and an inventory manifest from every
  registered JSON schema, and gate drift against the committed output.
- Share one validation engine specification between Python and C++ (identical
  accept/reject decisions and failing paths on parity fixtures), replacing
  the embedded gate validator with a shared module.
- Bind real C++ emitters and parsers to schemas through test-only conformance
  targets, closing the paper-contract drift gap without production schema
  dependencies.
- Add the four remaining config schemas and migrate `metrics-bridge-config`
  platform-contract row to schema-file source (v2).
- Keep HTTP/SSE/config payloads, parser strictness, public surface, layering,
  CLI and runtime hot paths unchanged.

**Non-Goals:**

- No replacement of hand-written `from_json`/`to_json` code with generated
  serializers/parsers in production in this change; no runtime schema library
  in `-fno-exceptions`/`JSON_NOEXCEPTION` binaries; no build-time dependency of
  production targets on Python or generated headers.
- No new public `include/nexigen/` headers or module/rank; no observing traces
  or L3 surfaces; no new JSON contract kinds beyond existing catalog kinds.
- No change to existing schema field sets, parser acceptance or diagnostic
  wording, no deprecation/removal, no lowering of thresholds/floors/budgets.
- No automatic migration of every JSON emitter to schema-first codegen; the
  conformance adapter layer is explicit and reviewable.

## Decisions

### D1. Generator and generated artifacts

`cmake/generate_json_schema_contracts.py --root DIR [--write|--check]
[--report]` (stdlib only, no compiler/build tree):

```
tools/json-contracts/
  CMakeLists.txt
  include/nexigen/tools/contracts/
    generated_json_schema_descriptors.hpp  # GENERATED, committed, drift-checked
    json_schema_validator.hpp        # bounded subset engine interface
  src/json_schema_validator.cpp
  generated/json_schema_descriptors.tsv  # GENERATED inventory manifest
```

- Generator loads catalog + schema files through the shared
  `cmake/json_schema_engine.py` metadata/validator helpers, validates all
  schema files first, and only writes outputs when the complete input is
  valid; on any error it writes nothing and exits non-zero naming schema,
  file, keyword/path.
- Descriptors are emitted as deterministic C++ constant tables in namespace
  `nexigen::tools::contracts`: schema id/version/kind, node table (kind,
  property name, required flag, `additionalProperties`, enum/const values,
  numeric/length/item bounds, string pattern, local `$ref` target resolution
  into `$defs`, union branches) with stable ordering by schema id and
  traversal order; no timestamps, paths or pointers; all string literals are
  fixed string views.
- Generated manifest `tools/json-contracts/generated/json_schema_descriptors.tsv`
  has `# json_descriptors 1`, header
  `# schema	version	kind	nodes	fields	required	examples_sha256` and one row
  per schema with a deterministic SHA-256 over the canonical schema file
  bytes plus normalized descriptor JSON. The drift gate checks manifest
  hashes/rows against current catalog/schemas and compares regenerated header
  bytes with the committed header, failing naming schema and stale path.
- Regeneration is explicit (`python3 cmake/generate_json_schema_contracts.py
  --root . --write`) and documented; no production target depends on the
  generator. `tests/CMakeLists.txt` or a maintainer command can verify
  `--check` in CI quality gates via `check_json_contract_generated.py`.

### D2. Shared Python/C++ validation engine and parity

- Extract from `check_json_schema_compatibility.py` into
  `cmake/json_schema_engine.py`:
  * catalog/schema metadata validation (`$schema`, `$id`, root object,
    `x-nexigen-schema`, allowed keywords, local `$ref` resolution, unknown
    `x-nexigen-*` rejection);
  * subset instance validator (`type`, `properties`, `required`,
    `additionalProperties` bool/object, `items`, `prefixItems`, `enum`,
    `const`, `oneOf`/`anyOf`/`allOf`, `$ref`, `minimum`/`maximum`,
    `minLength`/`maxLength`, `pattern`, `minItems`/`maxItems`, annotations);
  * compatibility diff helpers and example discovery.
  `check_json_schema_compatibility.py` imports this module; no local duplicate
  validator logic remains.
- C++ side `nexigen::tools::contracts` implements the same subset semantics
  over generated descriptors with `nlohmann::json` inputs (build-tree-only
  test support; `nlohmann_json::nlohmann_json` + `nexigen_core` only):
  returns `ValidationResult{ok, path, keyword}` with deterministic first-
  failure path rules matching Python.
- Shared parity fixture corpus `tests/contracts/fixtures/parity/*.json` (plus a
  small manifest mapping fixture -> schema and expected path/keyword) is read
  by both Python unit tests (`tests/quality/json_schema_engine_test.py`) and
  C++ `nexigen_json_schema_conformance_tests`; both must agree on accept/reject
  and failing path/keyword for every fixture. The schema files in `schemas/`
  remain the source; generated descriptors must match them (drift gate).
- Supported keyword subset is fixed and documented in
  `docs/agents/json-schema-conformance.md`; adding a keyword requires
  generator/Python/C++ engine support and parity fixtures in the same change.

### D3. C++ conformance references and build integration

- `tools/json-contracts/CMakeLists.txt` defines build-tree-only STATIC
  `nexigen_json_contract_support` (alias `nexigen::tools::contracts`), include
  directory `${CMAKE_CURRENT_SOURCE_DIR}/include`, links `nexigen_core` and
  `nlohmann_json::nlohmann_json`; added from top-level `CMakeLists.txt` before
  `tests/` when `NEXIGEN_BUILD_TESTS` (and independently of
  `NEXIGEN_BUILD_TOOLS`/COM). No install rules, no `include/nexigen/` public
  surface, no module rank row; rule 3.7 names it as build-tree-only test
  support.
- Shared conformance adapter contract (test-side): each registered schema id
  maps in a hand-written adapter table to:
  * one or more *emitters* returning actual production JSON documents
    (`ObserveEnvelope`/ApiError, each SSE event payload, `HostSnapshot`,
    UI preference profile, `ObserveConfig`, `SuiteManifest`, generated
    logging/metrics/tracing/chrono/supervision/application snapshots,
    `RecorderConfig`/`recd.json`, `MetricsBridgeConfig`, `ProbeConfig`);
  * strict/lenient *parser* probes invoking production `from_json`/loaders and
    asserting acceptance/rejection for schema-valid/invalid documents.
  Conformance targets:
  * `tests/contracts/json_schema_conformance_test.cpp` ->
    `nexigen_json_schema_conformance_tests` (built when tests enabled;
    COM-free compatible contracts: logging/metrics/tracing/recorder/
    suite/config surfaces that compile without COM; adapters for COM-only
    modules are conditionally compiled or placed in the observe/COM target);
  * `tools/nexigen-observe/tests/json_schema_conformance_test.cpp` ->
    `nexigen_observe_json_schema_conformance_tests` (built when
    `NEXIGEN_BUILD_OBSERVE`; observe API/SSE/snapshot/UI/config and probe
    config as available; exec/COM config adapters are covered by the
    COM-free-compatible conformance target built in both COM and COM-free
    configurations).
  Both link `nexigen_json_contract_support` + the owning production targets;
  conformance tests run only in test builds and are added to CTest with labels
  `contracts;json-schema`.
- Failure output includes schema id, emitter/parser adapter name, fixture or
  document kind, and failing JSON path/keyword; no conformance code is
  included in installed artifacts.

### D4. New schemas and legacy platform-contract migration

- Add catalog rows and schema files/examples (all version 1, status `stable`,
  owner as shown, new ADR 0109):
  * `chrono-config` (owner `chrono`, `schemas/config/chrono-config.schema.json`,
    consumers `chrono,exec`) — generated `chrono.json`;
  * `supervision-config` (owner `app`, `schemas/config/supervision-config.schema.json`,
    consumers `app,exec`) — generated `supervision.json`;
  * `application-config` (owner `app`, `schemas/config/application-config.schema.json`,
    consumers `app,exec`) — generated `application.json`;
  * `probe-config` (owner `tools/nexigen-probe`, `schemas/config/probe-config.schema.json`,
    consumers `probe`) — strict probe JSON config derived from `ProbeConfig`
    (required `config_version` const 1 as emitted/parsed today, strict
    top-level/source/placement keys, lenient nested source/ipc/offline/resource
    objects).
  Derive schemas from current writers/readers and canonical fixtures; strict
  `additionalProperties` matches current parser behavior; add valid/invalid
  examples and conformance probes. Catalog becomes 15 schemas
  (`config=11` plus the existing observe kinds); `schemas_version` stays 1
  (additive new rows).
- Migrate `metrics-bridge-config`:
  * catalog row `metrics-bridge-config` version 1 -> 2, `adr` ->
    `0109-json-schema-conformance.md`;
  * schema file `x-nexigen-schema` `metrics-bridge-config@1` ->
    `metrics-bridge-config@2` (document metadata version bump only; JSON
    object shape unchanged and compatible with v1);
  * `quality/platform-contracts.tsv` row `metrics-bridge-config` version 1 ->
    2, source `schemas/config/metrics-bridge-config.schema.json`, marker exact
    literal `"x-nexigen-schema": "metrics-bridge-config@2"`, ADR
    `0109-json-schema-conformance.md` (change of existing row follows ADR
    0104: higher version + new accepted ADR naming `platform-contracts` and
    `metrics-bridge-config`);
  * existing `json-schema-catalog` row remains version 1/source
    `quality/json-schemas.tsv`/marker `schemas_version 1`/ADR 0107; platform
    contract count remains 13, `migration_candidates=0`.
- ADR 0109 mentions `platform-contracts`, `json-schema-contracts` and all
  schema ids touched/added (`metrics-bridge-config`, `chrono-config`,
  `supervision-config`, `application-config`, `probe-config`) so catalog and
  platform-contract gates accept the rows.

### D5. Gate, tests, traceability, rules and docs

- `cmake/check_json_contract_generated.py --root [--report]`: invokes
  generator write/compare in check mode, validates generated manifest/header
  against catalog + schema files, checks descriptor field metadata against
  schema files and reports schema/descriptor/node/field counts; exit 0 clean /
  1 violation / 2 usage/read error. Fixture test
  `tests/quality/json_contract_generated_gate_test.py` covers deterministic
  regeneration, stale header/manifest, hand-edited descriptor, unknown
  keyword, non-local ref, metadata drift and valid tree; register
  `nexigen_json_contract_generated_gate` and
  `nexigen_json_contract_generated_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_json_contract_generated` to
  `cmake/quality_gate_runner.py`.
- Existing `check_json_schema_compatibility.py` continues to own catalog
  validation, example validation and baseline compatibility (using shared
  engine); add `schemas_version`/15-row/`migration_candidates=0` report
  expectations and examples for four new schemas; keep its fixture test green.
- Add capability `quality/json-schema-conformance` (5 requirements, 24
  scenarios) with `@scenario` annotations across
  `json_contract_generated_gate_test.py`, `json_schema_engine_test.py`,
  conformance tests, existing observe/config/schema tests; traceability row
  `quality/json-schema-conformance` listing existing/new test ids; risk row
  `standard`, floor `100.0`, measured 24/24; regenerate scenario map and run
  `--update-floors` at closeout per ADR 0099.
- Rule/ADR/docs: extend rule 8.7 (or add 8.8) to require generated descriptor
  freshness, Python/C++ parity fixtures and conformance probes for registered
  JSON schemas; add AGENTS pointer; add
  `docs/agents/json-schema-conformance.md`; add ADR **0109** (Accepted,
  2026-12-26) with generator/engine/conformance architecture, four new
  schemas, `metrics-bridge-config` migration, rejected alternatives
  (hand-written per-schema validators, production runtime schema dependency,
  replacing `from_json` with generated code in this wave, static-only golden
  examples, per-language duplicate validators) and verification; update
  `docs/agents/json-schemas.md`, `docs/agents/platform-contracts.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`, `docs/observe.md`,
  `docs/exec-manifest.md`, `CHANGELOG.md`, `GLOSSARY.md`/`GLOSSARY_RUS.md`,
  generated facts/overviews, Russian `.doc` and append-only amendments.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, capabilities 226 -> **227**,
  requirements 1 823 -> **1 828**, scenarios 5 469 -> **5 493**, ADRs 107 ->
  **108**, archived changes 399 -> **400**; contracts 13 (row version 2
  migrated); schemas 11 -> **15**.
