# ADR 0024 — A `runtime` module between `core` vocabulary and its users

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/runtime/`, `src/runtime/`, `cmake/layering.tsv`,
  `cmake/link-targets.tsv`, `cmake/header-closure-budget.tsv`, every includer of
  the seven moved headers, `docs/architecture.md`,
  `docs/agents/architecture-rules.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/split-core-runtime` (spec `core/runtime-boundary`)
- **Gate:** `cmake/check_layering.py` (`nexigen_layering_gate`; the
  `core-runtime-type` rule rejects a runtime type or affinity operation under
  `core`),
  `cmake/check_link_graph.py` (`nexigen_link_graph_gate`),
  `cmake/check_json_free.py` (`nexigen_json_free_gate`) and
  `cmake/check_header_closure.py` (`nexigen_header_closure_gate`).

## Context

`nexigen::core` carried two jobs at one rank: the vocabulary every module speaks
(`Result`, `ErrorCode`, `LogLevel`, concepts, settings types) and the runtime
primitives only a few modules execute (thread management, worker threads, shard
pools, SPSC rings, affinity). The rank table could not express "runtime depends
on vocabulary, not the reverse", and because `core` is header-only every
includer parsed the runtime bodies.

The baseline below was measured on 2026-12-12 with GCC 15.2.0
(`c++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0`), the release flags used by ADR 0018
(`-std=c++23 -O3 -DNDEBUG -fno-exceptions -fno-rtti -fsyntax-only` plus
`-DJSON_NOEXCEPTION=1 -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L`), the headers via
`-I include` and the pinned nlohmann include tree; each time is the minimum of
five runs. Includer counts are files under `include/`, `src/`, `tests/`,
`examples/`, `tools/` and `benchmarks/` that name the header. The closure is the
transitive project-header count from `cmake/check_header_closure.py` (the header
itself is not counted).

| Header | Standalone | Direct includers | Project closure |
|---|---:|---:|---:|
| `core/thread_management.hpp` | 0.38 s | 70 | 4 |
| `core/thread_management_json.hpp` | 0.98 s | 14 | 6 |
| `core/worker_thread.hpp` | 0.94 s | 13 | 9 |
| `core/affinity.hpp` | 0.38 s | 14 | 5 |
| `core/shard_pool.hpp` | 0.42 s | 4 | 3 |
| `core/spsc_ring_buffer.hpp` | 0.15 s | 21 | 2 |
| `core/worker_tuning.hpp` | < 0.01 s | 7 | 0 |

Reproducibility notes, honestly stated:

- `thread_management` (0.38 s), `affinity` (0.38 s), `shard_pool` (0.42 s) and
  `spsc_ring_buffer` (0.15 s) reproduce the numbers in the proposal within
  ±10 %. `worker_thread` reproduces in direction at 0.87–1.01 s (the proposal
  recorded 1.04 s; the table reports the median of five runs).
- `spsc_ring_buffer` has 21 direct includers, not 20: the count moved by one
  with the `add-can-monitor-view` tool.
- `worker_tuning` costs nothing measurable standalone: it is a 112-line
  constexpr-only header whose only includes are `<cstdint>` and
  `<sys/prctl.h>`. The proposal's 0.38 s row does not reproduce and is corrected
  here; the header still moves because it is runtime vocabulary, not because it
  costs parse time.

### Measured after the split

Same compiler, flags and date; the minimum of five runs for each header. The
`runtime/` path is the new module, the `core/` path no longer exists.

| Header | Before | After | Direct includers |
|---|---:|---:|---:|
| `thread_management.hpp` | 0.38 s | **0.15 s** | 70 |
| `worker_thread.hpp` | 0.94 s | **0.24 s** | 13 |
| `affinity.hpp` | 0.38 s | **0.06 s** | 14 |
| `thread_management_json.hpp` | 0.98 s | **0.80 s** | 14 |
| `shard_pool.hpp` | 0.42 s | 0.42 s | 4 |
| `spsc_ring_buffer.hpp` | 0.15 s | 0.15 s | 21 |
| `worker_tuning.hpp` | < 0.01 s | < 0.01 s | 7 |

Two reductions came from removing heavy transitive includes rather than from
moving bodies: `thread_management.hpp` used to include
`serialization_mandate.hpp` (which pulls `<format>`) without using it, and
`worker_thread.hpp` used to include `nlohmann/json.hpp` plus `<format>`. The
worker's `std::formatter` now lives in `runtime/worker_thread_format.hpp`, so
the main header parses at 0.24 s and its preprocessed output contains no
`nlohmann` header (verified with `-E | grep -c nlohmann` = 0).

**Full-build saving, measured honestly.** The proposal's 25–35 s single-core
model multiplied each header delta by its includer count. That model does not
reproduce: includers overlap (one TU often includes several moved headers) and
the project PCH already absorbs `nlohmann` and `<format>`. Compiling the 15
`src/` translation units that directly included a moved header with the release
flags and no PCH gives 18.48 s before and 17.18 s after — **1.3 s saved
single-core**. Tests, tools and examples add the same order again, so the real
full-build saving is a few seconds, not 25–35 s. The structural win is larger
than the wall-clock win: editing `src/runtime/thread_management.cpp` now
recompiles one object instead of invalidating the 70 translation units that
include the declaration header, and the module boundary prevents the runtime
primitives from re-entering `core`.

`spsc_ring_buffer` and `shard_pool` are moved **without body changes**: their
bodies are templates on the recording path and stay inline in the header
(measured closure 2 and 3 headers, unchanged). The allocation-trap and latency
gates are the guard that the move did not put an allocation or a lock behind a
call.

Three consequences motivated the change:

1. **The rank table cannot express the dependency.** Every module ranks above
   `core`, so a module that only needs `Result` is indistinguishable from one
   that starts worker threads.
2. **JSON leaks back through the runtime.** `worker_thread.hpp` included
   `thread_management_json.hpp` (and `nlohmann/json.hpp`), so its 13 includers
   paid the JSON parse for a thread utility.
3. **A runtime change rebuilds the world.** Editing `thread_management.hpp`
   invalidates 70 includers because the module has no compiled unit to absorb
   the change.

## Decision

1. Introduce a **`runtime` module at rank 1**, depending only on `core`:
   `thread_management`, `thread_management_json`, `worker_thread`,
   `worker_thread_json`, `worker_tuning`, `shard_pool`, `spsc_ring_buffer`,
   `affinity`, and the thread-spec settings helpers that `core::settings_io`
   used to own. Renumber `cmake/layering.tsv` so `core` stays 0, `runtime` is 1,
   `chrono`/`com` become 2 and every higher module shifts by one. The rank rule
   and the link-graph gate decide the table; no code semantics change.
2. The moved types keep the namespace `nexigen::core` in this change (design
   D2). The boundary is enforced by the rank table and the target, not by the
   namespace. Renaming is a recorded follow-up.
3. Move non-template definitions out of line into `src/runtime/`: `affinity`
   (all definitions), the non-template free functions and statics of
   `thread_management`, the non-template parts of `worker_thread`
   (`probe_thread_spec`), `worker_tuning::apply_timer_slack`, and the
   non-template JSON pairs of `thread_management_json`. `spsc_ring_buffer` and
   `shard_pool` stay inline: their bodies are templates on the recording path.
4. Make `worker_thread` JSON-free by splitting its JSON surface into
   `runtime/worker_thread_json.hpp` and its `std::formatter` into
   `runtime/worker_thread_format.hpp`, the companion-header pattern already used
   for thread management.
5. Move `core::settings_io`'s three `ThreadSpec` helpers (`read_core_mask_into`,
   `read_worker_spec`, `read_env_core_mask`) into the JSON companion
   `runtime/thread_spec_settings_json.hpp` (declarations) and
   `src/runtime/thread_spec_settings_json.cpp` (definitions). `core::settings_io`
   stays in `core` as a non-goal says; the only caller is `chrono`, which ranks
   above `runtime`.
6. Add the runtime headers to `cmake/header-closure-budget.tsv` and record the
   measured before/after in this ADR (task 5.2).

## Ranks after the change

| Rank | Modules |
| ---: | --- |
| 0 | `core` |
| 1 | **`runtime`** |
| 2 | `chrono`, `com` |
| 3 | `contracts`, `diagnostics`, `logging`, `metrics`, `tracing` |
| 4 | `recorder`, `phm`, `sm` |
| 5 | `app`, `synchro` |
| 6 | `exec`, `hw` |
| 7 | `hub`, `canopen` |

## Consequences

- Include paths change (`nexigen/core/thread_management.hpp` →
  `nexigen/runtime/thread_management.hpp`); namespaces do not. No release
  exists, so the old paths are moved rather than shimmed, following ADR 0021.
- No run-time behaviour, allocation or memory-order change. The hot-path
  primitives stay inline; the allocation-trap and latency gates are the guard.
- The new module has its own coverage floor in `quality/ratchet.tsv` and appears
  in `quality/build-budget.tsv` through the updated public-header count.
- `cmake/header-closure-budget.tsv` pins `runtime/affinity.hpp` (2),
  `runtime/thread_management.hpp` (2) and `runtime/worker_thread.hpp` (4), so
  the surface cannot silently regrow.
- Moving the runtime bodies out of `core` moves their branches with them: the
  measured `coverage.module core` line floor stays 97.4 %, while
  `coverage.branch core` drops from 89.0 % to the measured 88.5 % and the new
  `coverage.module runtime` (97.4 % lines, 90.1 % branches) pins the moved code.
  The `coverage.branch` and `coverage.module` rows in `quality/ratchet.tsv`
  name this ADR for that deliberate, code-move-only decrease.
