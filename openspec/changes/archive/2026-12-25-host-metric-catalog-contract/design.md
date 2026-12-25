# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD b48d19ab` (after
`logging-file-retention-placement`): 19 modules, 633 headers (580 public + 53
detail), 273 `src/` `.cpp`, 22 CLI tools, 218 capabilities, 1 758 requirements,
5 189 scenarios, 103 ADRs, 394 archived changes; scenario map 2 351 / 5 189 =
45.31 % (70 gates + 218 risk floors).

Current metric-emitting inventory measured from the tool code:

- `tools/nexigen-metrics-bridge/src/metric_catalog.cpp`: `kL1Catalog` 37
  descriptors (21 base + 16 optional detail) with name/unit/kind, `kSelfNames`
  19 `bridge.*` self counters, probe state mapping `probe.lifecycle` and
  `probe.source.state`;
- `tools/nexigen-probe/src` L2 emissions: 8 `pmu.*`, 3 `resctrl.*`, 5
  `ebpf.*`, 8 `nvme.*`, 5 `gpu.*` = 29 names;
- total initial registry rows: **87**.

Existing `quality/platform-contracts.tsv` has 10 contracts and allowed kinds
`service-name`, `pod-wire`, `binary-format`, `ipc-protocol`, `json-schema`.

## Goals / Non-Goals

**Goals:**

- One versioned catalog `quality/host-metrics.tsv` with exact metric metadata
  (kind, unit, source, labels, status, owner).
- One deterministic gate `cmake/check_host_metrics_catalog.py` that verifies
  code emissions against the registry, validates schema/labels/status, checks
  baseline versioning for breaking metric changes and synchronizes with the
  platform-contract row.
- Register the catalog as a platform contract (`host-metric-catalog`), extend
  contract kinds with `metric-catalog`, and add capability
  `observe/host-metric-catalog` with 7 testable scenarios, fixture test and
  traceability/risk rows.
- Keep emitted metrics, runtime behavior, public headers, CLI/tools and all
  existing thresholds/floors unchanged.

**Non-Goals:**

- No metric rename/addition/removal or label change in bridge/probe; only
  registry/gate/spec/docs.
- No code generator or build-time generated header in this change; the gate
  statically parses the fixed source tables/literals. A future change can
  generate typed tables from the registry once the contract is stable.
- No Prometheus/OpenMetrics exposition or external catalog endpoint; observer
  consumption remains out of scope (active `nexigen-observe`).
- No automatic semantic compatibility of `.nxrec` history beyond `version`/ADR
  policy; existing contract gate handles versions.

## Decisions

### D1. Catalog registry `quality/host-metrics.tsv`

```tsv
# catalog_version 1
# metric	kind	unit	source	labels	status	owner
cpu.usage_percent	statistics	percent	l1	source,entity	stable	tools/nexigen-metrics-bridge
...
```

Rules:

- first non-empty line must be `# catalog_version N` (N positive integer;
  `catalog_version 1` is the source marker for the platform contract), followed
  by the exact 7-column header;
- metric name `^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$`, unique;
- kind in `statistics`, `observable-counter-u64`,
  `observable-counter-double`, `state`; unit non-empty (no whitespace);
- source in `l1`, `l2`, `self`, `probe`;
- labels comma-separated unique ordered subset of
  `source,entity,cgroup,device`, must include `source` and `entity`;
- status `stable` or `experimental`;
- owner is an existing module (`include/nexigen/<owner>`) or `tools/<tool>`;
- initial rows: all L1/self/probe-state rows owned by
  `tools/nexigen-metrics-bridge` (labels derived from each descriptor's actual
  emission path: base `source,entity`, device-backed `source,entity,device`,
  detail/cgroup where emitted), all L2 rows owned by `tools/nexigen-probe`
  (`source,entity[,cgroup][,device]` as emitted by probe labels); all initial
  rows `stable` except newly introduced metrics start `experimental` in future
  changes.

### D2. Gate `cmake/check_host_metrics_catalog.py`

Compile-free deterministic check (`--root`, `--registry`, `--baseline`,
`--git-ref`, `--report`; exit 0 clean / 1 violation / 2 usage/read error):

1. Parse/validate `quality/host-metrics.tsv` per D1 and read
   `quality/platform-contracts.tsv` row `host-metric-catalog` (must exist,
   kind `metric-catalog`, source `quality/host-metrics.tsv`, version equal
   `catalog_version`, marker equal `catalog_version N`).
