# Host facts

`tools/host-facts/` is the single build-tree-only read-only procfs/sysfs
collection layer for host/hardware tools (`nexigen-metrics-bridge` and
`nexigen-observe`). The authoritative rule is rule 3.7 in
`docs/agents/architecture-rules.md`; the decision record is ADR 0106; the
canonical fact registry is `quality/host-facts.tsv` (platform contract
`host-facts`) and the gate is `cmake/check_host_facts.py`.

## Source registry

`tools/host-facts/src/host_source_registry.cpp` holds `kHostSources`, an
explicit table of 28 read-only descriptors:

```cpp
{"proc.stat", "proc", "stat", true},
```

Every descriptor has a unique source id (`<root>.<name>`), a root (`proc` or
`sys`), a root-relative path without `..` or a leading `/`, and
`read_only=true`. The collector injects `proc_root`/`sys_root`; every open is
`O_RDONLY | O_CLOEXEC` and no write, unlink, chmod, mkdir or pwrite call is
allowed in `tools/host-facts/src/`.

## Fact registry schema

`quality/host-facts.tsv` is a strict eight-column TSV. The first non-empty
line is `# facts_version N` (positive integer), followed by the exact header:

```tsv
# facts_version 1
# fact	kind	unit	source	bridge_metric	observe_path	status	owner
cpu.usage_percent	statistics	percent	proc.stat	cpu.usage_percent	-	stable	tools/host-facts
cpu.model	text	text	proc.cpuinfo	-	cpu.model	stable	tools/host-facts
```

- `fact`: unique dotted lowercase name matching
  `^[a-z][a-z0-9_]*(?:\.[a-z0-9_]+)+$`.
- `kind`: `statistics`, `observable-counter-u64`,
  `observable-counter-double`, `state`, `text` or `inventory`.
- `unit`: non-empty, no whitespace (`percent`, `bytes`, `count`, `C`,
  `W`, `1`, `text`, `1/s`, ...).
- `source`: one or more comma-separated ids from `kHostSources`.
- `bridge_metric`: `-` or an exact `quality/host-metrics.tsv` metric id with
  `source=l1`; the registry `kind` must equal the catalog kind. All 37 `l1`
  metrics are mapped one-to-one.
- `observe_path`: `-` or a dotted key path under the observe `HostSnapshot`
  sections (`cpu`, `interrupts`, `sensors`, `inventory`) or top-level
  `sources`/`warnings`; the leaf must appear in the observe host-snapshot
  contract sources.
- `status`: `stable` or `experimental`.
- `owner`: exactly `tools/host-facts`.

Blank lines and full-line `#` comments after the header are ignored. At
least one consumer mapping must be non-`-`. The initial inventory is 71 facts:
37 bridge mappings, 46 observe mappings (12 shared bridge/observe facts plus
34 observe-only facts) and 28 sources.

## Adapter mapping rules

- `nexigen::tools::bridge::L1Collector` constructs
  `host::HostFactsCollector` with `enable_observe_rich=false` and
  `evaluate_warnings=false` and maps the snapshot to its 37 L1 metric names,
  labels, values, detail caps, ordering and availability/missing/malformed
  masks without direct procfs/sysfs opens.
- `nexigen::observe::HostCollector` maps the rich snapshot to the existing
  `HostSnapshot` `cpu`, `interrupts`, `sensors` and `inventory` JSON sections,
  source statuses (in the original order and refresh cadence), warning kinds
  and HTTP/SSE/UI/offline output.
- Both adapters must include a `nexigen/tools/host/` header and their tool
  CMake targets must link `nexigen_host_facts`; neither adapter may contain
  `::open(`, `fopen(`, `std::ifstream` or `/proc`/`/sys` path construction.
- Shared adapters may not emit a bridge metric literal absent from the
  registry; the gate fails closed on adapter literals without a mapping.

## Shared model and warnings

`HostFactsSnapshot` is bounded fixed-capacity data (fixed text and arrays, no
heap on the sample path). Per-source status carries id, path, availability and
error class `none|missing|permission|malformed|transient`; one degraded source
never aborts a sample. Slow observe sources (CPU 1 s, sensors 5 s, inventory
60 s) are cached in the collector; fast sources refresh each sample. Shared
threshold options (`irq_per_cpu_rate`, `irq_total_rate`,
`softirq_per_cpu_rate`, `imbalance_factor`, `imbalance_min_rate`, `rt_cpus`)
and the evaluator preserve `IrqRate`, `IrqImbalance`, `SoftirqRate`,
`RtCoreOverlap` and `SensorThreshold` warnings for IRQ/softirq rates,
imbalance, RT overlap, thermal/hwmon thresholds, EDAC and PCIe AER.

## Version and ADR procedure

1. Additions to the registry are allowed at the current `facts_version`.
2. Removing a fact or changing its `kind`, `unit`, `source`,
   `bridge_metric`, `observe_path` or `status` is breaking: raise
   `# facts_version N` above the committed baseline.
3. Update the `host-facts` row in `quality/platform-contracts.tsv`
   (`host-fact-model`, version `N`, marker `facts_version N`) and reference a
   new accepted ADR naming `platform-contracts` and `host-facts`.
4. Keep `quality/host-metrics.tsv` unchanged unless the change explicitly
   targets metric catalog compatibility (ADR 0105).
5. Run:

```sh
python3 cmake/check_host_facts.py --root . --report
python3 tests/quality/host_facts_gate_test.py
python3 cmake/check_contract_compatibility.py --root . --report
scripts/run-quality-gates.sh
```

## Review checklist

- [ ] Every bridge `l1` metric maps one-to-one to a registry row of the same
      kind; every observe fact has a valid section/path leaf; sources resolve
      to `kHostSources`.
- [ ] No adapter gained a direct procfs/sysfs open or path literal; both
      CMake targets link `nexigen_host_facts`.
- [ ] Shared sources stay read-only (`O_RDONLY`, no mutation primitives).
- [ ] Breaking row changes raise `facts_version`, update the `host-facts`
      platform contract row and add an accepted ADR.
- [ ] Fixtures are shared by shared, bridge and observe tests; no duplicate
      parser or fixture tree was introduced.

## Related records

- `docs/adr/0106-host-facts-layer.md`
- `docs/adr/0105-host-metric-catalog.md`
- `docs/agents/host-metrics-catalog.md`
- `docs/agents/platform-contracts.md`
- `docs/agents/architecture-rules.md` rule 3.7
- `quality/host-facts.tsv`
- capability `tools/host-facts`
