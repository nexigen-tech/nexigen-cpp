# Amendment

## Post-archive design clarification and verification follow-up (2026-12-26 json-schema-production-validation)

Date: 2026-12-26
Status: accepted

Append-only clarification for the archived design/proposal/task wording.
Historical artifacts remain unchanged; this amendment records the details
confirmed by ADR 0110, `docs/agents/json-schema-production-validation.md` and
the implementation.

### Recorder mirror header and recd.json loader

- `recorder-config` is catalog-owned by `recorder` and consumed by both
  `exec` (`RecorderConfig`) and `recorder` (`RecorderDaemonConfig`/`recd.json`).
- The production descriptor manifest keeps the `exec` row for
  `recorder-config` at `src/exec/generated/json_schema_validation.hpp`; the
  generator also emits the private mirror
  `src/recorder/generated/json_schema_validation.hpp` used by
  `src/recorder/recorder_daemon_config_json.cpp`, so no module includes
  another module's private generated header.
- Production validators therefore span 8 manifest owners and 9 generated
  files; ADR 0110 D1 and the production-validation guide list the recorder
  mirror.

### ValidationFailure representation

- Generated headers define owner-local `ValidationFailure` with bounded fixed
  buffers `char path[256]` and `char keyword[64]` (rather than the
  `const char*` pointer sketch in the initial design), keeping failures
  non-throwing and caller-owned.

### Verification follow-up

- Added `tests/contracts/json_schema_conformance_test.cpp::test_hostile_production_validators`
  covering oversized keys/paths, long strings and deeply nested JSON through
  every generated production validator, including fixed-buffer path truncation
  and NUL termination.
- Moved the production determinism scenario annotation to
  `tests/quality/json_contract_generated_gate_test.py::test_generated_output_is_deterministic`,
  which directly compares generated production header and manifest bytes
  across two runs.
- Clarified best-effort settings-loader validator evaluation in the
  production-validation guide.

## 2026-12-26 json-schema-enforcement archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `json-schema-enforcement` archive (append-only correction; see amendment.md):

- capabilities: 229
- requirements: 1838
- scenarios: 5540
- adrs: 110
- archived_changes: 402

## 2026-12-26 logging-config-encapsulation archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `logging-config-encapsulation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 230
- requirements: 1843
- scenarios: 5562
- adrs: 111
- archived_changes: 403

## 2026-12-26 validated-logger-config archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `validated-logger-config` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 231
- requirements: 1848
- scenarios: 5584
- adrs: 112
- archived_changes: 404

## 2026-12-26 config-api-guardrail archive fact refresh

Date: 2026-12-26
Status: accepted

Current repository facts after the `config-api-guardrail` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 232
- requirements: 1852
- scenarios: 5600
- adrs: 113
- archived_changes: 405

## 2026-12-27 metrics-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `metrics-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 233
- requirements: 1857
- scenarios: 5620
- adrs: 114
- archived_changes: 406

## 2026-12-27 tracing-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `tracing-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 234
- requirements: 1862
- scenarios: 5640
- adrs: 115
- archived_changes: 407

## 2026-12-27 chrono-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `chrono-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 235
- requirements: 1867
- scenarios: 5660
- adrs: 116
- archived_changes: 408

## 2026-12-27 com-spool-config-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `com-spool-config-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 236
- requirements: 1871
- scenarios: 5676
- adrs: 117
- archived_changes: 409

## 2026-12-27 app-settings-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `app-settings-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 237
- requirements: 1876
- scenarios: 5696
- adrs: 118
- archived_changes: 410

## 2026-12-27 retire-raw-config-api archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after `retire-raw-config-api` (append-only correction;
see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 238
- requirements: 1881
- scenarios: 5716
- adrs: 119
- archived_changes: 411

## 2026-12-27 encapsulate-loader-policy-configs archive fact refresh

Date: 2026-12-27
Status: accepted

Append-only fact correction after the `encapsulate-loader-policy-configs`
archive (see amendment.md). Current repository facts:

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 239
- requirements: 1886
- scenarios: 5736
- adrs: 120
- archived_changes: 412

## 2026-12-27 compress-public-surface archive fact refresh
Date: 2026-12-27
Status: accepted

Current repository facts after the `compress-public-surface` archive
(ADR 0122; append-only correction; see amendment.md):
- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 240
- requirements: 1891
- scenarios: 5756
- adrs: 121
- archived_changes: 413

## 2026-12-27 consolidate-json-schema-runtime archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `consolidate-json-schema-runtime` archive
(append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 241
- requirements: 1896
- scenarios: 5776
- adrs: 122
- archived_changes: 414

## 2026-12-27 split-test-suites-wave3 archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `split-test-suites-wave3` archive
(append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 242
- requirements: 1901
- scenarios: 5796
- adrs: 123
- archived_changes: 415

## 2026-12-28 sync-stale-docs archive fact refresh

Date: 2026-12-28
Status: accepted

Current repository facts after the `sync-stale-docs` change (append-only correction; see amendment.md):

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 275
- cli_tools: 23
- capabilities: 243
- requirements: 1906
- scenarios: 5816
- adrs: 124
- archived_changes: 416

## Successor archive correction (2026-12-28 compile-generated-schema-data)

Date: 2026-12-28
Status: accepted

The successor archive `compile-generated-schema-data` raised the current tree facts. Current values:

- modules: 19
- headers_total: 553
- headers_public: 500
- headers_detail: 53
- source_cpp: 283
- cli_tools: 23
- capabilities: 244
- requirements: 1911
- scenarios: 5836
- adrs: 125
- archived_changes: 417
