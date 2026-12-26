# Proposal

## Why

`json-schema-contracts` (ADR 0107) established the versioned catalog
`quality/json-schemas.tsv`, 11 draft 2020-12 schema files, 128 golden examples
and the compatibility gate `cmake/check_json_schema_compatibility.py`. The
schemas are still a parallel paper contract rather than an executable one:

- the Python gate embeds its own JSON Schema subset validator
  (`validate_instance` inside `check_json_schema_compatibility.py`, ~1.2k
  lines) with no shared implementation used by C++;
- production `to_json`/`from_json` code remains hand-written and is bound to
  schemas only through static golden examples loaded by tests
  (`tests/support/schema_example.hpp` does shape matching, not schema
  validation); a C++ emitter change can pass tests without touching the schema
  and drift silently;
- the existing `metrics-bridge-config` platform-contract row still points at
  the C++ header marker `struct MetricsBridgeConfig` instead of its schema
  file, so the same contract has two marker/source authorities;
- several external JSON documents (`chrono.json`, `supervision.json`,
  `application.json`, probe JSON config) remain outside the schema catalog.

To make schemas the single executable source of truth, add a deterministic
generator that turns registered schemas into build-tree-only C++ contract
descriptors, move validation into one shared Python/C++ subset engine, and add
test-only conformance targets that call real production emitters and parsers
and validate actual emitted documents through those descriptors. Production C++
keeps no runtime schema dependency, preserves `-fno-exceptions` and
`JSON_NOEXCEPTION=1`, and produces identical payloads/acceptance behavior.

Baseline on clean `HEAD 90f278f4` (after `json-schema-contracts` and
`coverage-debt-wave5`): 19 modules, 633 headers (580 public + 53 detail), 274
`src/` `.cpp`, 23 CLI tools, 226 capabilities, 1 823 requirements, 5 469
scenarios, 107 ADRs, 399 archived changes; `quality/scenario-map.tsv`
2 631 / 5 469 = 48.11 % (70 ratchet gates + 226 risk floors); 13 platform
contracts; 11 JSON schemas at `schemas_version 1` (32 valid / 48 invalid
example files, `migration_candidates=0`); host facts 71 v1; host metrics 87
v1.

## What Changes

- **Add schema-to-C++ generator `cmake/generate_json_schema_contracts.py`.**
  Build-free stdlib-only generator (`--root`, `--write`, `--check`) reads
  `quality/json-schemas.tsv` and every registered schema file and emits:
  - `tools/json-contracts/include/nexigen/tools/contracts/generated_json_schema_descriptors.hpp`
    — deterministic C++ descriptor tables for every schema/version: properties,
    types, required fields, `additionalProperties`, enums/const, unions,
    bounds, patterns, array items/caps and local `$ref`/`$defs` resolution;
  - `tools/json-contracts/generated/json_schema_descriptors.tsv` — inventory
    manifest (schema id, version, kind, node/field counts and content hash);
  - deterministic bytes (no timestamps/host paths), `--check` compares
    generated output against committed files and fails naming stale outputs;
  - rejects unsupported keywords, non-local refs, metadata drift and malformed
    schemas without partially rewriting outputs.
- **Extract one shared validation engine `cmake/json_schema_engine.py`.**
  Move catalog/schema metadata checks, supported-keyword validation, the
  JSON Schema subset instance validator and compatibility-diff helpers out of
  `cmake/check_json_schema_compatibility.py` into a shared stdlib-only module
  used by the compatibility gate, generator and fixture tests; no duplicated
  hand validator remains in the gate. C++ parity is provided by generated
  descriptors and the new test-only validator in `tools/json-contracts/`
  (bounded subset engine matching the Python engine's accept/reject decisions
  and failing paths on shared parity fixtures).
