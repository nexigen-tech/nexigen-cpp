# Design

## Context

Baseline on clean `HEAD 77804b8c` (after `nexigen-metrics-bridge`, ADR 0103):
19 modules, 633 headers (580 public + 53 detail), 273 `src/` `.cpp`, 22 CLI
tools, 217 capabilities, 1 754 requirements, 5 164 scenarios, 102 ADRs,
392 archived changes; `quality/scenario-map.tsv` 2 319 / 5 164 = 44.91 %
(70 gates + 217 risk floors).

Existing externally visible contracts and their current code markers:

| Contract id | Owner | Kind | Version | Source | Marker |
|---|---|---|---:|---|---|
| `suite-channels` | `com` | `service-name` | 1 | `include/nexigen/com/pubsub/run_scope.hpp` | `Nexigen/` |
| `suite-status-snapshot` | `exec` | `pod-wire` | 1 | `include/nexigen/exec/suite/suite_status_app.hpp` | `kSuiteStatusVersion = 1U` |
| `phm-status-snapshot` | `phm` | `pod-wire` | 1 | `include/nexigen/phm/phm_status_snapshot.hpp` | `kPhmStatusVersion = 1U` |
| `sm-status-snapshot` | `sm` | `pod-wire` | 1 | `include/nexigen/contracts/sm_status_snapshot.hpp` | `kSmStatusVersion = 1U` |
| `recorder-status` | `recorder` | `pod-wire` | 1 | `include/nexigen/recorder/recorder_status.hpp` | `kRecorderStatusVersion = 1U` |
| `recorder-format` | `recorder` | `binary-format` | 4 | `include/nexigen/recorder/wire_types.hpp` | `kFormatVersion = 4U` |
| `telemetry-spool-format` | `com` | `binary-format` | 2 | `include/nexigen/com/telemetry_spool.hpp` | `kTelemetrySpoolVersion = 2U` |
| `probe-ipc-protocol` | `tools/probe-protocol` | `ipc-protocol` | 1 | `tools/probe-protocol/include/nexigen/tools/probe/protocol/probe_protocol_version.hpp` | `std::uint16_t major = 1;` |
| `probe-offline-format` | `tools/probe-protocol` | `binary-format` | 1 | `tools/probe-protocol/include/nexigen/tools/probe/protocol/probe_offline_snapshot_header.hpp` | `std::uint16_t format_version = 1;` |
| `metrics-bridge-config` | `exec` | `json-schema` | 1 | `include/nexigen/exec/suite/metrics_bridge_config.hpp` | `struct MetricsBridgeConfig` |

Previously breaking changes (run-scoped channel replacement, per-group SM
field removal, cgroup hierarchy change) had no compatibility gate, and rule
8.4 is `[review]`. This change records current state without changing any
format or behavior.

## Goals / Non-Goals

**Goals:**

- One contract registry `quality/platform-contracts.tsv` and one deterministic
  gate `cmake/check_contract_compatibility.py`.
- Any change to a registered contract requires a version bump and a **new**
  ADR naming the contract; removal fails; source markers must match the
  registry.
- Register all current platform contracts at their current versions and add
  `quality/platform-contracts` capability, rule 8.7, ADR 0104 and docs.
- Keep all existing behavior, headers, targets, counts and floors; only
  tooling/spec additions.

**Non-Goals:**

- No new binary format, wire layout, service name or schema change and no
  migration of old process data.
- No ABI/symbol diff or binary semantic scanner; the gate pins version
  markers/registry policy, while contract-specific golden tests remain the
  existing suites.
- No requirement that every internal C++ header be registered; only
  cross-process/persisted contracts listed above.

## Decisions

### D1. Registry grammar (`quality/platform-contracts.tsv`)

Strict TSV:

```tsv
# contract	owner	kind	version	source	marker	adr
suite-channels	com	service-name	1	include/nexigen/com/pubsub/run_scope.hpp	Nexigen/	0104-platform-contracts-compatibility.md
...
```

Validation:

- contract id: `^[a-z][a-z0-9-]+$`, unique; non-empty owner (`module` or
  `tools/<tool>`), owner path exists (`include/nexigen/<owner>` or `<owner>`
  directory);
- kind in `service-name`, `pod-wire`, `binary-format`, `ipc-protocol`,
  `json-schema`;
- version positive integer (major contract version; minor additions stay
  within the same contract row only when behavior remains compatible, but
  marker/row changes still require new ADR/version by D2);
