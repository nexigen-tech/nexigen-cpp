# Proposal

## Why

`nexigen::core` is one module with two jobs and a single rank: it holds the
vocabulary every module speaks (`Result`, `ErrorCode`, `LogLevel`, concepts, settings
types) **and** the runtime primitives that only a few modules execute
(thread management, worker threads, shard pools, SPSC rings, affinity). Measured on
2026-12-12:

| Header | Lines | JSON | Direct includers |
|---|---:|---|---:|
| `core/thread_management.hpp` | 976 | no | **70** |
| `core/worker_thread.hpp` | 414 | **yes** | 13 |
| `core/thread_management_json.hpp` | 337 | yes | 14 |
| `core/shard_pool.hpp` | 868 | no | 4 |
| `core/spsc_ring_buffer.hpp` | 295 | no | 21 |
| `core/affinity.hpp` | 112 | no | 14 |
| `core/worker_tuning.hpp` | 112 | no | 7 |

Three consequences:

1. **The rank table cannot express the dependency.** Every module ranks above `core`, so a
   module that only needs `Result` is indistinguishable from one that starts worker threads.
   `core` is 100 % header-only (8 110 lines, no compiled unit), so the runtime code is parsed
   by every includer.
2. **JSON leaks back through the runtime.** `thread_management` was already split into a
   JSON-free header plus `thread_management_json.hpp`, but `worker_thread.hpp` includes both
   `result.hpp` and `thread_management_json.hpp`, so its 13 includers pay the 0.85 s JSON
   parse for a thread utility. Measured: `worker_thread.hpp` **1.04 s** standalone.
3. **A runtime change rebuilds the world.** Editing `thread_management.hpp` invalidates 70
   includers, because the module has no compiled unit to absorb the change.

## What Changes

- Introduce a **`runtime` module** (rank 1, depends only on `core`): `thread_management`,
  `thread_management_json`, `worker_thread`, `worker_tuning`, `shard_pool`,
  `spsc_ring_buffer`, `affinity`. Renumber `cmake/layering.tsv` so `core` stays 0, `runtime`
  is 1, `chrono`/`com` become 2 and every higher module shifts by one. The rank rule and the
  link-graph gate decide the new table; no code semantics change.
- **Compile the non-template bodies.** `affinity` (0 templates), `thread_management` (2
  templates, mostly free functions) and the non-template parts of `worker_thread` move their
  definitions into `src/runtime/`; the headers keep declarations and the inline hot-path
  primitives (`spsc_ring_buffer`, `shard_pool` templates stay header-only by construction).
- **Make `worker_thread` JSON-free.** Split its JSON surface into `worker_thread_json.hpp`
  (the pattern already used for thread management), so a thread utility does not pull
  `nlohmann`.
- Update every includer (70 + 20 + 14 + 14 + 13 + 7 files) to the new paths, delete the old
  paths (no release exists, so no shims), and extend the closure budget with the runtime
  headers.
- Update `docs/architecture.md`, `docs/agents/architecture-rules.md`, the glossary, and add
  an ADR with the before/after measurements.

Non-goals: changing `Result`/`ErrorCode`/concept semantics; moving `sink_pack`, `settings_io`,
`json_field` or `integrity` (they are vocabulary/utilities, not runtime); compiling
`spsc_ring_buffer` or `shard_pool` (their bodies are templates); touching the transport.

## Capabilities

### New Capabilities

- `core/runtime-boundary`: `core` owns vocabulary only; the runtime primitives live in a
  lower-rank `runtime` module that depends on `core`, compiles its non-template bodies, and
  keeps its JSON surface in separate `_json` headers so a runtime header is JSON-free.

### Modified Capabilities

None. `quality/module-layering` keeps its rules; the rank table gains a row and renumbers,
which is a data change, not a requirement change.

## Impact

- **Performance / latency / memory:** none at run time. The moved functions are the same
  functions; the hot-path primitives (`spsc_ring_buffer`, `shard_pool`) stay inline in
  headers. No allocation, atomic or memory-order change.
- **Compile time (baseline → measured, ADR 0024):** `worker_thread` 0.94 s → 0.24 s;
  `thread_management` 0.38 s → 0.15 s; `affinity` 0.38 s → 0.06 s; `thread_management_json`
  0.98 s → 0.80 s; `shard_pool` 0.42 s and `spsc_ring_buffer` 0.15 s unchanged;
  `worker_tuning` is a constexpr-only header with no measurable standalone cost. The
  planning estimate of a 25–35 s full-build saving did not reproduce: the 15 affected
  `src/` TUs measured 18.48 s → 17.18 s single-core, because includers overlap and the PCH
  already absorbs JSON. The structural win is that editing `src/runtime/*.cpp` no longer
  rebuilds the 70 translation units that include the declaration header.
- **Observability:** none. No runtime event, metric or log changes; the module move does not
  cross the runtime/service telemetry boundary.
- **APIs:** include paths change (`nexigen/core/thread_management.hpp` →
  `nexigen/runtime/thread_management.hpp`); namespaces stay `nexigen::core` unless the move
  explicitly renames them (decision in `design.md`). No release exists, so no shim.
- **Code:** new `include/nexigen/runtime/`, `src/runtime/`, `src/runtime/CMakeLists.txt`,
  `cmake/layering.tsv` (new row + renumber), `cmake/link-targets.tsv`, every includer of the
  seven headers, `cmake/header-closure-budget.tsv`.
- **Docs:** ADR, `docs/architecture.md` (rank diagram, module list), architecture rules
  (rank 1 row), GLOSSARY.
