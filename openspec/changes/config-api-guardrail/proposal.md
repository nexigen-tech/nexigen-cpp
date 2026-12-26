# Proposal

## Why

`validated-logger-config` (ADR 0113) pinned the logging construction-config
surface with `quality/logging-config-api.tsv` (`# logging_config_api 2`) and
`cmake/check_logging_config_api.py`. The planned next waves (metrics, tracing,
chrono) have the same construction-config hygiene needs, and copying that
logging-named registry/gate/CMake/runner/test set per module would create four
near-identical registries and gates.

The logging-specific implementation is already generic in structure: it
parses a strict five-column TSV, extracts public data members from C++
structs, validates `member=-` validated types/factories, and checks a small
handful of module rules (nested policy composition, forbidden flat fields,
removed config headers). This change generalizes it **once** into
`quality/config-api.tsv` + `cmake/check_config_api.py` before metrics/tracing/
chrono waves add rows, migrating the existing logging rows and names without
losing any current check.

Baseline on clean `HEAD 57dc2372` (after `validated-logger-config`): 19
modules, 630 headers (577 public + 53 detail), 274 `src/` `.cpp`, 23 CLI
tools, 231 capabilities, 1 848 requirements, 5 584 scenarios, 112 ADRs, 404
archived changes; `quality/scenario-map.tsv` 2 746 / 5 584 = 49.18 % (70
ratchet gates + 231 risk floors); logging config registry v2: 6 types / 30 raw
members / 4 validated types / 6 headers; 13 platform contracts; 19 JSON
schemas.

## What Changes

- Replace `quality/logging-config-api.tsv` with unified
  `quality/config-api.tsv` (`# config_api 1`, columns
  `module`, `header`, `type`, `member`, `role`, `adr`). Migrate all 6 logging
  type entries (30 raw member rows + 4 validated-type rows) under module
  `logging` with unchanged ADR references (0112/0113).
- Replace `cmake/check_logging_config_api.py` with
  `cmake/check_config_api.py`: one strict parser/member extractor plus a
  data-driven per-module rules table (required nested members, forbidden flat
  fields, removed config headers, validated factory naming). Keep all current
  logging checks; support future module tables (metrics/tracing/chrono) without
  forking the gate.
- Rename fixture test/CTest/runner entries: `tests/quality/config_api_gate_test.py`,
  `nexigen_config_api_gate`, `nexigen_config_api_gate_selftest`,
  `check_config_api`; update both Python branches of `tests/CMakeLists.txt`,
  `cmake/quality_gate_runner.py`, `quality/traceability.tsv` logging row test
  ids and all docs/AGENTS/rule references; delete old gate/test/registry with
  no wrapper.
- Add new capability `quality/config-api` (4 requirements, 16 scenarios),
  traceability/risk rows, ADR 0114, `docs/agents/config-api.md`, rule 7.9
  update, quality-gates/architecture docs, changelog, generated facts/overview,
  Russian doc and amendments.
- No runtime code, public headers, `source_cpp`, CLI, schemas or platform
  contracts change.

## Capabilities

### New Capabilities

- `quality/config-api`: unified multi-module public construction-config
  registry, data-driven module rule table gate, CTest/runner migration,
  validated-type/factory guardrail, traceability and docs (4 requirements, 16
  scenarios).

### Modified Capabilities

_None in the new-capability delta; existing `logging/config-api` and
`quality/config-api`-related docs/traceability rows are updated in place for
the gate/registry rename._

## Impact

- **Performance/latency/memory:** tooling-only; zero runtime effect.
- **Tooling/tests:** new `quality/config-api.tsv`, `cmake/check_config_api.py`,
  `tests/quality/config_api_gate_test.py`; remove old logging registry/gate/
  test; update `tests/CMakeLists.txt`, `quality_gate_runner.py`,
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  scenario map/floors. Logging rows unchanged semantically.
- **Specs/docs/records:** new `quality/config-api` spec; ADR 0114;
  `docs/agents/config-api.md`; updates to `architecture-rules.md` rule 7.9,
  AGENTS, `logging-config-api.md`, `validated-logger-config.md`,
  `quality-gates.md`, `architecture.md`, CHANGELOG, facts/overview/Russian
  doc/amendments.
- **Gates:** `openspec validate config-api-guardrail --strict`;
  `openspec validate --specs --strict`; `check_config_api --report`
  (logging types 10, members 30, validated 4); fixture test; `check_ratchet`;
  `gen_scenario_map --check`; `check_traceability`; `check_architecture_docs`;
  `check_docs_links`; `scripts/run-quality-gates.sh`; sequential CI/coverage
  checks (full eight-cell matrix deferred to the final `app-settings-validation`
  wave).
- **Expected facts after archive (this wave, cumulative baseline + this
  change):** modules 19; headers 630 (577 public + 53 detail); `source_cpp`
  274; CLI 23; capabilities **231 -> 232**; requirements **1 848 -> 1 852**;
  scenarios **5 584 -> 5 600**; ADRs **112 -> 113**; archived changes
  **404 -> 405**.