- **Add build-tree-only C++ conformance support `tools/json-contracts/`.**
  STATIC target `nexigen_json_contract_support` (namespace
  `nexigen::tools::contracts`), headers under
  `tools/json-contracts/include/nexigen/tools/contracts/`, sources under
  `tools/json-contracts/src/`; links only `nexigen_core` and
  `nlohmann_json::nlohmann_json`; no COM/metrics/exec/hub/observe dependency;
  never installed as `include/nexigen/` public headers, no module rank row,
  registered in rule 3.7 / layering review. Production modules do NOT include
  it; only tests link the support target.
- **Add test-only conformance tests that exercise real code.** Add
  `tests/contracts/json_schema_conformance_test.cpp`
  (`nexigen_json_schema_conformance_tests`, COM-free compatible config
  contracts) and `tools/nexigen-observe/tests/json_schema_conformance_test.cpp`
  (`nexigen_observe_json_schema_conformance_tests`, built when observe is
  enabled). Adapters call actual C++ emitters/parsers for every registered
  contract — ObserveEnvelope/errors, all 8 SSE events, HostSnapshot, observe
  UI preferences/config, suite manifest, logging/metrics/tracing/chrono/
  supervision/application settings, recorder/`recd.json`, metrics-bridge and
  probe configs — validate real emitted JSON through generated descriptors,
  verify strict parsers reject invalid examples and lenient parsers keep
  unknown fields where schema says `additionalProperties: true`, and report
  schema id, emitter/adapter and failing JSON path. Shared parity fixtures
  (`schemas/examples/parity/` or `tests/contracts/fixtures/`) prove Python and
  C++ engines agree.
- **Register four remaining external schemas.** Add `chrono-config`,
  `supervision-config`, `application-config` and `probe-config` (catalog
  11 -> 15 schemas: `config=11`, `http-json=1`, `snapshot-json=1`,
  `sse-events=1`, `ui-preferences=1`; exact example counts recorded in ADR
  0109) with schema files under `schemas/config/`, valid/invalid examples and
  conformance probes; derive schemas from current `to_json`/`from_json` code
  and emit tests using canonical fixtures.
- **Migrate legacy `metrics-bridge-config` contract row to schema source.**
  Bump catalog schema `metrics-bridge-config` 1 -> 2 and update schema file
  `x-nexigen-schema: "metrics-bridge-config@2"` with ADR 0109 (compatibility
  metadata migration; JSON payload remains v1-compatible); update
  `quality/platform-contracts.tsv` row `metrics-bridge-config` to version 2,
  source `schemas/config/metrics-bridge-config.schema.json`, marker
  `"x-nexigen-schema": "metrics-bridge-config@2"`, ADR
  `0109-json-schema-conformance.md` (per ADR 0104 version+new-ADR rule);
  contracts remain 13; `migration_candidates=0`.
- **Add drift gate and integrate.** Add
  `cmake/check_json_contract_generated.py` (`--root`, `--check`, `--report`;
  wraps generator check + manifest/descriptor parity + catalog coverage) and
  fixture test `tests/quality/json_contract_generated_gate_test.py`; register
  `nexigen_json_contract_generated_gate` and
  `nexigen_json_contract_generated_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_json_contract_generated` to
  `cmake/quality_gate_runner.py`; add a CMake regeneration target/documentation
  path without adding production target dependencies.
- **Spec, tests and traceability.** Add new capability
  `quality/json-schema-conformance` with 5 requirements and 24 scenarios; add
  `quality/traceability.tsv` row `quality/json-schema-conformance` (existing
  and new test ids) and `quality/traceability-risk.tsv` row (`standard`, floor
  `100.0`, 24/24 bound); regenerate scenario map and run
  `gen_scenario_map.py --update-floors` at closeout per ADR 0099.
