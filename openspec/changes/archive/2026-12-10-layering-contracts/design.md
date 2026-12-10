# Design

## Context

See `proposal.md` for the findings. Constraints that shape the approach:

- All modules share one `include/nexigen/<module>/` root. CMake targets already
  form an acyclic link graph, so the include graph is the only place a back-edge
  can hide; the gate must therefore read `#include` lines, not CMake.
- Several moved types are **zero-copy payloads** exchanged over iceoryx2
  (`StateAck`, `StateCommand`, `RecoveryRequest`, ...). They must stay
  trivially copyable and keep their layout. Under `-fno-rtti` the transport
  derives the service payload identity from the C++ type; a namespace change
  must be checked against that (see Risks).
- Precedent for safe moves exists: `fixed_writer`, `settings_io`, `affinity`
  moved into `core` behind forwarding shims, in a **named** namespace (not
  `core::detail`, to avoid a second bare `detail::` in test TUs). Tests already
  include private tool headers by path (`tests/tools/can_tool_common_test.cpp`),
  so a daemon-private header can still be tested.
- Mandates 9–11 (project context): every moved struct/enum keeps `to_string`,
  ADL `to_json`/`from_json` and `std::formatter`; ADL requires those functions to
  live in the type's *own* namespace, so they move with the type.
- AGENTS.md observability rule: this change adds no runtime entity. The gate
  reports on the tree only; no `OBS-*` scenario applies, no meter/logger is
  added, and no purity test is needed beyond the gate that already forbids
  `contracts` from depending on `logging`/`metrics`.

## Goals / Non-Goals

**Goals:**

- Zero un-baselined upward/same-rank includes and zero foreign non-core
  `detail/` includes in `include/` and `src/`, enforced mechanically.
- One place (`contracts`) for cross-module lifecycle and recovery vocabulary.
- Source compatibility for external consumers for at least one release.
- `docs/architecture.md` rules that read as the gate's rules.

**Non-Goals (follow-up changes):**

- `split-core-runtime`: separate vocabulary types from runtime mechanisms
  (`thread_management`, `shard_pool`, `worker_thread`, `spsc_ring_buffer`).
- `decompose-exec`: sub-areas for manifest/layout, supervision, state control;
  `application.hpp` and `telemetry_core.hpp` split.
- `per-module-cmake`: `src/<module>/CMakeLists.txt` with explicit link edges.
- `promote-core-shared-utilities`: public `core/json_field.hpp`,
  `core/fault_injection.hpp`, `core/int128.hpp` replacing 863 `core/detail`
  references. This change only baselines and caps them.
- Removing the shims (a later change once downstream consumers are updated).
- Any behavior change in `exec`, `sm`, `phm`, `app`, `tracing`, `hub`.

## Decisions

### D1. Rank table instead of an allow-list of edges

One integer per module in `cmake/layering.tsv` (`module<TAB>rank<TAB>note`). A
file may include only strictly lower ranks or its own module.

| Rank | Modules | Rationale |
|---:|---|---|
| 0 | `core` | vocabulary and primitives |
| 1 | `chrono`, `com` | time; transport (both depend on `core` only) |
| 2 | `contracts`, `diagnostics`, `logging`, `metrics`, `tracing` | shared payloads; telemetry |
| 3 | `recorder`, `phm`, `sm` | recording; supervision; state management |
| 4 | `app`, `synchro` | application facade; synchronisation layer |
| 5 | `exec`, `hw` | execution manager; hardware adapters (`hw/can/com` uses `app`) |
| 6 | `hub`, `canopen` | read-only observatory; CANopen (uses `hw`) |

Same-rank edges are forbidden on purpose: they are the siblings that cause
cycles (`phm` ↔ `sm`, `logging` ↔ `tracing`). A real need for a same-rank edge
is a signal to extract a lower-ranked module, which is exactly what `contracts`
is. The 19 current violating includes all fall out of this table (`sm` → `exec`,
`phm` ↔ `sm`, `app` → `exec`, `tracing` → `exec`/`sm`, `metrics` → `hub`); the
3 `hw` includes are legal under it.

*Alternative:* explicit per-edge allow-list. Rejected: it records today's graph
instead of stating the intended one, and every new legal edge needs a tool edit.

*Alternative:* derive rank from CMake link order. Rejected: header-only
interactions and shared include root are exactly what CMake cannot see.

### D2. The gate reads `#include <nexigen/<module>/...>` lines

