# Proposal

## Why

`8feb406` created the `runtime` module and moved the thread, worker, shard, ring and
affinity primitives into `include/nexigen/runtime/`. The module boundary is enforced, but the
namespace was deliberately left behind: every type in those ten headers is still declared in
`namespace nexigen::core`, and `runtime/affinity.hpp` carries the comment "the namespace stays
`core` in this change" with a pointer to ADR 0024. The result is the one place in the tree
where the module name and the namespace disagree:

- `include/nexigen/runtime/thread_management.hpp` declares `nexigen::core::ThreadSpec`,
  `nexigen::core::CpuSet`, `nexigen::core::SchedulingPolicy`, …
- `include/nexigen/runtime/worker_thread.hpp` declares `nexigen::core::WorkerThread<Body>`.
- `include/nexigen/runtime/affinity.hpp` declares `nexigen::core::affinity::pin_self`.

Every other module matches its directory (`nexigen::logging`, `nexigen::exec`,
`nexigen::contracts`, `nexigen::hw::can`, …). A new contributor reading
`include/nexigen/runtime/` sees `core` in every declaration and has to be told that this is
history, not design.

The rename is cheap **now**: there is no release tag, so no consumer exists, and the same
series already established that unreleased paths are moved, not aliased
(`shim-removal`, ADR 0021). Measured blast radius (2026-12-12):

| Symbol | Qualified uses | Files |
|---|---:|---:|
| `CpuSet` | 192 | 74 |
| `ThreadSpec` | 149 | 75 |
| `ThreadApplyReport` | 65 | 44 |
| `SpscRingBuffer` | 34 | 25 |
| `WorkerThread` | 30 | 17 |
| `ThreadApplyMode` | 22 | 17 |
| `SchedulingPolicy` | 17 | 15 |
| `ShardPool` | 14 | 5 |
| `WorkerTuning` | 12 | 10 |
| `ShardPoolState` | 8 | 3 |
| `WorkerBody` (concept) | 3 | 4 |
| `pin_self` / `self_affinity` | 77 | — |

About 550 qualified references, 34 test files, no behavior change.

## What Changes

- Move the runtime declarations from `namespace nexigen::core` to **`namespace nexigen::runtime`**,
  including the sub-namespaces (`nexigen::runtime::affinity`,
  `nexigen::runtime::thread_management_detail`).
- Update every reference in `include/`, `src/`, `tools/`, `tests/`, `examples/` and
  `benchmarks/` — module by module, one commit per group.
- Keep in `nexigen::core` what is vocabulary: the `EnumTraits` specialisations for
  `SchedulingPolicy` and `ThreadApplyMode` (a specialisation of a `core` template lives in
  `core`), `core::mandate`, `core::settings_io`, `core::SettingsDiagnostic`, `ErrorCode`,
  `Status`, `Result`.
- Add a **namespace gate**: a header under `include/nexigen/<module>/` may declare only names
  inside `nexigen::<module>` (or a sub-namespace of it). Existing exceptions are listed with a
  reason. This is what stops the next module from repeating the mismatch.
- Update `docs/architecture.md`, `docs/agents/architecture-rules.md`, the glossary, the
  changelog, and record the decision in ADR 0026.

Not changing: any type name, any member, any behavior, the module ranks, the file layout, or
the include paths.

## Capabilities

### New Capabilities

None — this is a pure source-level rename. The change opts out of spec deltas
(`skip_specs: true`), following the precedent of `rename-runner-to-execution-manager` and
`refactor-serialization-mandate`. The behavioral contract is unchanged; the machine-checkable
rule (namespace matches module) is captured as a gate and a scenario-like task, not as a new
capability.

### Modified Capabilities

None. `core/runtime-boundary` describes ownership and ranks, not namespaces.

## Impact

- **Performance / latency / memory:** none. Namespaces are compile-time only; the generated
  code, layouts, allocations and atomics are identical.
- **Compile time:** no measurable change; the include graph is unchanged. A ±5 % check is part
  of the tasks so an accidental include slip is visible.
- **Observability:** none.
- **APIs:** source-breaking only in spelling (`nexigen::core::ThreadSpec` →
  `nexigen::runtime::ThreadSpec`). No release exists, so nothing shipped depends on the old
  spelling. No alias is provided; an alias would keep the mismatch alive and the gates already
  forbid it.
- **Code:** 10 headers under `include/nexigen/runtime/`, 6 units under `src/runtime/`, and the
  ~100 files that reference the 11 symbols. A new `cmake/check_module_namespace.py`.
- **Docs:** ADR 0026, `docs/architecture.md`, `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.