2. Extract emissions from code:
   - bridge `metric_catalog.cpp`: entries of `kL1Catalog` -> metric, unit,
     kind mapping (`Statistics`->`statistics`, `ObservableCounterU64`->
     `observable-counter-u64`, `ObservableCounterDouble`->
     `observable-counter-double`, `State`->`state`); `kSelfNames` ->
     `self` rows; probe-state names in bridge source (`probe.lifecycle`,
     `probe.source.state`) -> `probe` rows;
   - probe production sources (`tools/nexigen-probe/src`, excluding tests):
     string literals matching `(pmu|resctrl|ebpf|nvme|gpu)\.[a-z0-9_]+` ->
     `l2` rows.
   Compare sets both ways: emitted without row (unregistered metric) fails
   naming metric/source; registered row without emitted source fails naming
   stale row; for bridge L1 descriptors compare kind and unit exactly, failure
   names metric/registered/emitted values.
3. Baseline `quality/host-metrics.tsv` (`--baseline` or git show `<git-ref>`):
   removed metric or changed kind/unit/source/labels/status for an existing
   metric requires `catalog_version > baseline catalog_version`, else fails
   naming metric and both versions; additions allowed; unchanged rows pass.
4. Reject malformed rows, duplicate metric, unknown label, missing required
   labels, invalid status/owner, missing platform-contract row or version/marker
   mismatch; `--report` prints metric count and per-source counts.

### D3. Platform contract integration

- Add row to `quality/platform-contracts.tsv`:

  `host-metric-catalog	tools/nexigen-metrics-bridge	metric-catalog	1	quality/host-metrics.tsv	catalog_version 1	0105-host-metric-catalog.md`

- Extend `cmake/check_contract_compatibility.py` `ALLOWED_KINDS` with
  `metric-catalog`; update `docs/agents/platform-contracts.md` kind list.
- ADR 0105 mentions `platform-contracts` and `host-metric-catalog` (required
  by platform-contract gate); any later catalog version bump must also update
  the platform contract row with a new ADR per rule 8.7 and ADR 0104.

### D4. Capability, tests, traceability and docs

- New capability `observe/host-metric-catalog` with one ADDED requirement
  (body 413 chars, 7 scenarios): unregistered emitted metric, stale registered
  metric, kind/unit mismatch, invalid labels, breaking change without version
  bump, platform-contract version mismatch, valid catalog passes.
- Add `tests/quality/host_metric_catalog_gate_test.py` (temp fixture trees;
  never mutates repository) with 7 `@scenario observe/host-metric-catalog#...`
  annotations, invoking the gate with fixture registry/source/contract files
  and baseline.
- Register `nexigen_host_metric_catalog_gate` (real root) and
  `nexigen_host_metric_catalog_gate_selftest` (fixture test) in both Python
  branches of `tests/CMakeLists.txt`; add
  `check_host_metrics_catalog` to `cmake/quality_gate_runner.py` `GATE_NAMES`
  near `check_contract_compatibility`.
- Add `observe/host-metric-catalog` row to `quality/traceability.tsv`
  (both test ids) and `quality/traceability-risk.tsv` (`standard`, floor
  `100.0`, 7/7 bound); regenerate `quality/scenario-map.tsv` and run
  `gen_scenario_map.py --root . --update-floors` at closeout per ADR 0099.
- Add/extend rule 8.7 wording in `docs/agents/architecture-rules.md` to name
  host metric catalogs as registered platform contracts; add AGENTS pointer;
  add `docs/agents/host-metrics-catalog.md` (catalog schema, source extraction,
  stable/experimental lifecycle, version/ADR procedure, review checklist);
  update `docs/agents/platform-contracts.md` kinds, `docs/agents/quality-gates.md`,
  `docs/metrics-bridge.md`, `docs/architecture.md`, `CHANGELOG.md`, generated
  facts, Russian `.doc`, and append-only `amendment.md`.
- Add ADR **0105** (Accepted, 2026-12-25) with initial metric inventory/counts,
  label/status policy, gate/baseline behavior, contract registration, rejected
  alternatives (keep literals duplicated, generator-only without gate,
  free-form metric names, auto-renaming, catalog endpoint now) and verification.
- Expected facts after archive: 19 modules, 633 headers (580 public + 53
  detail), 273 `source_cpp`, 22 CLI tools, capabilities 218 -> **219**,
  requirements 1 758 -> **1 759**, scenarios 5 189 -> **5 196**, ADRs
  103 -> **104**, archived changes 394 -> **395**.
