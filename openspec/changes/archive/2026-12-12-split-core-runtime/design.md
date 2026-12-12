# Design

## Context

See `proposal.md` for the measured table. Constraints:

- `cmake/layering.tsv` is integer-ranked. Inserting a module means renumbering every row above
  it; that is data plus a reviewed edit, and both the layering and link gates verify the result.
- `spsc_ring_buffer` and `shard_pool` are template-based hot-path primitives whose bodies must
  stay visible; `affinity` has no templates, and `thread_management` is mostly free functions.
- `thread_management` was already split into a JSON-free header plus
  `thread_management_json.hpp`; the pattern exists and only `worker_thread` broke it.
- Namespaces: moving files does not have to rename namespaces. Keeping `nexigen::core` for the
  moved types avoids touching every call site beyond the include path, but leaves a module
  named `runtime` whose namespace says `core`. Both are defensible; see D3.
- No release exists (`git tag` empty), so old paths can be removed instead of shimmed, as with
  `shim-removal`.

## Goals / Non-Goals

**Goals:**

- The rank table expresses "runtime depends on vocabulary, not the reverse".
- A JSON-free, mostly compiled runtime surface.
- A measured compile-time reduction, especially for the 70 `thread_management` includers and
  the 13 `worker_thread` includers.

**Non-Goals:**

- Compiling `spsc_ring_buffer`/`shard_pool` templates.
- Moving `sink_pack`, `sink_io`, `settings_io`, `json_field`, `integrity` (vocabulary and
  utilities, not runtime).
- Changing the public semantics of any runtime operation.
- Introducing a `nexigen::runtime::detail` layer; the module is flat (7 headers).

## Decisions

### D1. The module is called `runtime`, rank 1

`cmake/layering.tsv` becomes:

| Rank | Modules |
|---:|---|
| 0 | `core` |
| 1 | **`runtime`** |
| 2 | `chrono`, `com` |
| 3 | `contracts`, `diagnostics`, `logging`, `metrics`, `tracing` |
| 4 | `recorder`, `phm`, `sm` |
| 5 | `app`, `synchro` |
| 6 | `exec`, `hw` |
| 7 | `hub`, `canopen` |

The shift is mechanical; the gates catch a missed row. *Alternative:* keep `core` at rank 0
and give runtime a fractional/paired rank. Rejected: the table is integer by design and
"same rank" means "sibling", which is exactly what runtime must not be for its users.

### D2. Namespace stays `nexigen::core` in this change

The moved types keep their namespace (`nexigen::core::WorkerThread`, `core::ThreadConfig`, ...)
so the change is an include-path move, not a call-site rewrite. The module boundary is
enforced by the rank table and the target, not by the namespace.

*Alternative:* rename to `nexigen::runtime`. Cleaner long-term, but it touches every call site
and every spec sentence, and the two goals are separable. Recorded as a follow-up if the
mismatch proves confusing.

### D3. What is compiled and what stays inline

| Header | Move to `src/runtime/` | Stays inline |
|---|---|---|
| `affinity.hpp` (0 templates) | all definitions | — |
| `thread_management.hpp` (2 templates) | non-template free functions and statics | the 2 EnumTraits tables |
| `worker_thread.hpp` (7 templates) | non-template members and `probe_thread_spec` | template members |
| `worker_thread_format.hpp` | — | the `std::formatter` template |
| `thread_management_json.hpp`, `worker_thread_json.hpp` | JSON pairs for non-template types | template pairs |
| `thread_spec_settings_json.hpp` | the three `ThreadSpec` settings helpers | — |
| `spsc_ring_buffer.hpp`, `shard_pool.hpp` | — | everything (hot path) |
| `worker_tuning.hpp` | `apply_timer_slack` | constexpr tables |

The allocation-trap and latency gates are the guard that nothing on the recording path moved
behind a call that allocates or blocks.

### D4. Worker-thread JSON is split, not moved

`worker_thread.hpp` loses `nlohmann` and `thread_management_json.hpp`; its JSON form moves to
`worker_thread_json.hpp` and its `std::formatter` to `worker_thread_format.hpp`. Consumers that
serialise worker configuration or format a worker include the matching companion header.
Measured: `worker_thread.hpp` 0.94 s → 0.24 s.

### D5. Path migration without shims

Every includer is updated in the same series of commits (module by module: `runtime` first,
then `chrono`, `logging`, `metrics`, `tracing`, `phm`, `sm`, `synchro`, `app`, `exec`,
`packaging/tests`). No shim: no release ever exposed the old paths, and `shim-removal` set the
precedent that an unreleased path is simply moved. The changelog lists the moved headers.

### D6. Closure budget covers the new headers

`cmake/header-closure-budget.tsv` gains `runtime/thread_management.hpp`,
`runtime/worker_thread.hpp` and `runtime/affinity.hpp` with the post-change closures, so the
surface cannot regrow.

## Risks / Trade-offs

- **[Rank renumbering touches every row]** → mechanical, gate-verified; the task list treats it
  as one commit with no code changes.
- **[Moving non-template bodies out of line can hurt inlining]** → the moved operations are
  thread setup, affinity and worker lifecycle (cold path); the ring/pool inline primitives are
  untouched. Latency gates detect a regression.
- **[Namespace and module name diverge]** → accepted for this change, recorded as a follow-up.
- **[`worker_thread_json.hpp` becomes another header to include]** → the same cost the project
  already pays for `thread_management_json`; consumers that serialise are the only ones that
  need it.
- **[70 includers changed at once]** → module-by-module commits, each with a full build; the
  link gate reports the new edges immediately.

## Migration Plan

1. Add `runtime` to the rank table, targets and file sets; keep the old paths as thin
   re-export headers **inside the same commit series** (not installed) while includers move;
   delete them at the end of the series.
2. Move `affinity` and `thread_management` and compile their bodies; move
   `thread_management_json`.
3. Split `worker_thread` JSON, move the header and compile the non-template members.
4. Move `spsc_ring_buffer`, `shard_pool`, `worker_tuning`.
5. Update includers module by module (including the `ThreadSpec` settings helpers, which
   move from `core::settings_io` to `thread_spec_settings_json.hpp`); delete the temporary
   re-exports.
6. Re-measure, record the ADR, update docs and the closure budget.

## Open Questions

- Whether the namespace should become `nexigen::runtime` in a follow-up. Decided after living
  with the split for a cycle.
- Whether `integrity/` (crc32c, crc64, sha256) should follow `runtime`; it is a utility with no
  threading, so it stays in `core` unless measurements say otherwise.
