# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 0c0116ae` (after
`host-facts-layer`): 19 modules, 633 headers (580 public + 53 detail), 273
`src/` `.cpp`, 23 CLI tools, 225 capabilities, 1 818 requirements, 5 446
scenarios, 105 ADRs, 397 archived changes; scenario map 2 608 / 5 446 =
47.89 % (70 ratchet gates + 225 risk floors); 12 platform contracts; host
metrics 87 at `catalog_version 1`; host facts 71 at `facts_version 1`.

Current external JSON surfaces inspected:

- `tools/nexigen-observe/include/nexigen/observe/observe_envelope.hpp`:
  `ObserveEnvelope{schema_version="observe.v1", generated_mono_ns, time_base,
  payload}` with payload merged at top level; `docs/observe.md` documents
  `/api/v1/*` routes, bounds/errors, `/api/v1/stream` SSE events
  `entity_delta`, `metric_batch`, `log_batch`, `event`, `app_phase`,
  `observe_log`, `gap`, `resync_required`, and snapshot output;
- `tools/nexigen-observe/include/nexigen/observe/host_snapshot.hpp`: sections
  `cpu`, `interrupts`, `sensors`, `inventory` plus `sources`, `warnings`,
  `generated_mono_ns`;
- `tools/nexigen-observe/include/nexigen/observe/observe_config.hpp` and
  `src/model/config.cpp`: strict `ObserveConfig` JSON config with
  logging/threads/resources sections;
- `tools/nexigen-observe/ui/settings.js`: `PREF_STORAGE_KEY =
  "nexigen.observe.ui.v1"` client-local preference profile (no tokens/secrets);
- `include/nexigen/exec/suite/suite_manifest.hpp`,
  `metrics_bridge_config.hpp`, `recorder_config.hpp` and
  `src/exec/control/execution_manager.cpp` /
  `src/exec/suite/suite_telemetry_profile.cpp`: `suite.json` and generated
  `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
  `supervision.json`, `application.json`, `metrics_bridge.json`, `recd.json`;
- `quality/platform-contracts.tsv`: kind `json-schema` used by
  `metrics-bridge-config` (v1, source header, marker
  `struct MetricsBridgeConfig`, ADR 0104), protected by
  `cmake/check_contract_compatibility.py`.

Existing catalog/gate precedents: `quality/host-metrics.tsv` +
`cmake/check_host_metrics_catalog.py` (ADR 0105) and
`quality/host-facts.tsv` + `cmake/check_host_facts.py` (ADR 0106), both strict
TSV catalogs with version headers, baseline breaking-change rules, fixture
tests and a catalog-level platform contract row.

## Goals / Non-Goals

**Goals:**

- One strict versioned catalog `quality/json-schemas.tsv` of external JSON
  contracts and one JSON Schema file per schema under `schemas/`, with golden
  valid/invalid examples.
- One deterministic build-free gate `cmake/check_json_schema_compatibility.py`
  validating catalog/schema metadata, examples, baseline structural
  compatibility, version+ADR policy and platform-contract synchronization.
- Initial 11 schemas for the highest-risk observe API/SSE/snapshot/UI/config
  surfaces and suite/instance config/manifest documents, bound to real
  emitters/parsers through golden examples without adding C++ dependencies.
- Catalog registered as platform contract `json-schema-catalog`; rule/ADR/docs
  and traceability updated; no payload/runtime/public-surface changes.

**Non-Goals:**

- No change to any JSON payload, field name, type, route, SSE event, config
  default, parser acceptance or strictness; schemas describe current behavior
  as-is (lenient `suite.json` remains lenient, strict configs reject unknown
  keys as today).
- No C++ runtime schema validator, code generator, typed JSON bindings, UI
  codegen or C++ dependency on schema files; examples are validated by Python
  test/gate tooling and C++ tests remain golden/semantic tests.
- No migration of C++ `from_json` implementations to generated code and no
  change to `metrics-bridge-config`'s existing platform-contract row.
- No new public headers/modules/CLI/targets, no schema export endpoint, no
  OpenAPI/Prometheus/OpenMetrics surface, no lowering of thresholds/floors.

## Decisions

### D1. Catalog `quality/json-schemas.tsv`

```tsv
# schemas_version 1
# schema	owner	version	schema_file	kind	consumers	status	adr
observe-http-api	tools/nexigen-observe	1	schemas/observe/observe-http-api.schema.json	http-json	observe-http,observe-ui,clients	stable	0107-json-schema-contracts.md
suite-manifest	exec	1	schemas/config/suite-manifest.schema.json	config	exec,clients	stable	0107-json-schema-contracts.md
```

Rules:

- first non-empty line `# schemas_version N` (`N` positive integer; marker
  `schemas_version 1`), followed by exact 8-column header; blank/full-line `#`
  comments after header ignored; no surrounding whitespace;
