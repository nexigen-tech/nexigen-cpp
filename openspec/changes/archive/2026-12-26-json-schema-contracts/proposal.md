# Proposal

## Why

The platform now has versioned contracts for channels, POD snapshots, binary
formats, host metrics and host facts, but external JSON surfaces are still
outside that governance:

- `nexigen-observe` serves an external HTTP/JSON API documented in
  `docs/observe.md` (`ObserveEnvelope` with `schema_version: observe.v1`,
  `/api/v1/*` routes, bounds/pagination errors, SSE events `entity_delta`,
  `metric_batch`, `log_batch`, `event`, `app_phase`, `observe_log`, `gap`,
  `resync_required`), `HostSnapshot` JSON sections (`sources`, `warnings`,
  `cpu`, `interrupts`, `sensors`, `inventory`), its strict `ObserveConfig`
  file and the browser-local `nexigen.observe.ui.v1` preference profile.
  None of these schemas is registered, and a field rename or type change would
  silently break the UI and external clients.
- Suite and instance JSON files (`suite.json`, generated `logging.json`,
  `metrics.json`, `tracing.json`, `recd.json`, `metrics_bridge.json`) are
  emitted and parsed by C++ `to_json`/`from_json` code and validated by
  component tests, but have no common machine-readable schema or structural
  compatibility check. Only `metrics-bridge-config` is a single
  `json-schema` row in `quality/platform-contracts.tsv`, and its marker is a
  C++ struct literal rather than a schema file.

`quality/platform-contracts.tsv` already allows kind `json-schema` and
enforces version+ADR+marker policy (ADR 0104), while `host-metrics-catalog`
and `host-facts` show how one strict catalog TSV plus a deterministic gate
keeps an external vocabulary consistent. This change adds the missing JSON
schema layer: one versioned schema catalog, JSON Schema files with golden
valid/invalid examples, structural compatibility checking against a baseline,
a `json-schema-catalog` platform contract and 11 initial schemas covering the
highest-risk external surfaces. It does not change any emitted payload, parser
acceptance, runtime behavior or public API.

Baseline on clean `HEAD 0c0116ae` (after `host-facts-layer`): 19 modules, 633
headers (580 public + 53 detail), 273 `src/` `.cpp`, 23 CLI tools, 225
capabilities, 1 818 requirements, 5 446 scenarios, 105 ADRs, 397 archived
changes; `quality/scenario-map.tsv` 2 608 / 5 446 = 47.89 % (70 ratchet gates
+ 225 risk floors); 12 platform contracts; host-facts registry 71 facts at
`facts_version 1`; host-metric catalog 87 metrics at `catalog_version 1`.

## What Changes

- **Add schema catalog `quality/json-schemas.tsv`.** Versioned strict TSV
  (`# schemas_version 1`) with columns
  `# schema<TAB>owner<TAB>version<TAB>schema_file<TAB>kind<TAB>consumers<TAB>status<TAB>adr`.
  Initial 11 entries:
  - observe external contracts: `observe-http-api`, `observe-sse-events`,
    `observe-host-snapshot`, `observe-ui-preferences`, `observe-config`
    (owner `tools/nexigen-observe`);
  - config/manifest contracts: `metrics-bridge-config` (owner `exec`, mapped
    alongside the unchanged existing platform-contract row), `suite-manifest`
    (`exec`), `logging-config` (`logging`), `metrics-config` (`metrics`),
    `tracing-config` (`tracing`), `recorder-config` (`recorder`, drives
    `recd.json`).
  `kind` is `http-json | sse-events | snapshot-json | ui-preferences | config`;
  `status` is `stable | experimental`; `consumers` is a non-empty unique
  comma-separated list of `[a-z][a-z0-9_-]*` tokens; `adr` is an accepted ADR
  naming `json-schema-contracts` and the schema id.
- **Add JSON Schema files under `schemas/`.** Draft 2020-12 documents at
  `schemas/observe/<schema>.schema.json` and
  `schemas/config/<schema>.schema.json`, each with stable `$id`, `type:
  object`, `x-nexigen-schema: "<schema>@<version>"`, local-only `#/...`
  references and definitions matching current emit/parse behavior
  (`additionalProperties: false` where parsers reject unknown keys; lenient
  manifest schema matching current `from_json` tolerance). Golden valid and
  invalid examples live under `schemas/examples/<schema>/{valid,invalid}/*.json`;
  backward-compatibility examples may live under `compat-v<N>/` for future
  major versions.
