# ADR 0107: External JSON schema contracts — versioned catalog, golden examples and compatibility gate

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `json-schema-contracts`
- **Specs:** `quality/json-schema-contracts`
- **Decision:** External JSON documents get one versioned schema registry
  `quality/json-schemas.tsv` (`# schemas_version 1`) and one draft 2020-12
  JSON Schema file per contract under `schemas/{observe,config}/`, with golden
  valid/invalid examples under `schemas/examples/<schema>/`. The
  compiler-free gate `cmake/check_json_schema_compatibility.py` validates the
  catalog, schema metadata/local references, examples, baseline structural
  compatibility and `quality/platform-contracts.tsv` synchronization. The
  catalog is the `json-schema-catalog` platform contract (`json-schema-catalog`,
  version 1, source `quality/json-schemas.tsv`, marker `schemas_version 1`,
  ADR `0107-json-schema-contracts.md`). No runtime payload, parser acceptance,
  route/event, config default, public header, target, CLI or module rank
  changes.
- **Gates:** `openspec validate json-schema-contracts --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 tests/quality/json_schema_compatibility_gate_test.py`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `scripts/run-quality-gates.sh`, sequential `scripts/validate.sh --tier ci
  --j 64`, both coverage tiers and the eight-cell test matrix.
- **Follows:** ADR 0015, ADR 0099, ADR 0104, ADR 0105, ADR 0106
- **Coverage follow-up:** the coverage-tier and test-matrix verification
  claims above were closed by the separate `coverage-debt-wave5` change
  (ADR 0108), which covered the pre-existing module debt and raised only
  measured floors.

## Context

External JSON surfaces were outside the platform-contract governance that
already covers channels, POD snapshots, binary formats, host metrics and host
facts:

- `nexigen-observe` serves the versioned `ObserveEnvelope` HTTP/JSON API
  (`/healthz`, `/api/v1/*`, `ApiError`), `/api/v1/stream` SSE events
  (`entity_delta`, `metric_batch`, `log_batch`, `event`, `app_phase`,
  `observe_log`, `gap`, `resync_required`), `HostSnapshot` JSON sections and
  the strict `ObserveConfig` file, plus the browser-local
  `nexigen.observe.ui.v1` preference profile;
- suite/instance JSON files (`suite.json`, generated `logging.json`,
  `metrics.json`, `tracing.json`, `recd.json`, `metrics_bridge.json`) are
  emitted/parsed by C++ `to_json`/`from_json` but had no shared machine-readable
  contract or structural compatibility check; `quality/platform-contracts.tsv`
  had only one `json-schema` row (`metrics-bridge-config`, source header, ADR
  0104).

Baseline on clean `HEAD 0c0116ae` (after `host-facts-layer`): 19 modules, 633
headers (580 public + 53 detail), 273 `src/` `.cpp`, 23 CLI tools, 225
capabilities, 1 818 requirements, 5 446 scenarios, 105 ADRs, 397 archived
changes; scenario map 2 608/5 446 = 47.89 % (70 gates + 225 risk floors); 12
platform contracts; `quality/host-metrics.tsv` 87 metrics at
`catalog_version 1`; `quality/host-facts.tsv` 71 facts at `facts_version 1`.

## Decision

### D1. Catalog registry and initial inventory

`quality/json-schemas.tsv` starts with `# schemas_version 1` and exact header:

```tsv
# schema	owner	version	schema_file	kind	consumers	status	adr
```

Row rules: unique `schema` matching `^[a-z][a-z0-9-]+$`; existing module
(`include/nexigen/<owner>`) or `tools/<tool>` owner; positive integer
`version`; repo-relative POSIX `schema_file` matching
`schemas/(observe|config)/<schema>.schema.json`; kind `http-json | sse-events |
snapshot-json | ui-preferences | config`; non-empty unique comma-separated
`consumers` (`^[a-z][a-z0-9_-]*$`); status `stable | experimental`; accepted
ADR under `docs/adr/` mentioning both `json-schema-contracts` and the schema
id.

Initial 11 schemas (all version 1, `stable`,
`0107-json-schema-contracts.md`):