- `schema`: unique, `^[a-z][a-z0-9-]+$`;
- `owner`: existing module (`include/nexigen/<owner>`) or `tools/<tool>`
  directory;
- `version`: positive integer;
- `schema_file`: repo-relative POSIX path under `schemas/` matching
  `schemas/(observe|config)/<schema>.schema.json` (no `..`, no absolute),
  file exists;
- `kind`: `http-json | sse-events | snapshot-json | ui-preferences | config`;
- `consumers`: non-empty unique comma-separated tokens matching
  `^[a-z][a-z0-9_-]*$`;
- `status`: `stable | experimental`;
- `adr`: existing Accepted ADR under `docs/adr/` whose text mentions both
  `json-schema-contracts` and the schema id.

Initial 11 entries:

| schema | owner | kind | schema file | source contract |
|---|---|---|---|---|
| `observe-http-api` | `tools/nexigen-observe` | `http-json` | `schemas/observe/observe-http-api.schema.json` | `ObserveEnvelope` routes/errors |
| `observe-sse-events` | `tools/nexigen-observe` | `sse-events` | `schemas/observe/observe-sse-events.schema.json` | 8 SSE event payloads |
| `observe-host-snapshot` | `tools/nexigen-observe` | `snapshot-json` | `schemas/observe/observe-host-snapshot.schema.json` | `HostSnapshot` JSON |
| `observe-ui-preferences` | `tools/nexigen-observe` | `ui-preferences` | `schemas/observe/observe-ui-preferences.schema.json` | `nexigen.observe.ui.v1` profile |
| `observe-config` | `tools/nexigen-observe` | `config` | `schemas/observe/observe-config.schema.json` | strict `ObserveConfig` |
| `metrics-bridge-config` | `exec` | `config` | `schemas/config/metrics-bridge-config.schema.json` | `MetricsBridgeConfig` section |
| `suite-manifest` | `exec` | `config` | `schemas/config/suite-manifest.schema.json` | `suite.json` |
| `logging-config` | `logging` | `config` | `schemas/config/logging-config.schema.json` | generated `logging.json` |
| `metrics-config` | `metrics` | `config` | `schemas/config/metrics-config.schema.json` | generated `metrics.json` |
| `tracing-config` | `tracing` | `config` | `schemas/config/tracing-config.schema.json` | generated `tracing.json` |
| `recorder-config` | `recorder` | `config` | `schemas/config/recorder-config.schema.json` | `recd.json` |

Exact schema content is derived from current `to_json`/`from_json` code,
`docs/observe.md` route list, UI settings keys and canonical golden
documents; ADR 0107 records the final schema/example inventory. Future
configs (`chrono.json`, `supervision.json`, `application.json`, probe config)
are added as catalog rows later with the same workflow.

### D2. JSON Schema files and golden examples

- Every schema is a JSON object serialized with two-space indentation and
  newline, draft 2020-12 (`"$schema":
  "https://json-schema.org/draft/2020-12/schema"`), stable `$id`
  (`https://nexigen.local/schemas/<path>`), `"type": "object"`, and exact
  top-level `"x-nexigen-schema": "<schema>@<version>"`.
- Only local `$ref` values starting with `#/` are allowed (no remote/file
  refs); reusable definitions live under `$defs`; supported keywords are
  `type`, `properties`, `required`, `additionalProperties`, `items`,
  `prefixItems`, `enum`, `const`, `oneOf`, `anyOf`, `allOf`, `$ref`,
  `minimum`, `maximum`, `minLength`, `maxLength`, `pattern`, `minItems`,
  `maxItems`, `description`, `title`, `default`, `examples`, `format`
  (annotation-only).
