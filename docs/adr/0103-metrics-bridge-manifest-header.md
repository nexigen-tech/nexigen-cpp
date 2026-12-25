# ADR 0103: Metrics bridge manifest header — public `MetricsBridgeConfig`

- **Status:** Accepted
- **Date:** 2026-12-25
- **Change:** `nexigen-metrics-bridge`
- **Specs:** `exec/app-suite`, `exec/root-function-group`, `tools/nexigen-metrics-bridge`, `com/telemetry-spool`, `logging/iceoryx2-logger`
- **Decision:** Add one installed public header,
  `include/nexigen/exec/suite/metrics_bridge_config.hpp`, declaring optional
  `MetricsBridgeConfig` and `MetricsBridgeThreadsConfig` for the
  `metrics_bridge` suite-manifest section, plus its out-of-line JSON and
  validation unit `src/exec/suite/metrics_bridge_config.cpp`. The header raises
  the shrink-only build-budget measurements from `public_headers` 579 to
  **580** and from `header_ratio` 1.2561 to **1.2237** (measured 1.22362869, reported as 1.224);
  values are recorded in `quality/build-budget.tsv` with this ADR. The two
  extended existing public worker-config headers (`TelemetrySpoolConfig` and
  `Iceoryx2LoggerConfig`) and the new tool-local `tools/nexigen-metrics-bridge/`
  headers add no module, rank or installed-header exception. The JSON pair
  stays out-of-line under `JSON_NOEXCEPTION=1`; diagnostics redact the probe
  token path and every nested `ThreadSpec` validates before launch.
- **Gates:** `openspec validate nexigen-metrics-bridge --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  `python3 cmake/check_build_budget.py`,
  `python3 cmake/check_public_surface.py`,
  `python3 cmake/check_layering.py`,
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/nexigen-metrics-bridge`,
  `python3 cmake/check_traceability.py`, `python3 cmake/check_ratchet.py`,
  `python3 cmake/check_docs_links.py`, `python3 cmake/gen_scenario_map.py --check`
  and `scripts/run-quality-gates.sh`.
- **Follows:** ADR 0015, ADR 0023, ADR 0032, ADR 0077, ADR 0098, ADR 0101

## Context

`nexigen-metrics-bridge` is a suite-managed unprivileged process configured by
an optional `metrics_bridge` section in `SuiteManifest`. The Execution Manager
must validate that section before any process launches, serialize it as part of
the manifest, generate `<instance_dir>/settings/metrics_bridge.json`, and
expose the typed configuration to EM/state-client code and tests. That surface
requires a public value type under `include/nexigen/exec/suite/` rather than a
tool-local type: `SuiteManifest` is an installed public manifest type, so its
optional section's type must travel with it.

The change also adds one new public header and one compiled `.cpp`. Under the
shrink-only build budget (ADR 0023/0098), every raise of `public_headers` or
`header_ratio` needs a dated measurement record naming the exact new values, a
reviewed justification, and updated architecture indices. No existing helper
fits the manifest contract, and the two neighbouring worker configuration
headers (`com::TelemetrySpoolConfig`, `logging::Iceoryx2LoggerConfig`) are
extended in place rather than replaced by new headers.

## Decision

### D1. One public header with reviewed scope

Add `include/nexigen/exec/suite/metrics_bridge_config.hpp` containing only:

- `MetricsBridgeThreadsConfig` (`main`, `collector`, `logger`, `spool`
  `runtime::ThreadSpec` values) with `validate()`, `to_string()`, equality and
  `std::formatter`;
- `MetricsBridgeConfig` (`process`, optional probe endpoint/token path,
  `max_series`/`sample_interval_ms`/`publish_interval_ms`, `detail`,
  `lifetime_stats`, `threads`) with defaults/bounds, `validate()`,
  redacted `to_string()`, equality and `std::formatter`;
- strict, non-throwing ADL `to_json`/`from_json` pairs whose definitions live
  in `src/exec/suite/metrics_bridge_config.cpp` under `JSON_NOEXCEPTION=1`.

Manifest-dependent rules (RootFG process membership, dependency isolation,
CPU subset/background-pool checks, RT opt-in and non-zero CPU quota) stay in
`validate_suite_manifest`, not in this header. Runtime-only limits mirrored
into generated `metrics_bridge.json` come from `SuiteManifest`/`AppSpec` and
the unprivileged bridge's own `BridgeConfig`.

### D2. Measured budget delta

`cmake/check_build_budget.py` measures on this tree:

- `public_headers`: 579 → **580** (the single added manifest header);
- `header_ratio`: 1.2561 → **1.2237** (measured 1.22362869; 580 public headers / 474 `src/`+`tools/`
  translation units, due the added source unit);
- `json_reach_share` remains 1.7, `json_direct_carriers` remains 8 and
  `header_closure_over_50` remains 2.

`quality/build-budget.tsv` records both raised ceilings with this ADR. No
other public-surface row, public-surface exception, header-closure budget or
module rank changes. `TelemetrySpoolConfig::worker_thread` and
`Iceoryx2LoggerConfig::worker_thread` are additive fields with background-pool
fallback, validated in their existing compilation units.

### D3. Configuration and tool placement

The tool lives under `tools/nexigen-metrics-bridge/` with tool-local static
libraries and the `nexigen-metrics-bridge` executable, gated by
`NEXIGEN_BUILD_BRIDGE` (Linux/COM/tools only, default ON) and linking only
downward public modules plus the tool-only `nexigen_probe_protocol`. It
installs no headers, does not require `NEXIGEN_BUILD_PROBE`, and performs only
read-only host inspection. Generated config is written before launch only for
the configured RootFG process; absent section disables the bridge.

## Consequences

- `SuiteManifest` remains the single owner of bridge configuration and every
  consumer parses/validates the same strict public type.
- The public-header ceiling rises by one and is permanently recorded at 580;
  lowering it requires a later demotion ADR.
- The tool adds one CLI executable and one capability (`tools/nexigen-metrics-bridge`)
  with 39 scenarios, raising the repository facts to 22 CLI tools, 217
  capabilities, 1754 requirements, 5164 scenarios, 102 ADRs and 392 archived
  changes after archive.
- Runtime behavior, EM/PHM/recorder contracts and observer coordination are
  covered by `docs/metrics-bridge.md`, the bridge specs and tests; EM phases,
  PHM health/checkpoint channels, time-base retry and spool replay remain
  observable without a private log file.

## Verification

- Configure/build and targeted CTests run sequentially with `-j 64` in a COM
  Release tree (`NEXIGEN_BUILD_PROBE=OFF`, `NEXIGEN_BUILD_BRIDGE=ON`): bridge
  config, L1, L2, publisher, runtime integration, suite generation and EM
  gating suites pass; exec/app-suite/state-client regression suites pass.
- Configure-baseline fixtures were regenerated through
  `NEXIGEN_CONFIGURE_BASELINE` for COM and COM-free trees.
- Static gates and architecture-doc facts were checked after archive; no
  historical ADR, archive or exploration was rewritten.
