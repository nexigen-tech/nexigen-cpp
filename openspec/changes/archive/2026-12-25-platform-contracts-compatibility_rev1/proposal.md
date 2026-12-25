# Proposal

## Why

The platform now exposes durable contracts shared by separate processes, tools
and persisted files, but there is no compatibility policy or mechanical check
for them:

- run-scoped service naming (`Nexigen/<run_id>/...`);
- binary status snapshots (`SuiteStatusSnapshot`, `PhmStatusSnapshot`,
  `SmStatusSnapshot`, `RecorderStatus`);
- `.nxrec`/manifest format (`kFormatVersion`) and telemetry spool format;
- probe IPC/offline protocol versions and their schema versions;
- `metrics_bridge` manifest JSON contract and other settings schemas.

Recent platform waves made genuinely BREAKING changes — removing global
channel names (`run-scoped-platform-channels`), removing per-group SM state
fields and changing cgroup hierarchy (`platform-status-snapshots`) — without a
dedicated ADR or version/compatibility gate (architecture rule 8.4 is still
`[review]`). As `nexigen-probe`, `nexigen-metrics-bridge` and the upcoming
`nexigen-observe` grow, independent binaries can drift to incompatible zoom
formats, service names or snapshots without any gate seeing it.

This change introduces a single contract registry, a deterministic
compatibility gate, a normative rule and ADR 0104. It records the existing
contracts at their current versions; it does not change runtime behavior.

Baseline on clean `HEAD 77804b8c` (after `nexigen-metrics-bridge`, ADR 0103):
19 modules, 633 headers (580 public + 53 detail), 273 `src/` `.cpp`, 22 CLI
tools, 217 capabilities, 1 754 requirements, 5 164 scenarios, 102 ADRs,
392 archived changes; `quality/scenario-map.tsv` 2 319 / 5 164 = 44.91 %
(70 ratchet gates + 217 risk floors).

## What Changes

- **Add `quality/platform-contracts.tsv`.** Strict seven-column registry
  (`# contract<TAB>owner<TAB>kind<TAB>version<TAB>source<TAB>marker<TAB>adr`)
  with the initial contracts:
  - `suite-channels` (`com`, `service-name`, v1, `run_scope.hpp`, marker
    `Nexigen/`);
  - `suite-status-snapshot` (`exec`, `pod-wire`, v1, `suite_status_app.hpp`,
    marker `kSuiteStatusVersion = 1U`);
  - `phm-status-snapshot` (`phm`, `pod-wire`, v1, `phm_status_snapshot.hpp`,
    marker `kPhmStatusVersion = 1U`);
  - `sm-status-snapshot` (`sm`, `pod-wire`, v1, `contracts/sm_status_snapshot.hpp`,
    marker `kSmStatusVersion = 1U`);
  - `recorder-status` (`recorder`, `pod-wire`, v1, `recorder_status.hpp`,
    marker `kRecorderStatusVersion = 1U`);
  - `recorder-format` (`recorder`, `binary-format`, v4, `wire_types.hpp`,
    marker `kFormatVersion = 4U`);
  - `telemetry-spool-format` (`com`, `binary-format`, v2, `telemetry_spool.hpp`,
    marker `kTelemetrySpoolVersion = 2U`);
  - `probe-ipc-protocol` (`tools/probe-protocol`, `ipc-protocol`, v1,
    `probe_protocol_version.hpp`, marker `std::uint16_t major = 1;`);
  - `probe-offline-format` (`tools/probe-protocol`, `binary-format`, v1,
    `probe_offline_snapshot_header.hpp`, marker
    `std::uint16_t format_version = 1;`);
  - `metrics-bridge-config` (`exec`, `json-schema`, v1,
    `metrics_bridge_config.hpp`, marker `struct MetricsBridgeConfig`).
  Every row references ADR `0104-platform-contracts-compatibility.md`.
- **Add `cmake/check_contract_compatibility.py`.** Deterministic, build-free
  gate (`--root`, `--registry`, `--baseline`, `--git-ref`, `--report`):
  - parses strict 7-column registry, validates id/owner/kind/version/path,
    duplicates, malformed values, existing source and ADR naming both
    `platform-contracts` and the contract id;
  - requires the exact `marker` literal to appear in the source file (drift
    fails naming contract/source/marker);
  - compares against the committed baseline (`git show` or `--baseline`):
    removed contract fails; any changed existing row requires a **new** ADR
    (different from baseline row ADR) and a version greater than baseline,
    else fails naming contract, old/new version and ADR; a version decrease
    fails; new rows are accepted with valid ADR/marker;
  - supports fixture baseline files; exit 0 clean / 1 violation / 2 usage or
    read error.