- Examples: `schemas/examples/<schema>/valid/*.json` must validate against the
  current schema; `schemas/examples/<schema>/invalid/*.json` must fail
  validation (optionally with `<name>.expect.json` naming failing path/keyword
  where deterministic); optional `compat-v<N>/valid/` examples preserve
  previous major payloads for future migrations.
- Strictness matches current parsers: strict config schemas use
  `additionalProperties: false` and required keys matching their diagnostics;
  lenient documents (`suite.json` currently ignores unknown fields) keep
  `additionalProperties: true` while documenting known properties so schema
  validation never rejects documents the parser accepts today.

### D3. Gate `cmake/check_json_schema_compatibility.py`

`check_json_schema_compatibility.py --root DIR [--registry PATH]
[--baseline PATH] [--git-ref REF] [--report]` (exit 0 clean / 1 violation /
2 usage/read error):

1. **Catalog:** parse/validate strict TSV per D1; owner/schema-file existence,
   path safety, unique ids, kind/consumers/status, ADR Accepted mentioning
   `json-schema-contracts` and schema id.
2. **Schema files:** JSON parse; `$schema` draft 2020-12; `$id` prefix; `type:
   object`; `x-nexigen-schema == "<schema>@<version>"`; no unknown
   `x-nexigen-*` metadata; local-only `$ref`s resolve to existing `$defs`;
   supported keyword subset check.
3. **Examples:** built-in small validator (stdlib only) validates every valid
   example and rejects every invalid example; failure names schema, example
   path and failing keyword/path.
4. **Platform contract sync:** read `quality/platform-contracts.tsv`; require
   row `json-schema-catalog` with kind `json-schema-catalog`, version equal
   `schemas_version`, source `quality/json-schemas.tsv`, marker
   `schemas_version N`, ADR `0107-json-schema-contracts.md`; for existing
   platform rows of kind `json-schema` sharing a schema id require version
   equality; report unregistered `json-schema` rows as migration candidates
   without failing (so `metrics-bridge-config` row stays untouched).
5. **Baseline compatibility:** load baseline catalog (`--baseline PATH` or
   `git show <git-ref>:quality/json-schemas.tsv`) and baseline schema files
   (`git show <git-ref>:<schema_file>`; absent baseline schema means new
   schema).
   - Removed schema row always fails naming schema and baseline version.
   - Version decrease fails naming schema and both versions.
   - Row metadata changes (owner, schema_file, kind, consumers, status) require
     `version > baseline` and a new Accepted ADR different from baseline row
     ADR naming schema and `json-schema-contracts`.
   - Structural schema diff classifies:
     * **breaking** (require higher version + new ADR): property removal or
       rename, `type` change, new `required` entry, `enum`/`const` value
       removal or change, `oneOf`/`anyOf` branch narrowing/removal,
       `additionalProperties` true/absent -> false, tighter
       `minimum`/`maximum`/`minLength`/`maxLength`/`minItems`/`maxItems`,
       `pattern` change, an SSE event or HTTP route definition removed;
     * **compatible/additive** (allowed at same version): new optional
       property, relaxed numeric/length bounds, removed optional property
       from `required` (widening), and description/title/default/examples-only
       edits. Adding an enum value on a `stable` schema is breaking for
       exhaustive consumers and requires a version bump; on an `experimental`
       schema it is additive and passes at the same version;
     * **breaking metadata/example drift** covered by catalog/example checks.
   - New schema row is accepted with valid metadata, schema file, examples
     and ADR; unchanged rows pass.
6. `--report` prints schema count, per-kind counts, `schemas_version`, example
   counts and migration candidates.

### D4. Contract registration and initial schema content

- Add `quality/platform-contracts.tsv` row:

  `json-schema-catalog	tools/nexigen-observe	json-schema-catalog	1	quality/json-schemas.tsv	schemas_version 1	0107-json-schema-contracts.md`

  Extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `json-schema-catalog`; update `docs/agents/platform-contracts.md` kind list.
  Contracts 12 -> 13; `metrics-bridge-config` row (kind `json-schema`, v1,
  source header) remains unchanged.
- `observe-http-api`: envelope required `schema_version` (`const
  "observe.v1"`), `generated_mono_ns` (integer >= 0), `time_base` object
  definitions (matching `TimeBaseInfo`), and per-route payload definitions
  documented in `docs/observe.md`; error response shape and bounds.