- `source` existing repo-relative file (no `..`, not absolute); `marker`
  non-empty exact literal that must appear in `source`;
- `adr` is an existing `docs/adr/*.md` file whose text mentions both
  `platform-contracts` and the contract id (all initial rows reference ADR
  0104, which lists every contract id).

### D2. Gate `cmake/check_contract_compatibility.py`

Build-free Python check (`--root`, `--registry`, `--baseline`, `--git-ref`,
`--report`; exit 0 clean / 1 violation / 2 usage or read error):

1. Parse/validate registry (D1), report errors naming row/contract.
2. For each row, read `source` and require exact `marker` substring; drift
   fails `contract <id>: marker '<marker>' not found in <source>`.
3. Load baseline registry from `--baseline PATH` or
   `git show <git-ref>:quality/platform-contracts.tsv` (absent baseline skips
   comparison, like ratchet).
4. Compare by contract id:
   - contract absent from current while present in baseline -> error
     `contract <id> was removed; breaking contract removal requires a new
     policy ADR` (no row to carry exemption);
   - any existing row changed (version, source, marker, kind or owner) vs
     baseline requires: `version > baseline.version` AND current `adr` differs
     from baseline `adr` AND the ADR exists/mentions contract; otherwise error
     naming contract, old/new version and ADR, including explicit version
     decrease error;
   - unchanged row passes; new row requires valid ADR/marker per D1.
5. `--report` prints contract count and ids; `--self-test` optional fixture
   tests. No compiler/build tree/PyYAML.

### D3. Capability, traceability and floors

- New capability `quality/platform-contracts` (ADDED requirement body 460
  chars, 7 scenarios): new contract with marker/ADR, changed row needs new
  ADR-backed version, version decrease rejected, removal rejected, marker
  drift fails, malformed/stale row fails, unchanged contracts pass.
- Add `tests/quality/platform_contracts_gate_test.py` (temporary fixture
  trees; never mutates repository) with one `@scenario
  quality/platform-contracts#<heading>` per scenario, invoking the real gate
  with `--root`, `--registry`, `--baseline`; includes baseline row
  version-bump/ADR tests and source marker drift.
- Register `nexigen_contract_compatibility_gate` (real root) and
  `nexigen_contract_compatibility_gate_selftest` (fixture test) in both
  Python branches of `tests/CMakeLists.txt`; add `check_contract_compatibility`
  to `cmake/quality_gate_runner.py` `GATE_NAMES` near
  `check_public_surface`.
- Add `quality/platform-contracts` row to `quality/traceability.tsv` with both
  test ids and to `quality/traceability-risk.tsv` as `standard`, floor
  `100.0` (7/7 bound; reason "platform contract compatibility gate").
  Regenerate `quality/scenario-map.tsv` after archive and run
  `gen_scenario_map.py --root . --update-floors` per ADR 0099.

### D4. Rule 8.7, ADR 0104, docs and archive

- Add rule **8.7** to `docs/agents/architecture-rules.md` section 8:
  externally visible platform contracts are registered in
  `quality/platform-contracts.tsv`; an existing row changes only with a
  version bump and a new ADR naming the contract and `platform-contracts`;
  removal fails; source marker must match; `[now]`
  (`check_contract_compatibility.py`, ADR 0104). Add AGENTS.md Architecture
  pointer.
- Add `docs/agents/platform-contracts.md` (contract scope/kinds, registry
  schema, baseline/version rules, migration/ADR workflow, review checklist);
  add ADR **0104** (Accepted, 2026-12-25) with initial registry table,
  breaking-change protocol, rejected alternatives (review-only rule,
  per-contract scripts, automatic ABI/symbol scanner, no deprecation path,
  registering every internal header) and verification.
- Update `docs/agents/quality-gates.md` gate table/current state,
  `docs/architecture.md` contract/compatibility section, `CHANGELOG.md`,
  generated facts (`check_architecture_docs.py --root . --write` twice),
  `docs/project-overview-rus.doc`, and append-only `amendment.md` entries.
  While active, `expected-facts.tsv` `before` must match computed facts; if
  ADR 0104 is added before archive, rebase `before` `adrs` 102 -> 103 (after
  stays 103).
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 22 CLI tools, capabilities 217 -> **218**,
  requirements 1 754 -> **1 755**, scenarios 5 164 -> **5 171**, ADRs
  102 -> **103**, archived changes 392 -> **393**.
