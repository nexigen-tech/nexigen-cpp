# ADR 0015 — Module layering gate and the shared `contracts` module

- **Status:** Accepted
- **Date:** 2026-12-10
- **Scope:** `include/nexigen/`, `src/`, `cmake/layering.tsv`,
  `cmake/layering-baseline.tsv`, `cmake/check_layering.py`
- **Change:** `openspec/changes/layering-contracts`

## Context

`docs/architecture.md` described the platform as a layered system with no
back-edges, but nothing checked that. The include graph carried 19 upward or
sideways includes across seven module pairs, closing a cycle through `app`,
`exec`, `hub`, `metrics`, `phm`, `sm` and `tracing`, plus six includes of
another module's `detail/` headers. The CMake link graph was acyclic — every
module shares one `include/` root — so the cycle compiled unnoticed.

The cause was vocabulary, not mechanism: `sm` spoke `StateAck`,
`StateCommand`, `ApplicationState` and `RootStateQuery`; `phm` and `sm`
exchanged recovery and group-state payloads. Those values live in a module that
happens to rank above their users, so each user reached upward.

## Decision

### Ranks: downward edges only, no siblings

`cmake/layering.tsv` declares one integer rank per module. A file under
`include/` or `src/` may include its own module and strictly lower ranks; a
same-rank include is a violation too. Siblings are what create cycles: `phm`
and `sm` each needed a payload from the other, and `logging`/`tracing` share
telemetry types.

| Rank | Modules |
| ---: | --- |
| 0 | `core` |
| 1 | `chrono`, `com` |
| 2 | `contracts`, `diagnostics`, `logging`, `metrics`, `tracing` |
| 3 | `recorder`, `phm`, `sm` |
| 4 | `app`, `synchro` |
| 5 | `exec`, `hw` |
| 6 | `hub`, `canopen` |

Placing `hw` and `canopen` above `app`/`exec` is a judgement: a hardware
adapter may name the application facade and the recorder schema layout it
serves. Changing a rank is a reviewed one-line edit of the table, not a tool
change.

### A `contracts` module, not an allow-list

The alternative was an explicit per-edge allow-list. It was rejected because it
records today's graph instead of the intended one, and every new legal edge
would need a tool edit. Extracting the shared vocabulary into `contracts`
(rank 2, above `core` and `com`, below every consumer) removes the reason for
the edge instead of permitting it.

`nexigen::contracts` owns the plain state and recovery payloads and enums:
`AppState`, `StateResult`, `StateAck`, `StateCommand`,
`InitialRootStateTransitionResultResponse`, `ApplicationStateReporter`,
`RecoveryReason/Action/Outcome/Request/Response/Ack`, `GroupStatePayload`,
`RecoveryNotification`, `TriggerRequest/Response`, `TransitionResult`, and the
reserved `RootFG` state vocabulary. Types with behaviour (`StateClient`,
`SupervisedEntity`, `RecoveryAckTracker`, `StateManager`, `RecoveryClient`,
`suite_state`) stay with their module. The module is header-only; only
`application_state.hpp` needs the transport, so `nexigen_contracts` links
`nexigen_com` when that module is enabled.

### The gate

`cmake/check_layering.py` reads `#include <nexigen/<module>/...>` lines in
`include/`, `src/`, `tools/`, `tests/` and `examples/`, applies the rank rule to
`include/` and `src/`, the foreign-`detail/` rule to `include/`, `src/` and
`tools/` (a tool may use the module it wraps; `core/detail` is counted), and
rejects inclusion of a marked shim outside the compatibility test. Output is
`file:line: from -> to (include)`.

Pre-existing violations are recorded in `cmake/layering-baseline.tsv`
(`file<TAB>line<TAB>rule<TAB>include<TAB>deadline<TAB>reason`). This is the same
dated, shrink-only baseline style as the tidy baseline and ADR 0010's honest
coverage baseline: the file records debt that may only be deleted, and an
expired row fails. The change drives every rank row to zero; only the
`core-detail-count` ceilings remain, pending the `promote-core-shared-utilities`
follow-up.

