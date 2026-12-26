# ADR 0109: JSON schema conformance — generated C++ descriptors, shared validation engine and real-emitter probes

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `json-schema-conformance`
- **Specs:** `quality/json-schema-conformance`
- **Decision:** Make the registered JSON schemas executable against real C++
  emitters and parsers without adding a runtime schema dependency: generate
  deterministic build-tree-only C++ descriptors and an inventory manifest from
  `quality/json-schemas.tsv`, share one stdlib-only Python engine
  (`cmake/json_schema_engine.py`) between the compatibility gate, generator and
  tests, add the tool-test-only validator `tools/json-contracts/`
  (`nexigen_json_contract_support`), validate real emitted documents and
  strict/lenient parsers through conformance CTest targets, register
  `chrono-config`, `supervision-config`, `application-config` and
  `probe-config`, and migrate the `metrics-bridge-config` platform contract to
  schema-file source at version 2. This record names `platform-contracts`,
  `json-schema-contracts` and the schema ids `metrics-bridge-config`,
  `chrono-config`, `supervision-config`, `application-config` and
  `probe-config`.
- **Gates:** `openspec validate json-schema-conformance --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 tests/quality/json_contract_generated_gate_test.py`,
  `python3 tests/quality/json_schema_engine_test.py`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the sequential eight-cell test matrix.
- **Follows:** ADR 0099, ADR 0104, ADR 0107, ADR 0108

## Context

`json-schema-contracts` (ADR 0107) established `quality/json-schemas.tsv`,
11 schema files, golden examples and the compiler-free gate
`cmake/check_json_schema_compatibility.py`. The schemas remained a parallel
paper contract: the Python gate embedded a private subset validator, C++ had
no schema validator, production `to_json`/`from_json` code was bound to
schemas only through shape-matching examples, the legacy
`metrics-bridge-config` platform-contract row still pointed at a C++ header
marker, and `chrono.json`, `supervision.json`, `application.json` and probe
config were outside the catalog.

Baseline on clean `HEAD 90f278f4` (after `json-schema-contracts` and
`coverage-debt-wave5`): 19 modules, 633 headers (580 public + 53 detail), 274
`src/` `.cpp`, 23 CLI tools, 226 capabilities, 1 823 requirements, 5 469
scenarios, 107 ADRs, 399 archived changes; scenario map 2 631/5 469 = 48.11 %
(70 gates + 226 risk floors); 13 platform contracts; 11 JSON schemas at
`schemas_version 1` (32 valid / 48 invalid example files,
`migration_candidates=0`); host facts 71 v1; host metrics 87 v1.

## Decision

### D1. Generator and generated artifacts

`cmake/generate_json_schema_contracts.py` (`--root`, `--write`, `--check`,
`--report`; stdlib only) loads the catalog and every schema through the shared
engine, validates the complete input before writing, and emits deterministic
build-tree-only artifacts:

```
tools/json-contracts/
  CMakeLists.txt
  include/nexigen/tools/contracts/
    json_schema_validator.hpp
    generated_json_schema_descriptors.hpp
  src/json_schema_validator.cpp
  generated/json_schema_descriptors.tsv
```

The generated header contains schema descriptor tables in
`nexigen::tools::contracts`: schema id/version/kind, root node, nodes with
types, properties, required names, additionalProperties bool/schema, enum/const
literals, oneOf/anyOf/allOf and prefixItems node lists, items and `$ref` node
links, numeric/length/item bounds and pattern strings. The manifest starts
with `# json_descriptors 1`, header
`# schema	version	kind	nodes	fields	required	examples_sha256`, and one
row per schema sorted by id with a deterministic SHA-256 over canonical schema
file bytes plus normalized descriptor JSON. Output contains no timestamps or
host paths; `--check` compares committed bytes and names the stale schema and
file; malformed schemas, unsupported keywords or non-local refs write nothing.

### D2. Shared Python/C++ validation engine and parity

`cmake/json_schema_engine.py` owns catalog/schema metadata validation,
allowed-keyword/local-ref checks, the deterministic subset instance validator,
example discovery/validation, platform-contract sync and compatibility diff
helpers. `check_json_schema_compatibility.py` imports it and retains no local
validator. The C++ validator (`tools/json-contracts`) implements the same
subset over generated descriptors with `nlohmann::json`, returning
`ValidationResult{ok, path, keyword, message}` and matching the first-failure
path/keyword rules. Shared parity fixtures under
`tests/contracts/fixtures/parity/` are read by both
`tests/quality/json_schema_engine_test.py` and the conformance C++ target.

### D3. Tool-test-only conformance targets and adapters

`tools/json-contracts/CMakeLists.txt` defines build-tree-only STATIC
`nexigen_json_contract_support` (alias `nexigen::tools::contracts`) linking only
`nexigen_core` and `nlohmann_json::nlohmann_json`; no install rules, no public
`include/nexigen/` surface, no module rank row, rule 3.7 names it. It is added
before `tests/` when `NEXIGEN_BUILD_TESTS`. Conformance tests link it only:
`tests/contracts/json_schema_conformance_test.cpp`
(`nexigen_json_schema_conformance_tests`, COM-free compatible contracts,
parity fixtures and config emitters/parsers) and
`tools/nexigen-observe/tests/json_schema_conformance_test.cpp`
(`nexigen_observe_json_schema_conformance_tests`, observe envelopes/routes,
all eight SSE events, HostSnapshot, UI preference profile, ObserveConfig and
probe config as available; exec config adapters are covered by the
COM-free-compatible conformance target built in both COM and COM-free
configurations). Failures name schema id, emitter/parser adapter,
document/fixture kind and failing path/keyword.