- `observe-sse-events`: `oneOf` event envelope with `event` enum of the 8
  named events and per-event payload definitions (`entity_delta`,
  `metric_batch`, `log_batch`, `event`, `app_phase`, `observe_log`, `gap`,
  `resync_required`) including cursor/gap/resync fields.
- `observe-host-snapshot`: `HostSnapshot` fields with `sources`/`warnings`
  arrays and the four JSON object sections (recursive objects allowed where
  dynamic keys are host names), source error class enum
  `none|missing|permission|malformed|transient`, warning kind enum matching
  `HostWarningKind`.
- `observe-ui-preferences`: non-secret preference object with
  `additionalProperties: false` and forbidden keys absent (`token`,
  `auth_token`, `password`, etc.); values matching `settings.js` keys and
  bounds.
- `observe-config`: strict object matching `ObserveConfig` top-level fields
  and nested `logging`/`threads`/`resources`/`cgroup` schemas, bounds and
  enum values, required/unknown-key behavior matching `from_json_strict`.
- `metrics-bridge-config`, `suite-manifest`, `logging-config`,
  `metrics-config`, `tracing-config`, `recorder-config`: derive from current
  writers/readers and canonical golden fixtures; maintain backward-compatible
  shapes (e.g. nested sink schema, optional file sink omission, recorder
  fields/defaults). `metrics-bridge-config` schema file documents the same v1
  section without modifying the existing platform-contract row.

### D5. Tests, traceability, rule, ADR and docs

- New gate fixture test `tests/quality/json_schema_compatibility_gate_test.py`
  (temp fixture trees; never mutates repository) with `@scenario
  quality/json-schema-contracts#<heading>` covering all 23 scenarios, including
  malformed rows, schema metadata drift, valid/invalid examples, breaking
  changes with and without version/ADR, additive changes, stable vs
  experimental enum additions, removal, version decrease and platform-contract
  sync. Register `nexigen_json_schema_compatibility_gate` (real root) and
  `nexigen_json_schema_compatibility_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add `check_json_schema_compatibility` to
  `cmake/quality_gate_runner.py`.
- Bind real emitters/parsers: add golden example documents and assertions in
  `nexigen_observe_http_tests`, `nexigen_observe_model_tests`,
  `nexigen_observe_host_tests`, `nexigen_observe_live_tests`,
  `nexigen_observe_ui_static_test`, exec manifest/settings tests, logging,
  metrics, tracing and recorder config tests so emitted/fixture documents are
  covered by example files in `schemas/examples/` (gate validates examples,
  tests pin semantic fields); no schema parser added to C++ production code.
- Traceability/risk: add `quality/json-schema-contracts` row to
  `quality/traceability.tsv` naming existing tests (gate/selftest, observe
  model/http/host/live/ui-static, exec settings/manifest, logging/metrics/
  tracing/recorder config tests) and `quality/traceability-risk.tsv` row
  (`standard`, floor `100.0`, reason external JSON schema registry/compat
  gate/golden examples; measured 23/23 bound); regenerate scenario map and run
  `--update-floors` at closeout per ADR 0099.
- Rule/ADR/docs: extend rule 8.7 (or add adjacent 8.8 wording) so external
  JSON schemas are registered in `quality/json-schemas.tsv` with version/ADR/
  golden examples; add AGENTS pointer; add `docs/agents/json-schemas.md`;
  add ADR **0107** (Accepted, 2026-12-26) with initial 11-schema inventory,
  supported subset, compatibility rules, contract row, rejected alternatives
  (ad-hoc component validation, docs-only schemas, generator-only without
  registry/gate, version bump for every description edit, all-at-once
  migration of every config) and verification; update platform-contracts,
  quality-gates, architecture, observe, exec-manifest, CHANGELOG, generated
  facts/overviews, Russian `.doc` and append-only amendments; add
  `GLOSSARY.md`/`GLOSSARY_RUS.md` terms for JSON schema catalog where useful.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 23 CLI tools, capabilities 225 -> **226**,
  requirements 1 818 -> **1 823**, scenarios 5 446 -> **5 469**, ADRs 105 ->
  **106**, archived changes 397 -> **398**; contracts 12 -> **13**.