- **Wire the gate and tests.** Add `check_contract_compatibility` to
  `cmake/quality_gate_runner.py`; register
  `nexigen_contract_compatibility_gate` and
  `nexigen_contract_compatibility_gate_selftest` in both Python branches of
  `tests/CMakeLists.txt`; add fixture test
  `tests/quality/platform_contracts_gate_test.py` with 7 spec scenarios and
  `@scenario quality/platform-contracts#...` annotations. Add
  `quality/platform-contracts` traceability row
  (`nexigen_contract_compatibility_gate`,
  `nexigen_contract_compatibility_gate_selftest`) and risk row (`standard`,
  floor `100.0`, 7/7 bound scenarios); regenerate scenario map and run
  `gen_scenario_map.py --update-floors` at closeout per ADR 0099.
- **Rule 8.7, ADR 0104 and docs.** Add rule **8.7** to
  `docs/agents/architecture-rules.md` (platform contracts in
  `quality/platform-contracts.tsv` need version bump + new ADR for change;
  removal fails; source marker must match; `[now]` `check_contract_compatibility.py`)
  and an AGENTS.md Architecture pointer; add
  `docs/agents/platform-contracts.md` (registry schema, gate, compatibility
  policy, review checklist); add ADR **0104** (Accepted, 2026-12-25) covering
  registry scope, breaking-change protocol, rejected alternatives (prose-only
  rule, per-contract scripts, automatic binary ABI scanner, no deprecation
  path) and verification; update `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `CHANGELOG.md`, generated facts, Russian overview
  `.doc`, and append-only `amendment.md`.
- **Spec delta.** Add new capability `quality/platform-contracts` with one
  requirement `Platform contracts are versioned and changes require an ADR`
  (body 460 chars, 7 scenarios). Add `capabilities` 217 -> **218**,
  `requirements` 1 754 -> **1 755**, `scenarios` 5 164 -> **5 171**; ADRs
  102 -> **103** and archived changes 392 -> **393**. No production code,
  header/API, target, threshold or floor lowering.

## Capabilities

### New Capabilities

- `quality/platform-contracts`: registered platform contracts, exact source
  version markers, baseline-aware version/ADR enforcement and removal
  rejection (7 scenarios).

### Modified Capabilities

_None._

## Impact

- **Performance, latency, memory:** tooling/governance only; zero runtime
  effect (0 ns, 0 bytes), no production binary/header/API change. Gate is a
  cold Python TSV/source-marker check needing no compiler or build tree.
- **Tooling/tests:** `quality/platform-contracts.tsv`,
  `cmake/check_contract_compatibility.py`, fixture test
  `tests/quality/platform_contracts_gate_test.py`, two Python CTests in
  `tests/CMakeLists.txt`, `cmake/quality_gate_runner.py`;
  `quality/traceability.tsv`, `quality/traceability-risk.tsv`, regenerated
  `quality/scenario-map.tsv` and raised floors via `--update-floors`.
- **Specs/docs/records:** new `quality/platform-contracts` spec; ADR 0104 +
  `docs/adr/README.md`; rule 8.7 in `docs/agents/architecture-rules.md` +
  `AGENTS.md`; `docs/agents/platform-contracts.md`;
  `docs/agents/quality-gates.md`; `docs/architecture.md`; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries.
- **Gates:** `openspec validate platform-contracts-compatibility --strict`;
  `openspec validate --specs --strict` (218/0 after archive);
  `python3 cmake/check_contract_compatibility.py --root . --report` (10
  contracts) and its fixture test;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`
  (5 171 scenarios, options updated);
  `python3 cmake/check_traceability.py --root .` and `--self-test`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted quality tests; canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64`.
- **Expected facts after archive:** modules 19; headers 633 (580 public + 53
  detail); `source_cpp` 273; CLI tools 22; capabilities **217 -> 218**;
  requirements **1 754 -> 1 755**; scenarios **5 164 -> 5 171**; ADRs
  **102 -> 103**; archived changes **392 -> 393**.