| Schema id | Owner | Kind | Schema file | Source contract |
|---|---|---|---|---|
| `observe-http-api` | `tools/nexigen-observe` | `http-json` | `schemas/observe/observe-http-api.schema.json` | `ObserveEnvelope` routes, payloads and `ApiError` |
| `observe-sse-events` | `tools/nexigen-observe` | `sse-events` | `schemas/observe/observe-sse-events.schema.json` | 8 named SSE event payloads |
| `observe-host-snapshot` | `tools/nexigen-observe` | `snapshot-json` | `schemas/observe/observe-host-snapshot.schema.json` | `HostSnapshot` JSON |
| `observe-ui-preferences` | `tools/nexigen-observe` | `ui-preferences` | `schemas/observe/observe-ui-preferences.schema.json` | `nexigen.observe.ui.v1` profile |
| `observe-config` | `tools/nexigen-observe` | `config` | `schemas/observe/observe-config.schema.json` | strict `ObserveConfig` |
| `metrics-bridge-config` | `exec` | `config` | `schemas/config/metrics-bridge-config.schema.json` | `MetricsBridgeConfig` manifest section |
| `suite-manifest` | `exec` | `config` | `schemas/config/suite-manifest.schema.json` | `suite.json` |
| `logging-config` | `logging` | `config` | `schemas/config/logging-config.schema.json` | generated `logging.json` |
| `metrics-config` | `metrics` | `config` | `schemas/config/metrics-config.schema.json` | generated `metrics.json` |
| `tracing-config` | `tracing` | `config` | `schemas/config/tracing-config.schema.json` | generated `tracing.json` |
| `recorder-config` | `recorder` | `config` | `schemas/config/recorder-config.schema.json` | generated `recd.json` |

The `metrics-bridge-config` schema documents the same v1 manifest section
without changing the existing platform-contract row (`metrics-bridge-config`,
kind `json-schema`, version 1, source header) or any emitted document.

### D2. Schema files, subset and golden examples

Every schema is a two-space-indented JSON object with draft 2020-12
`$schema`, `$id` `https://nexigen.local/schemas/<observe|config>/<schema>.schema.json`,
root `type: object`, and exact `x-nexigen-schema: "<schema>@<version>"`.
Only local `#/...` references are allowed; definitions live under `$defs`.
The supported keyword subset is `type`, `properties`, `required`,
`additionalProperties`, `items`, `prefixItems`, `enum`, `const`, `oneOf`,
`anyOf`, `allOf`, `$ref`, `minimum`, `maximum`, `minLength`, `maxLength`,
`pattern`, `minItems`, `maxItems`, plus annotation-only `description`,
`title`, `default`, `examples`, `format`. Unknown keywords and any
`x-nexigen-*` metadata other than `x-nexigen-schema` fail the gate.

Golden examples live under `schemas/examples/<schema>/valid/*.json` and
`invalid/*.json`; optional `<name>.expect.json` files name the deterministic
failing `path` and `keyword`. All 11 schemas have valid and invalid examples
covering observe envelopes/routes/errors, all 8 SSE events, full and partial
host snapshots, UI preference defaults/custom and credential-key rejections,
observe config strict fields, suite manifest full/minimal, generated
logging/metrics/tracing profiles with and without file sinks, metrics-bridge
section and generated-recd config shapes. Strictness matches current parsers:
strict config/API schemas use `additionalProperties: false` where parsers
reject unknown keys (`observe-config`, `metrics-bridge-config`,
`observe-ui-preferences`, `observe-host-snapshot`), while lenient parsers
(`suite-manifest`, logging/metrics/tracing settings loaders, `recorder-config`)
keep `additionalProperties: true` so validation never rejects documents current
parsers accept.

### D3. Compatibility gate

`cmake/check_json_schema_compatibility.py` (`--root`, `--registry`,
`--baseline`, `--git-ref`, `--report`; exit 0/1/2) is deterministic and
compiler/build-tree-free:

1. strict catalog parsing/validation (version/header, fields, schema id
   regex/uniqueness, owner path, schema-file path/existence, kind, consumers,
   status, accepted ADR mentioning the schema id and `json-schema-contracts`);
2. schema-file validation (JSON parse, draft 2020-12 `$schema`, stable `$id`,
   root `type: object`, exact `x-nexigen-schema`, local-only resolved `$ref`s,
   supported keyword subset, no unknown `x-nexigen-*`);
3. built-in stdlib subset validator over all valid/invalid examples (no
   external Python packages), naming schema, example path and failing
   path/keyword, honoring optional `.expect.json` metadata;
4. platform-contract sync with the `json-schema-catalog` row (kind
   `json-schema-catalog`, version equal `schemas_version`, source
   `quality/json-schemas.tsv`, marker `schemas_version N`, ADR
   `0107-json-schema-contracts.md`); existing `json-schema` rows sharing a
   schema id must agree on version; unregistered legacy `json-schema` rows are
   reported as migration candidates without failing;
5. baseline compatibility against `--baseline PATH` (file or directory) or
   `git show <git-ref>:<registry>` and baseline schema files from the baseline
   directory or `git show <git-ref>:<schema_file>`.

Compatibility classification:

- **breaking** (requires higher schema version **and** a different accepted
  ADR naming the schema and `json-schema-contracts`): property removal or
  rename, `type` change, new `required` property, `enum` value removal or
  addition on a `stable` schema, `const` add/remove/change,
  `oneOf`/`anyOf` branch removal or narrowing (including removed HTTP
  routes/SSE event definitions), `additionalProperties` true/absent → false or
  constraint addition, tightening `minimum`/`maximum`/`minLength`/`maxLength`/
  `minItems`/`maxItems`, adding/changing `pattern`, removing `$defs` entries,
  and `$ref` changes;
