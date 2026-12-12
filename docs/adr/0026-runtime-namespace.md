# ADR 0026 — The runtime module owns `nexigen::runtime`

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/runtime/`, `src/runtime/`, every file that names a
  runtime type, `cmake/check_module_namespace.py`,
  `cmake/module-namespace-exceptions.tsv`, `docs/architecture.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `CHANGELOG.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/runtime-namespace`
- **Gate:** `cmake/check_module_namespace.py` (`nexigen_module_namespace_gate`)

## Context

ADR 0024 introduced the rank-1 `runtime` module and moved the thread, worker,
shard, ring and affinity primitives into `include/nexigen/runtime/`, but kept
the declarations in `namespace nexigen::core` (design D2 of that change) and
recorded the rename as a follow-up. The module boundary was enforced by the
rank table and the target; the namespace was not. A reader of
`include/nexigen/runtime/` saw `core` in every declaration, the one place in
the tree where the directory and the namespace disagreed.

The baseline below was measured on 2026-12-12 with GCC 15.2.0, the flags used by
ADR 0018 (`-std=c++23 -O3 -DNDEBUG -fno-exceptions -fno-rtti -fsyntax-only`
plus `-DJSON_NOEXCEPTION=1 -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L`), the
headers via `-I include` and the pinned nlohmann include tree; each time is the
minimum of five runs. "Qualified uses" counts `core::`/`nexigen::core::`
spellings; "files" counts every source file that names the symbol.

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

Reproducibility, honestly stated: the qualified-use counts reproduce exactly
(192, 149, 65, 34, 30, 22, 17, 14, 12, 8, 3). The file counts reproduce within
the ±10 % band; `ThreadSpec` lands on 73 and `WorkerThread` on 15 against the
proposal's 75 and 17 because later edits touched two files. The affinity group
counts 76 in the same scan, one below the proposal's 77.

Standalone compile cost, before and after, measured back to back on the same
machine (15 runs each, median):

| Header | Before | After | Change |
|---|---:|---:|---:|
| `runtime/thread_management.hpp` | 0.150 s | 0.150 s | 0 % |
| `runtime/worker_thread.hpp` | 0.238 s | 0.236 s | −0.8 % |

Both are inside the ±5 % band the change requires. The include graph is
byte-for-byte unchanged, so the result is the expected one: a namespace is a
compile-time spelling, not a dependency.

## Decision

1. **Move the declarations to `nexigen::runtime`.** `CpuSet`, `ThreadSpec`,
   `SchedulingPolicy`, `ThreadApplyMode`, `ThreadApplyReport`, `WorkerThread`,
   `WorkerBody`, `SpscRingBuffer`, `ShardPool`, `ShardPoolState` and
   `WorkerTuning` are declared in `namespace nexigen::runtime` in the ten
   headers under `include/nexigen/runtime/`. The JSON and `std::formatter`
   companions travel with their types, because ADL resolves them in the type's
   associated namespace.
2. **Sub-namespaces follow the module.** `nexigen::core::affinity` becomes
   `nexigen::runtime::affinity`; the internal `thread_management_detail` becomes
   `nexigen::runtime::thread_management_detail`; the three `ThreadSpec` settings
   helpers become `nexigen::runtime::settings_io` (the module-agnostic
   `core::settings_io` stays where it is).
3. **The vocabulary specialisations stay in `core`.** `EnumTraits<SchedulingPolicy>`
   and `EnumTraits<ThreadApplyMode>` specialise the `core::EnumTraits` template,
   so they remain in `namespace nexigen::core` while naming
   `runtime::SchedulingPolicy` and `runtime::ThreadApplyMode`. This is the
   intended `runtime → core` rank edge, not a leftover.
4. **No alias, no shim.** The old spelling is removed outright. A
   `namespace nexigen::core { using runtime::ThreadSpec; }` re-export would keep
   the mismatch alive and force the new gate to exempt it; there is no release,
   so no shipped consumer pays for the move (ADR 0021 precedent).
5. **A namespace gate prevents the next drift.** `cmake/check_module_namespace.py`
   requires every top-level namespace block of an `include/nexigen/<module>/`
   header to be `nexigen::<module>` or a sub-namespace. A `std` block is always
   allowed, and a `nexigen::core` block only when it contains nothing but
   `EnumTraits` specialisations; anything else needs a dated reason in
   `cmake/module-namespace-exceptions.tsv`, which is shrink-only. The
   gate is wired into `scripts/run-quality-gates.sh`, the coverage job in
   `.github/workflows/ci.yml`, and CTest (`nexigen_module_namespace_gate` plus a
   self-test that reports `Skipped` without Python).

## Consequences

- Every qualified reference was rewritten module by module: `chrono`,
  `logging`, `metrics`, `tracing`, then `phm`, `sm`, `synchro`, `app`, `exec`,
  `hw`, `hub`, `canopen`, `recorder`, `com`, `contracts`, `diagnostics`, then
  `tools`, `tests`, `examples`, `benchmarks`. A `git grep` for the old
  `core::` spelling of any runtime symbol is empty, and no `using core::`
  re-export for a runtime symbol remains.
- Source-breaking only in spelling. No type name, member, behaviour, module
  rank, file layout or include path changed; the full `ctest` suite, the
  allocation traps, the latency gates, the packaging consumer and the
  `check_layering`/`check_link_graph` gates pass unchanged.
- The rename is atomic. Decision 4 forbids a compatibility alias, so a
  declarations-only commit cannot compile while call sites still spell the old
  namespace; the compiling state and the rollback unit are the whole rename
  (one revert).
- The exceptions file starts at two rows, both forward declarations of another
  module's types (`app/application.hpp`, the canopen observability detail). The
  runtime module needs no exception: its own body namespace is
  `nexigen::runtime` and the `EnumTraits` blocks are the permitted vocabulary
  case.
- The follow-up question from ADR 0024 is closed. The workflow follow-up still
  asks whether the namespace gate should extend to `src/`; `include/` remains
  the public surface and the evidence that matters.