`cmake/check_layering.py` (Python 3, same conventions as `check_build_budget.py`)
scans `include/`, `src/`, `tools/`, `tests/`, `examples/`. Rank rules apply to
`include/` and `src/` only; `tools/`, `tests/` and `examples/` may include any
module but are still subject to the `detail/` rule (tools may include `detail/`
of the module their daemon wraps) and to "do not include a shim". The script
ignores includes inside `#if`-gated blocks only for ranking (it counts them,
because `NEXIGEN_ENABLE_COM` OFF must not hide a back-edge). Output format:
`file:line: <from> -> <to> (<include>)`.

Baseline: `cmake/layering-baseline.tsv` with
`file<TAB>line<TAB>rule<TAB>include<TAB>deadline<TAB>reason`, same dated,
shrink-only semantics as `cmake/tidy-baseline.tsv`; deadline `2027-03-31` to
match the release-bar horizon. `core/detail` is tracked as a per-module count
row (`rule=core-detail-count`) that may not increase.

### D3. `contracts` is rank 2 and header-only

Contents (moved headers, one type per header, mandate-conformant):

| New home | From |
|---|---|
| `contracts/app_state.hpp`, `application_state.hpp`, `state_result.hpp`, `state_ack.hpp`, `state_command.hpp`, `root_state_query.hpp` | `exec/` |
| `contracts/recovery_reason.hpp`, `recovery_action.hpp`, `recovery_outcome.hpp`, `recovery_request.hpp`, `recovery_response.hpp`, `recovery_ack.hpp` | `phm/` |
| `contracts/group_state_payload.hpp`, `recovery_notification.hpp`, `trigger_request.hpp`, `trigger_response.hpp`, `transition_result.hpp` | `sm/` |

`application_state.hpp` uses `com` event/node/service-name, hence `contracts`
ranks above `com`; it is the only member with a transport dependency, and it
needs `NEXIGEN_ENABLE_COM` as it does today. Pure-data members depend on `core`
only. `suite_state` stays in `exec` (its only consumers are `exec` and `hub`,
both above). Types with behavior (`StateClient`, `SupervisedEntity`,
`RecoveryAckTracker`, `StateManager`) stay with their owner; `app` including
`phm/supervised_entity.hpp` and `sm` client headers is legal because `app`
(4) is above `phm`/`sm` (3).

*Alternative:* put the payloads into `core`. Rejected: `core` would own
domain-specific lifecycle vocabulary and a `com` dependency (`application_state`).

*Alternative:* make `sm` the owner and have `exec` depend on it. Rejected: `exec`
would then sit under `sm`, reversing the documented flow where the execution
manager is the lifecycle authority, and `phm` would still need `sm`.

### D4. Shims keep source compatibility, then go away

Each old path becomes:

```cpp
// nexigen-shim: forwards to <nexigen/contracts/state_ack.hpp>
#pragma once
#include <nexigen/contracts/state_ack.hpp>
namespace nexigen::exec { using contracts::StateAck; }
```

Enum helpers (`to_string`, `from_string`, `to_json`, `from_json`) are found by
ADL in `nexigen::contracts`; `std::formatter` specialisations move with the type,
so aliases are sufficient. A repository-wide include of a shim fails the gate
(spec: "Forwarding shim headers are exempt..."), so internal code migrates in this
change; only `tests/contracts/shim_compat_test.cpp` and the packaging consumer
use shims. Removal is a later change gated on a documented deprecation window
(`docs/adr/0015-module-layering.md` records the window; proposed: one tagged
release).

### D5. Daemon logic leaves the library module

`tracing/detail/trace_daemon_session.hpp` (653 lines) moves to
`tools/nexigen-traced/trace_daemon_session.hpp`. Its only consumers are
`nexigen-traced` and `tests/tracing/trace_daemon_test.cpp`; the test includes it
by relative path as `tests/tools/can_tool_common_test.cpp` already does. `tracing`
(rank 2) then no longer needs `exec` or `sm`. The trace-daemon spec describes
behavior only and is unaffected.

*Alternative:* a new `traced` module. Rejected: one consumer, one header; a
module would add a rank row and CMake target for no reuse.

### D6. Small relocations that unblock the rank table

- `hub/detail/http_parse.hpp` → `core/http_parse.hpp`, namespace
  `nexigen::core::http_parse` (named, not `detail`). It is header-only and
  stdlib-only (the fuzz target keeps compiling it standalone). `hub` keeps a shim
  and the fuzz harness include is updated; `metrics` includes the `core` header.