- **compatible/additive** (allowed at the same version): new optional
  property, relaxed numeric/length/item bounds, removed `required` entry,
  added enum values on an `experimental` schema, added `oneOf`/`anyOf`
  branches, `additionalProperties` false → true, `$defs` additions, and
  description/title/default/examples/format-only edits;
- **catalog rules:** removed schema row fails naming baseline version; version
  decrease fails naming both versions; owner/schema_file/kind/consumers/status
  metadata changes require a higher version and a new accepted ADR; new schema
  rows pass with valid metadata/schema/examples/ADR; unchanged rows pass; a
  missing baseline schema is treated as new.

### D4. Platform contract and governance wiring

- `quality/platform-contracts.tsv` gains
  `json-schema-catalog	tools/nexigen-observe	json-schema-catalog	1	quality/json-schemas.tsv	schemas_version 1	0107-json-schema-contracts.md`;
  `cmake/check_contract_compatibility.py` allows kind `json-schema-catalog`
  (contracts 12 → 13); the existing `metrics-bridge-config` row is unchanged.
- `cmake/quality_gate_runner.py` runs `check_json_schema_compatibility`;
  CTest registers `nexigen_json_schema_compatibility_gate` (real tree) and
  `nexigen_json_schema_compatibility_gate_selftest`
  (`tests/quality/json_schema_compatibility_gate_test.py`, fixture trees only)
  in both Python branches with `SKIP_RETURN_CODE 77`.
- Capability `quality/json-schema-contracts` binds 5 requirements / 23
  scenarios to the gate selftest and existing observe/exec/logging/metrics/
  tracing/recorder config tests with a `standard`/`100.0` risk floor;
  `quality/scenario-map.tsv` and floors are regenerated at closeout per ADR
  0099.
- Rule 8.7 (JSON schema catalog wording), `AGENTS.md`,
  `docs/agents/json-schemas.md`, `docs/agents/platform-contracts.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md`, `docs/observe.md`,
  `docs/exec-manifest.md`, `CHANGELOG.md`, glossaries and generated facts
  record the policy and migration workflow.

## Rejected alternatives

- **Ad-hoc per-component validation only.** Each tool/test would validate a
  private hand-written shape; nothing would enforce one catalog, golden
  examples, version/ADR policy or cross-surface consistency.
- **Keep schemas only in docs.** Prose examples drift silently and cannot be
  machine-validated or compared against a baseline; golden examples and the
  built-in validator make drift a gate failure.
- **Generated validators/bindings without a registry and gate.** Code
  generation can reduce duplication but does not prove examples, catalog
  metadata, platform-contract sync or baseline compatibility; the
  compiler-free gate remains the authoritative check.
- **Version bump for every description edit.** Description/title/default/
  example-only edits do not change accepted documents; requiring a bump for
  them would create needless version churn without compatibility benefit.
- **All-at-once migration of every JSON config.** Migrating `chrono.json`,
  `supervision.json`, `application.json` and probe configs in the same change
  would mix contract inventory growth with schema/gate delivery; the catalog
  accepts follow-up rows with the same workflow.
- **C++ runtime schema parser/code generator.** Production code stays free of
  schema dependencies; C++ tests pin semantic fields and the gate validates
  golden examples, preserving zero runtime/performance impact.

## Verification

- `python3 cmake/check_json_schema_compatibility.py --root . --report` reports
  11 schemas at `schemas_version 1`, per-kind counts, valid/invalid example
  counts and zero migration candidates.
- `python3 tests/quality/json_schema_compatibility_gate_test.py` covers the 23
  scenarios with fixture trees: malformed rows/kinds/statuses/owners/files/
  ADRs/consumers/duplicates, schema metadata drift/refs/keywords, valid and
  invalid examples (including expect metadata), platform-contract sync and
  version agreement, removed rows, version decrease, breaking property/type/
  required/enum/const/constraint/route changes with and without version/ADR,
  additive optional changes, stable vs experimental enum additions, unchanged/
  new rows and migration-candidate reporting.
- `python3 cmake/check_contract_compatibility.py --root . --report` reports
  13 contracts including `json-schema-catalog`;
  `python3 cmake/check_host_metrics_catalog.py --root . --report` still
  reports 87 metrics at `catalog_version 1`; `check_host_facts.py` still
  reports 71 facts at `facts_version 1`; `check_ratchet.py`,
  `gen_scenario_map.py --check`, `check_traceability.py`,
  `check_architecture_docs.py` and `scripts/run-quality-gates.sh` pass.
- After archive and closeout: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 23 CLI tools, 226 capabilities, 1 823
  requirements, 5 469 scenarios, 106 ADRs, 398 archived changes; scenario map
  regenerated with floors raised and all 23 new scenarios bound; all eight
  test-matrix cells, both coverage tiers and sequential `validate.sh --tier ci
  --j 64` pass.
