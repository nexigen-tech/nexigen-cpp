# Proposal

## Why

A suite manifest can declare CPU and memory budgets (`cpu_quota_us`/`cpu_period_us`,
`memory_max_mb`) that collectively exceed the machine's capacity, and the
Execution Manager launches the suite anyway. The resulting starvation and
out-of-memory conditions surface only at runtime, after processes have started.
There is no admission control: no machine-capacity model exists, and no
validation checks that the sum of declared budgets is satisfiable. This is the
gap behind safety traceability rows `RS_SAF_10008` and `RS_SAF_10028` ("no
accounting or admission control").

## What Changes

- Introduce a machine-capacity model (online CPU count and total memory),
  resolved from host queries by default with an optional per-machine override in
  the Machine Manifest.
- Add admission validation: before any process starts, the EM SHALL reject the
  manifest with `InvalidArgument` when the declared CPU bandwidth (accounted per
  CPU) exceeds the CPU capacity, or when the sum of cgroup memory budgets exceeds
  the machine memory.
- Keep the existing budget syntax validation unchanged; admission is an
  additional gate that runs over the already-validated resource groups.

## Capabilities

### New Capabilities

- `exec/admission-control`: the platform refuses to launch a suite whose declared
  resource budgets exceed machine capacity, resolved from the host or the Machine
  Manifest.

### Modified Capabilities

- `exec/machine-manifest`: a `Machine` gains optional capacity fields (CPU count
  and memory) that override the host-queried capacity.

## Impact

- **Code**: `MachineManifest`/`machine_manifest.cpp`; the suite validation path
  (`validate_suite_manifest` and/or the machine cross-check); `exec/resource-groups`
  budget resolution; `detail/cpu_validation.hpp` (the existing `sysconf` CPU query).
- **Performance / latency / memory**: cold-path only — admission runs once at
  manifest validation, before any process starts; no hot-path or runtime cost.
- **Dependencies**: none new.
- **Breaking**: none — admission is additive; manifests with no budgets, or
  budgets within capacity, validate exactly as before.