- **Add deterministic gate `cmake/check_json_schema_compatibility.py`.**
  Build-free gate (`--root`, `--registry`, `--baseline`, `--git-ref`,
  `--report`):
  - strict catalog parsing/validation, owner path and schema-file existence,
    `schemas/`-relative path safety, unique ids, valid kind/consumers/status,
    ADR accepted with schema id and `json-schema-contracts`;
  - schema-file validation: JSON parse, draft 2020-12 `$schema`, `$id`,
    `x-nexigen-schema == "<schema>@<version>"`, local-only `$ref`s, supported
    keyword subset, and deterministic validation of all golden
    `valid/`/`invalid/` examples using a small built-in subset validator (no
    external Python packages);
  - baseline structural compatibility (`--baseline PATH` or git ref for both
    catalog and schema files): removal fails; breaking changes (property
    removal/rename, type change, new required property, enum/const change or
    narrowing, union narrowing, `additionalProperties` true->false, constraint
    tightening, route/event removal) require `version` greater than baseline
    and a different accepted ADR naming the schema; additive optional changes,
    constraint relaxation and description-only edits pass at the same version;
    version decreases fail; new rows pass with valid metadata/ADR;
  - synchronization with the `json-schema-catalog` row of
    `quality/platform-contracts.tsv` (`schemas_version`, source, marker
    `schemas_version 1`, ADR 0107); existing platform `json-schema` rows that
    share a schema id must agree on version, and unregistered legacy
    `json-schema` rows are reported for later migration (not failed, keeping
    `metrics-bridge-config`'s existing row unchanged).
- **Register the catalog contract.** Add `json-schema-catalog` row to
  `quality/platform-contracts.tsv` (`tools/nexigen-observe` or governance
  owner? `quality/` has no tool directory; use owner `tools/nexigen-observe`
  as the producer of the first external API schemas, kind
  `json-schema-catalog`, version 1, source `quality/json-schemas.tsv`, marker
  `schemas_version 1`, ADR `0107-json-schema-contracts.md`); extend
  `check_contract_compatibility.py` allowed kinds with `json-schema-catalog`
  (contracts 12 -> 13); update `docs/agents/platform-contracts.md`.
- **Bind real emitters/parsers to schemas with golden examples.** Extend
  existing observe, exec, logging, metrics, tracing and recorder tests (plus
  schema examples) so actual emitted/fixture documents validate against the
  registered schema files, and strict parsers reject the same invalid examples
  where applicable; no runtime JSON library or schema dependency is added to
  C++.
- **Spec, tests and traceability.** Add new capability
  `quality/json-schema-contracts` with 5 requirements and 23 scenarios; add
  `tests/quality/json_schema_compatibility_gate_test.py` (fixture trees only,
  never mutating repository) with `@scenario` annotations; register
  `nexigen_json_schema_compatibility_gate` (real root) and
  `nexigen_json_schema_compatibility_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_json_schema_compatibility` to
  `cmake/quality_gate_runner.py`; add `quality/traceability.tsv` row
  `quality/json-schema-contracts` (existing tests) and
  `quality/traceability-risk.tsv` row (`standard`, floor `100.0`, 23/23
  bound); regenerate scenario map and run `gen_scenario_map.py
  --update-floors` at closeout per ADR 0099.
- **Rules, ADR and docs.** Extend rule 8.7 wording (or add an adjacent 8.8
  sentence) to name the JSON schema catalog and its breaking-change policy;
  add AGENTS pointer; add `docs/agents/json-schemas.md` (catalog schema,
  supported JSON Schema subset, compatibility rules, golden examples,
  migration workflow, review checklist); add ADR **0107** (Accepted,
  2026-12-26) recording the initial 11-schema inventory, compatibility
  classification, contract row, rejected alternatives (ad-hoc per-component
  validation, keeping schemas only in docs, generated-only validators without
  registry/gate, version bump for every description edit) and verification;
  update `docs/agents/platform-contracts.md`, `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/observe.md`, `docs/exec-manifest.md`,
  `CHANGELOG.md`, generated facts/overviews, Russian `.doc` and append-only
  amendments.
- **No payload or runtime change:** no schema field/route/event/config value
  changes, no new public header/target/CLI/module, no C++ JSON library
  dependency, no threshold/floor lowering.

## Capabilities

### New Capabilities

- `quality/json-schema-contracts`: versioned external JSON Schema catalog,
  structural compatibility/version/ADR policy, golden schema examples,
  initial observe and config/manifest schemas, gate/tests/traceability and
  platform-contract integration (5 requirements, 23 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** governance/tooling only; zero runtime
  effect (0 ns, 0 bytes), no C++ production source dependency on schemas, no
  binary/API/behavior change. Gate is a cold Python TSV/JSON parse without
  compiler or build tree.
- **Tooling/tests:** `quality/json-schemas.tsv`, `schemas/observe/*.schema.json`
  (5), `schemas/config/*.schema.json` (6), `schemas/examples/**`,
  `cmake/check_json_schema_compatibility.py`, fixture test
  `tests/quality/json_schema_compatibility_gate_test.py`, two Python CTests,
  `cmake/quality_gate_runner.py`, `quality/platform-contracts.tsv` (+1 row,
  12 -> 13), `cmake/check_contract_compatibility.py` (+allowed kind),
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  scenario map and raised floors; golden validations added to existing
  observe/exec/logging/metrics/tracing/recorder test suites.
- **Specs/docs/records:** new `quality/json-schema-contracts` spec; ADR 0107
  + `docs/adr/README.md`; rule update + AGENTS pointer;
  `docs/agents/json-schemas.md`; `docs/agents/platform-contracts.md`;
  `docs/agents/quality-gates.md`; `docs/architecture.md`; `docs/observe.md`;
  `docs/exec-manifest.md`; `CHANGELOG.md`; generated facts/overview, Russian
  `.doc` and append-only `amendment.md`.
- **Gates:** `openspec validate json-schema-contracts --strict`;
  `openspec validate --specs --strict` (226/0 after archive);
  `python3 cmake/check_json_schema_compatibility.py --root . --report` (11
  schemas); fixture test; `check_contract_compatibility.py --root .`
  (13 contracts); `check_host_metrics_catalog`, `check_host_facts`,
  `check_ratchet`, `gen_scenario_map --check`, `check_traceability`,
  `check_architecture_docs`, `check_docs_links`, `scripts/run-quality-gates.sh`;
  targeted schema/observe/config tests; canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and both coverage tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 273; CLI tools 23; capabilities **225 -> 226**;
  requirements **1 818 -> 1 823**; scenarios **5 446 -> 5 469**; ADRs
  **105 -> 106**; archived changes **397 -> 398**.