### D4. Four new schemas and platform-contract migration

Added catalog rows (version 1, stable, ADR 0109): `chrono-config` (owner
`chrono`, consumers `chrono,exec`), `supervision-config` (owner `app`,
consumers `app,exec`), `application-config` (owner `app`, consumers
`app,exec`) and `probe-config` (owner `tools/nexigen-probe`, consumers
`probe`). Each has a draft 2020-12 schema under `schemas/config/`, valid and
invalid examples under `schemas/examples/<schema>/` and conformance probes
(`chrono-config`: 2 valid/4 invalid; `supervision-config`: 2 valid/4 invalid;
`application-config`: 2 valid/3 invalid; `probe-config`: 3 valid/9 invalid;
new-schema total 9 valid/20 invalid, catalog total 41 valid/68 invalid).
Strictness matches current parsers: `probe-config` models `ProbeConfig` with
required `config_version` const 1 as emitted/parsed today, rejects unknown
top-level, source and placement keys like `parse_probe_config_text`, and keeps
lenient nested source/ipc/offline/resource objects; the lenient settings
loaders keep `additionalProperties: true`. `config` schemas grow 7 -> 11 and
the catalog 11 -> 15 at `schemas_version 1`.

`metrics-bridge-config` moves from the legacy v1 header-sourced row to schema
source: catalog version 1 -> 2 with ADR 0109; schema file marker
`metrics-bridge-config@2` (payload shape unchanged and v1-compatible);
`quality/platform-contracts.tsv` row version 2, source
`schemas/config/metrics-bridge-config.schema.json`, marker
`"x-nexigen-schema": "metrics-bridge-config@2"`, ADR
`0109-json-schema-conformance.md`. `json-schema-catalog` remains version 1,
source `quality/json-schemas.tsv`, marker `schemas_version 1`, ADR 0107;
contract count remains 13 and `migration_candidates=0`.

### D5. Drift gate, traceability, rules and docs

`cmake/check_json_contract_generated.py` wraps generator drift check,
manifest/descriptor/catalog parity and inventory reporting. Fixture test
`tests/quality/json_contract_generated_gate_test.py` and
`tests/quality/json_schema_engine_test.py` are registered in both Python
branches of `tests/CMakeLists.txt`; `check_json_contract_generated` joins
`cmake/quality_gate_runner.py`. Capability
`quality/json-schema-conformance` binds all 24 scenarios with a
`standard`/`100.0` risk floor; docs include
`docs/agents/json-schema-conformance.md`, updates to rule 8.7,
`docs/agents/json-schemas.md`, `docs/agents/platform-contracts.md`,
`docs/agents/quality-gates.md`, architecture/observe/exec docs, CHANGELOG,
glossaries, generated facts/overviews and Russian `.doc`.

## Rejected alternatives

- Hand-written per-schema C++ validators would duplicate the subset engine per
  contract and still drift from the schema files.
- A production runtime schema dependency (or generated serializers replacing
  `from_json`) would add cold dependencies and risk payload/exception-mode
  changes; production stays schema-free in this wave.
- Static-only golden examples do not detect emitter drift; probes must call
  real production emitters and parsers.
- One validation engine per language (the embedded Python validator plus a
  separate C++ validator) was the pre-change gap; shared semantics and parity
  fixtures replace it.
- Registering schemas without the `metrics-bridge-config` migration would keep
  two marker/source authorities for one contract.

## Verification

- `check_json_schema_compatibility.py --root . --report` reports 15 schemas
  at `schemas_version 1` (config=11, http-json=1, snapshot-json=1,
  sse-events=1, ui-preferences=1), valid_examples=41, invalid_examples=68 and
  `migration_candidates=0`.
- `check_json_contract_generated.py --root . --report` reports deterministic
  descriptors for all 15 schemas; generator and gate fixtures cover
  deterministic regeneration, stale header/manifest, hand-edited descriptor,
  unknown keyword, non-local ref, metadata drift and a valid tree.
- `json_schema_engine_test.py` and both conformance CTests prove Python/C++
  parity on the shared corpus, real emitters/parsers against descriptors,
  strict/lenient behavior and failure diagnostics naming schema, emitter and
  JSON path.
- `check_contract_compatibility.py --root . --report` reports 13 contracts
  with `metrics-bridge-config` at version 2 from its schema file.
- After archive and closeout: 19 modules, 633 headers (580 public + 53
  detail), 274 `source_cpp`, 23 CLI tools, 227 capabilities, 1 828
  requirements, 5 493 scenarios, 108 ADRs, 400 archived changes; scenario map
  and floors regenerated with all 24 new scenarios bound; canonical matrix,
  coverage tiers and `validate.sh --tier ci --j 64` pass sequentially.