- **Rules, ADR and docs.** Extend rule 8.7 wording (or add adjacent 8.8) so a
  registered JSON schema change requires regenerated descriptors, parity
  fixtures and a conformance probe in addition to version/ADR; add AGENTS
  pointer; add `docs/agents/json-schema-conformance.md` (generator/descriptor
  layout, supported subset parity, probe authoring, regeneration workflow,
  migration procedure, review checklist); add ADR **0109** (Accepted,
  2026-12-26) recording the generator/engine/conformance architecture, four
  new schemas, `metrics-bridge-config` migration, rejected alternatives
  (hand-written per-schema validators, production runtime schema dependency,
  codegen replacing `from_json` in this change, keeping static-only golden
  examples, one validation engine per language) and verification; update
  `docs/agents/json-schemas.md`, `platform-contracts.md`, `quality-gates.md`,
  `architecture.md`, `observe.md`, `exec-manifest.md`, `CHANGELOG.md`,
  generated facts/overviews, Russian `.doc`, `GLOSSARY.md`/`GLOSSARY_RUS.md`
  and append-only amendments.
- **No payload or runtime change:** no existing JSON field/default/route/event/
  parser acceptance changes, no new public header/target/CLI/module, no
  production schema dependency, no threshold/floor lowering.

## Capabilities

### New Capabilities

- `quality/json-schema-conformance`: generated C++ schema descriptors and
  inventory manifest, shared Python/C++ validation engine parity, real
  emitter/parser conformance targets, four remaining config schemas,
  `metrics-bridge-config` platform-contract schema migration, drift gate,
  traceability and docs (5 requirements, 24 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** tooling/tests only; zero runtime effect
  (0 ns, 0 bytes); generated descriptors and validator live in a build-tree-
  only test support library; production binaries, headers and JSON behavior
  are unchanged. The generator/drift gate are cold Python; conformance tests
  run only in test builds and canonical matrix.
- **Tooling/code:** `cmake/generate_json_schema_contracts.py`,
  `cmake/json_schema_engine.py` (extracted from
  `check_json_schema_compatibility.py`), `cmake/check_json_contract_generated.py`,
  `tools/json-contracts/` (CMake target `nexigen_json_contract_support`,
  generated descriptor header/manifest, validator source), schema additions
  `schemas/config/{chrono,supervision,application,probe}-config.schema.json`
  and examples, `metrics-bridge-config` schema v2 metadata, conformance test
  targets/adapters, parity fixtures, two Python CTests, CTest conformance
  targets, `cmake/quality_gate_runner.py`, `quality/json-schemas.tsv`,
  `quality/platform-contracts.tsv` (row version 2/source marker),
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  scenario map and raised floors.
- **Specs/docs/records:** new `quality/json-schema-conformance` spec; ADR 0109
  + `docs/adr/README.md`; rule 8.7/8.8 + AGENTS pointer;
  `docs/agents/json-schema-conformance.md`; updates to
  `docs/agents/json-schemas.md`, `platform-contracts.md`, `quality-gates.md`,
  `architecture.md`, `observe.md`, `exec-manifest.md`, CHANGELOG,
  glossaries, generated facts/overview, Russian `.doc` and append-only
  amendments.
- **Gates:** `openspec validate json-schema-conformance --strict`;
  `openspec validate --specs --strict` (227/0 after archive);
  `openspec validate --archived --strict`;
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (15
  schemas, `migration_candidates=0`); `python3
  cmake/check_json_contract_generated.py --root . --report`;
  `python3 tests/quality/json_contract_generated_gate_test.py`;
  `python3 cmake/check_contract_compatibility.py --root . --report` (13
  contracts, `metrics-bridge-config` v2); `check_ratchet`, `gen_scenario_map
  --check`, `check_traceability`, `check_architecture_docs`, `check_docs_links`,
  `check_layering`, `check_public_surface`, `check_build_budget`,
  `scripts/run-quality-gates.sh`; targeted conformance/config/observe tests;
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both
  coverage tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 274; CLI tools 23; capabilities **226 -> 227**;
  requirements **1 823 -> 1 828**; scenarios **5 469 -> 5 493**; ADRs
  **107 -> 108**; archived changes **399 -> 400**; contracts remain **13**
  (one row migrated to v2); schemas 11 -> **15**; `source_cpp`/public surface/
  CLI unchanged.