`tools/nexigen-traced/trace_daemon_session.hpp` moved out of the library into
the daemon's own sources, so `tracing` no longer names `exec` or `sm`. Small
relocations cleared the foreign-`detail/` edges: `core/http_parse.hpp`,
`chrono/time_base_access.hpp`, `chrono/domain_map.hpp` and
`exec/sys_helpers.hpp`.

### Transport type identity

iceoryx2 derives a plain payload's identity as
`__cxx__abi__<typeid(T).name()>` when the type carries neither an
`IOX2_TYPE_NAME` member nor an `iox2::TypeNameSpecialization`
(`iox2/internal/service_builder_internal.hpp`). None of the moved payloads pins
a name, so `exec::StateAck` became `contracts::StateAck` with a different
mangled name and therefore a different iceoryx2 service identity.

This is safe here: every process of a suite is built from one tree and no
payload is persisted, so only mixed old/new binaries are exposed. If a payload
ever needs cross-release wire compatibility it must define `IOX2_TYPE_NAME`
before moving. `tests/contracts/payload_golden_test.cpp` pins the new mangled
names, sizes, alignments, offsets, text, JSON and formatter output.

### Shim deprecation window

Each old path keeps a marked forwarding shim (`// nexigen-shim: forwards to
<header>`) with `using` aliases, so external consumers compile unchanged for one
tagged release. Repository code must not include a shim; the gate enforces
that, except for `tests/contracts/shim_compat_test.cpp` and the packaging
consumer. Removal is a follow-up change after that window, recorded in
`TODO.md`.

### Coverage re-baseline

Moving the payload headers out of `exec` and the HTTP parser out of `hub`
changes the compiled line set those modules are scored on. The non-COM
`scripts/validate.sh --tier coverage` run measured `exec` at 93.3 and `hub` at
95.9; the committed floors were 93.4 and 96.0. The two `coverage.module` floors
are lowered to the measured values and name this ADR in their `adr` column, per
the `cmake/check_ratchet.py` escape hatch. The `coverage.module.com` rows are
unchanged: this change does not alter the COM source set.

## Consequences

- The include graph is mechanically downward-only; `docs/architecture.md` and
  the gate state the same rules.
- `quality/build-budget.tsv` records a higher header ratio (1.620) because the
  change adds 23 public headers (19 in `contracts` plus the promoted `chrono/domain_map.hpp`, `chrono/time_base_access.hpp`, `core/http_parse.hpp` and `exec/sys_helpers.hpp`); the 1.4 target date is unchanged.
- Follow-ups are tracked in `TODO.md`: `split-core-runtime`, `decompose-exec`,
  `per-module-cmake`, `promote-core-shared-utilities`, shim removal.

## Amendment — 2026-12-13

`promote-core-shared-utilities` closed, and the change
`gate-stale-layering-rows` tightened the `core-detail-count` rule to match.

A `core-detail-count` row is valid only while its module still includes a
`nexigen/core/detail/` header. The gate already failed an include without a row
and a count above its row; it now also fails a row whose module has no such
include as stale, and a duplicate row for one module by name. The count rule is
therefore symmetric: an include without a row and a row without an include both
fail, and the baseline can no longer hold dead permission.

The 16 remaining rows (73 allowed includes across 16 modules) were deleted. The
tree carried zero `core/detail` includes when the change landed, so
`cmake/layering-baseline.tsv` now contains only its header line. The `rank`,
foreign-`detail` and shim rules are unchanged.

## Amendment — 2026-12-13

The documented ranks are now machine-checked against this decision's table.
`cmake/check_architecture_docs.py` reads `cmake/layering.tsv` and verifies that
the module tables of `docs/architecture.md`, `docs/project-brief.md` and
`docs/project-overview-rus.md` state every module exactly once, in the `R<n>`
notation, with its real rank, and that the `docs/architecture.md` mermaid map
places every module under the subgraph whose label names its rank. The check
runs in `scripts/run-quality-gates.sh` and as
`nexigen_architecture_docs_gate`, and rule 1.5 in
`docs/agents/architecture-rules.md` is now `[now]`. The rank table remains the
sole authority; the documents are checked against it, never the reverse.
