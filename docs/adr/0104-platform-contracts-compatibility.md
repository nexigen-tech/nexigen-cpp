# ADR 0104: Platform contracts compatibility — registry, version markers and baseline gate

- **Status:** Accepted
- **Date:** 2026-12-25
- **Change:** `platform-contracts-compatibility`
- **Specs:** `quality/platform-contracts`
- **Decision:** Externally visible platform contracts are registered in the
  strict seven-column registry `quality/platform-contracts.tsv` (`contract`,
  `owner`, `kind`, `version`, `source`, `marker`, `adr`) and enforced by the
  deterministic, compiler-free gate `cmake/check_contract_compatibility.py`
  (rule 8.7, capability `platform-contracts`). The initial registry records the
  ten existing contracts at their current versions. Changing an existing row
  requires a version bump and a new ADR naming `platform-contracts` and the
  contract id; removal fails; every registered source marker must match the
  source file. No production code, header, API, target, threshold or floor
  changes.
- **Gates:** `openspec validate platform-contracts-compatibility --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_contract_compatibility.py --root . --report`,
  `python3 tests/quality/platform_contracts_gate_test.py`,
  `python3 cmake/quality_gate_runner.py --root .`,
  `scripts/run-quality-gates.sh`.
- **Follows:** ADR 0015, ADR 0091, ADR 0099, ADR 0102

## Context

The platform exposes durable contracts shared by separate processes, tools and
persisted files: run-scoped service naming (`Nexigen/<run_id>/...`), binary
status snapshots (`SuiteStatusSnapshot`, `PhmStatusSnapshot`,
`SmStatusSnapshot`, `RecorderStatus`), the `.nxrec`/manifest format
(`kFormatVersion`) and telemetry spool format, probe IPC/offline protocol
versions and their schema versions, and the `metrics_bridge` manifest JSON
contract and other settings schemas.

Recent platform waves made genuinely breaking changes — removing global
channel names (`run-scoped-platform-channels`), removing per-group SM state
fields and changing cgroup hierarchy (`platform-status-snapshots`) — without a
dedicated ADR or version/compatibility gate (rule 8.4 is still `[review]`). As
`nexigen-probe`, `nexigen-metrics-bridge` and the upcoming `nexigen-observe`
grow, independent binaries can drift to incompatible wire formats, service
names or snapshots without any gate seeing it.

## Decision

### D1. Registry schema and initial contracts

`quality/platform-contracts.tsv` starts with the exact header:

```tsv
# contract	owner	kind	version	source	marker	adr
```

The initial rows are:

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

Every row references this ADR (`0104-platform-contracts-compatibility.md`).
Each row names a unique contract id matching `^[a-z][a-z0-9-]+$`, an owner
that is a module (`include/nexigen/<owner>` exists) or `tools/<tool>` (the
directory exists), a kind in `service-name`, `pod-wire`, `binary-format`,
`ipc-protocol` or `json-schema`, a positive integer major version, an existing
repo-relative source file, a non-empty exact marker literal that must appear in
the source, and an existing ADR under `docs/adr/` whose text mentions both
`platform-contracts` and the contract id. Empty fields, surrounding
whitespace, duplicate ids, stale rows and malformed values fail.

### D2. Compatibility policy

- A new contract row is accepted when its owner, kind, version, source, marker
  and ADR are valid.
- An existing row that changes its version, source, marker, kind or owner must
  raise `version` above the committed baseline and reference a **new** ADR
  (different from the baseline row ADR) that names `platform-contracts` and
  the contract id.
- A version decrease fails explicitly naming the contract, old version and new
  version.
- Removing a contract present in the baseline fails; removal is a breaking
  contract change that requires a new policy ADR rather than a silent delete.
- An unchanged row passes when its source marker still matches.
- Minor compatible additions stay within the same contract row only while the
  behavior remains compatible; any marker or row change still requires the new
  ADR and version bump above.
- The baseline is loaded from `--baseline PATH` or
  `git show <git-ref>:quality/platform-contracts.tsv` (default `HEAD`); an
  absent baseline skips comparison, like the ratchet gate.

### D3. Gate semantics

`cmake/check_contract_compatibility.py` implements D1–D2 with `--root`,
`--registry`, `--baseline`, `--git-ref`, `--report` and `--self-test`; exit 0
clean, 1 violation, 2 usage or read error; no compiler, build tree or PyYAML.
Marker drift fails as `contract <id>: marker '<marker>' not found in <source>`;
removal fails as `contract <id> was removed; breaking contract removal requires
a new policy ADR`; changed rows fail naming contract, old/new version and ADR.
`--report` prints the contract count and each contract id.

The gate is wired into `cmake/quality_gate_runner.py`, CTest
(`nexigen_contract_compatibility_gate` and
`nexigen_contract_compatibility_gate_selftest` in both Python branches), the
fixture suite `tests/quality/platform_contracts_gate_test.py` binding all seven
scenarios, and the `quality/platform-contracts` traceability/risk rows
(`standard`, floor `100.0`). Rule 8.7 in
`docs/agents/architecture-rules.md`, the `AGENTS.md` pointer and
`docs/agents/platform-contracts.md` carry the policy and review checklist.

## Rejected alternatives

- **Review-only rule with no gate.** Rule 8.4 stayed `[review]` while breaking
  changes landed without an ADR or version bump; a prose-only rule cannot
  detect marker drift, removal or a missing ADR.
- **Per-contract check scripts.** They duplicate registry parsing, baseline
  comparison and diagnostics, and each new contract can forget one; one
  deterministic gate over one declarative registry keeps the policy auditable.
- **Automatic binary ABI/symbol scanner.** A compiler-dependent ABI diff would
  miss persisted formats, service names and JSON schemas, and would require a
  build tree in the fast static gate. Contract-specific golden tests remain the
  semantic authority; the gate pins versions, markers and ADR policy.
- **No deprecation path / silent removal.** Removing a contract row would let
  an old producer or persisted file break without a record; removal fails and
  requires a new policy ADR.
- **Registering every internal header.** Only cross-process, cross-tool or
  persisted contracts are externally visible; registering internal headers
  would turn ordinary refactoring into contract churn.

## Verification

- `python3 cmake/check_contract_compatibility.py --root . --report` lists the
  ten contracts and exits zero; `--self-test` passes.
- `python3 tests/quality/platform_contracts_gate_test.py` binds all seven
  scenarios with fixture trees and baseline files.
- `python3 cmake/quality_gate_runner.py --root .` and
  `scripts/run-quality-gates.sh` pass with the gate wired in.
- `openspec validate platform-contracts-compatibility --strict`,
  `openspec validate --specs --strict` and
  `openspec validate --archived --strict` pass.