- `app` → `chrono/detail/time_base_segment.hpp` and `time_base_seqlock.hpp` for the
  embedded time base: introduce a public `chrono/time_base_access.hpp` exposing
  only what `app` and the `chronod`/`traced` daemons need; the rest stays private.
- `hub` → `exec/detail/sys_helpers.hpp`: if the helpers are generic POSIX
  utilities, move to `core/sys_helpers.hpp`; otherwise duplicate nothing and
  expose the two used functions through an `exec` public header.
- `recorder` → `chrono/detail/domain_map.hpp`: promote to `chrono/domain_map.hpp`.
- `hw` → `recorder/schema_layout.hpp`: legal under D1 (`hw` rank 5 above
  `recorder` rank 3); no code change. `hw/can/com/can_client.hpp` → `app`:
  legal for the same reason.

### D7. Migration order inside the change

The gate lands first with a baseline that captures the 19 rank violations and 6 foreign-`detail` includes, so
every following step is checked and can only shrink the baseline. Order:
gate → trivial relocations (D6, D5) → contracts in three batches
(`exec`, `phm`, `sm`) → delete baseline rows → docs and ADR.

## Risks / Trade-offs

- **[Transport type identity]** Confirmed in task 3.1: for a plain payload the
  iceoryx2 type identity is
  `__cxx__abi__<typeid(T).name()>` (`iox2/internal/service_builder_internal.hpp`,
  `get_type_name_impl`), because a type without an `IOX2_TYPE_NAME` member and
  without an `iox2::TypeNameSpecialization` falls through to the mangled C++
  name. None of the moved payloads pins a name today (only the `hw/can` and
  `synchro` payloads do), so moving `exec::StateAck` to `contracts::StateAck`
  changes it to `N7nexigen9contracts...`. Publisher and subscriber built from
  different trees would not match the iceoryx2 service. Processes of one suite
  are always built from one tree and no payload is persisted, so mixed old/new
  binaries are the only exposure; recorded in the ADR and the release notes.
  `tests/contracts/payload_golden_test.cpp` pins the new mangled name for every
  moved payload so a later accidental move is caught.
  → If a moving payload ever needs wire compatibility across releases, it must
  define `IOX2_TYPE_NAME` before the move.
- **[Large mechanical diff]** about 45 files change includes and namespaces. →
  Three batches (`exec`, `phm`, `sm`), each green on Debug, Release, ASan, TSan
  and Clang `-Werror` before the next; shims keep unmigrated code compiling
  within a batch.
- **[Unqualified names break]** code inside `nexigen::exec` that wrote `StateAck`
  unqualified keeps working via the alias; code in other namespaces that relied
  on ADL of an `exec` type may now find functions in `contracts`. → Compile all
  trees plus `examples/` and the packaging consumer; the shim compatibility test
  pins `is_same_v` for each alias.
- **[Rank table disputes]** placing `hw` and `canopen` above `app`/`exec` is
  judgment, not law. → The table is data; changing a rank is a reviewed one-line
  edit in `cmake/layering.tsv`, and the ADR states the criteria (downward
  edges only, no siblings).
- **[Build-budget fan-in]** headers moving into a shared module may raise the
  fan-in of `contracts` headers. → `check_build_budget.py` runs in the same gate;
  the limit is 150 and none of the moved headers is included that widely today.
- **[Hidden `#if` back-edges]** an include guarded by `NEXIGEN_ENABLE_COM` could
  hide a violation in the default build. → The gate counts includes
  regardless of preprocessor guards (D2) and CI builds both COM modes.

## Migration Plan

1. Land the gate and baseline (no code moved); CI green.
2. Land D6 and D5 relocations, shrinking the baseline each commit.
3. Land `contracts` batch by batch; each batch moves the headers, leaves shims,
   migrates internal includes to the new path, removes baseline rows.
4. Update docs, glossary, ADR 0015.
5. Rollback: each batch is a self-contained commit; reverting restores the old
   headers (shims were the only new forwarders). The gate baseline absorbs a
   revert by re-adding the rows in the same revert.

## Open Questions

- Shim removal window (one release vs. date-based)? Does not change specs,
  approach or tasks; decided in the ADR.
- Whether `exec` system helpers used by `hub` belong in `core` or stay in `exec`
  behind a public header. Decided during task 3.3 after reading the two call
  sites; either choice leaves the rank table unchanged.
