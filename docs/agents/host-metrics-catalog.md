# Host metrics catalog

Host-observable metrics are an external contract: probes emit L2 series,
`nexigen-metrics-bridge` converts them and emits L1/self/probe-health series,
and dashboards, history and the observer consume the names, kinds, units and
labels. The authoritative rule is rule 8.7 in
`docs/agents/architecture-rules.md`, the decision record is ADR 0105 and the
gate is `cmake/check_host_metrics_catalog.py`. The catalog is also the
`host-metric-catalog` row of `quality/platform-contracts.tsv` (ADR 0104).
Canonical L1 source facts and their bridge/observe mappings are registered
separately in `quality/host-facts.tsv` (`host-facts` platform contract,
`cmake/check_host_facts.py`, `docs/agents/host-facts.md`, ADR 0106); the
host-metrics catalog remains the single authority for external metric
names/kinds/units/labels while the host-facts registry binds every `l1` metric
to one canonical fact and its read-only source.

## Catalog schema

`quality/host-metrics.tsv` is a strict seven-column TSV. The first non-empty
line is `# catalog_version N` (a positive integer), followed by the exact
header:

```tsv
# catalog_version 1
# metric	kind	unit	source	labels	status	owner
cpu.usage_percent	statistics	percent	l1	source,entity	stable	tools/nexigen-metrics-bridge
```

Rows after the header are tab-separated and contain no surrounding whitespace:

- `metric`: unique name matching `^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$`.
- `kind`: one of `statistics`, `observable-counter-u64`,
  `observable-counter-double`, `state`.
- `unit`: non-empty, no whitespace (for example `count`, `bytes`, `percent`,
  `1`, `state`).
- `source`: one of `l1`, `l2`, `self`, `probe`.
- `labels`: a non-empty, unique, ordered comma-separated subset of
  `source,entity,cgroup,device` in that order; it must include `source` and
  `entity`.
- `status`: `stable` or `experimental`.
- `owner`: an existing module (`include/nexigen/<owner>`) or `tools/<tool>`.

Blank lines and full-line `#` comments after the header are ignored. Duplicate
names, malformed rows, unknown values, invalid labels, missing owners and
stale rows fail closed.

## Source extraction

The gate is compiler-free and statically extracts emitted metrics from the
owning production sources:

- `tools/nexigen-metrics-bridge/src/metric_catalog.cpp`: entries of
  `kL1Catalog` (name, unit, `BridgeMetricKind` mapped to catalog `kind`),
  `kSelfNames` (checked against `kSelfSuffixes`) as `self` rows, and
  `probe.*` state literals (`probe.lifecycle`, `probe.source.state`) as
  `probe` rows.
- `tools/nexigen-probe/src` production sources (excluding tests): C++ string
  literals matching `(pmu|resctrl|ebpf|nvme|gpu)\.[a-z0-9_]+` as `l2` rows.

Comparison is two-way: an emitted metric without a row fails naming the
metric, source file and owner; a registered row with no emitted
descriptor/name fails as stale; for `l1` descriptors the registered and
emitted kind and unit must match exactly. Source mismatches fail naming the
registered and emitted source.

## Stable and experimental lifecycle

- Every metric introduced by a new change starts `experimental` until its
  name, kind, unit and label schema are validated by consumers/tests; the
  initial catalog rows from ADR 0105 are `stable`.
- Promotion or any other status change is a row change: it needs a higher
  `catalog_version` (see below).
- Removing a metric, renaming it, or changing its kind, unit, source, labels
  or status is a breaking catalog change. Additions are allowed without a
  version bump and default to `experimental` unless explicitly promoted.

## Breaking change and version procedure

1. Decide whether the change is additive or breaking. Additive rows keep the
   current `catalog_version`, start `experimental`, and still must match the
   emitted source.
2. For any removed metric or changed `kind`, `unit`, `source`, `labels` or
   `status`, raise `# catalog_version N` above the committed baseline.
3. Update the `host-metric-catalog` row in `quality/platform-contracts.tsv`:
   raise `version` to the same `N` and set `marker` to `catalog_version N`,
   with a new accepted ADR naming `platform-contracts` and
   `host-metric-catalog` (ADR 0104 rules).
4. Record the compatibility/deprecation decision in the ADR and change
   proposal; keep emitted metrics, runtime behavior and public headers
   unchanged unless the change explicitly targets them.
5. Run the gate, fixture suite and contract gate:

```sh
python3 cmake/check_host_metrics_catalog.py --root . --report
python3 tests/quality/host_metric_catalog_gate_test.py
python3 cmake/check_contract_compatibility.py --root . --report
```

The gate exits `0` clean, `1` violation and `2` usage or read error. Its
baseline comes from `--baseline PATH` or `git show <git-ref>:<registry>`
(default `HEAD`); an explicitly supplied unreadable or malformed baseline is
exit `2`.

## Review checklist

- [ ] Every emitted metric has exactly one catalog row and every row is
      emitted from its declared source.
- [ ] `kind` and `unit` match the code descriptor; the label schema is the
      actual ordered subset (`source,entity` plus `cgroup`/`device` only where
      emitted) with no duplicates or unknown keys.
- [ ] New metrics are `experimental`; existing metrics keep their schema
      unless the change is intentionally breaking.
- [ ] A breaking change raises `catalog_version` and the matching
      `host-metric-catalog` platform-contract `version`/`marker`, backed by a
      new accepted ADR.
- [ ] `python3 cmake/check_host_metrics_catalog.py --root . --report`,
      `python3 tests/quality/host_metric_catalog_gate_test.py`,
      `python3 cmake/check_contract_compatibility.py --root . --report` and
      `scripts/run-quality-gates.sh` pass.

## Related records

- `docs/adr/0105-host-metric-catalog.md`
- `docs/adr/0104-platform-contracts-compatibility.md`
- `docs/agents/platform-contracts.md`
- `docs/agents/architecture-rules.md` section 8
- `docs/agents/quality-gates.md`
- capability `observe/host-metric-catalog`
