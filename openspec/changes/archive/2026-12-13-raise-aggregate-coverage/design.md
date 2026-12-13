# Design

## Context

The COM coverage run (denominator 39,620 lines) measures an 84.9 % aggregate
against a 95 % dated target. Uncovered lines by mass:

| module | covered/total | % | uncovered |
|---|---|---|---|
| tools | 2 568 / 5 408 | 47.5 | 2 840 |
| exec | 4 982 / 5 642 | 88.3 | 660 |
| hw | 748 / 1 287 | 58.1 | 539 |
| canopen | 1 681 / 1 968 | 85.4 | 287 |
| com | 2 391 / 2 613 | 91.5 | 222 |
| app | ~1 559 / 1 749 | ~89 | ~190 |
| sm | 876 / 1 040 | 84.2 | 164 |
| tail (metrics/recorder/chrono/tracing/phm/logging/hub) | — | 91–96 | ~800 |
| tools-hw | 0 / 58 | 0.0 | 58 |

95 % of 39 620 leaves a 1 981-line uncovered budget. `hw` + `tools-hw` consume
597 of it (deferred, per the "defer hardware" decision), so the coverable
modules must shed ~3 900 of their ~5 370 uncovered lines — i.e. land at ~96–97 %
collectively.

## Goals / Non-Goals

**Goals:**

- Raise the COM aggregate to 95 % and raise the `coverage.total` floor to 95.0.
- Move the modules in order of uncovered-line mass so the aggregate rises the
  fastest per test written.

**Non-Goals:**

- Do not raise `hw`/`tools-hw` coverage (deferred to the hardware work).
- Do not change the denominator rule, the exclusion table, or any spec.
- Do not lower any module floor.

## Decisions

### D1 — Order work by uncovered-line mass

Attack `tools` first (2 840 lines = 71 % of the gap), then `exec`, then
`canopen`/`sm`/`com`/`app`, then the tail modules. Each module group is
independently verifiable via the coverage report, so progress is visible after
each group.

- *Alternative*: work lowest-%-first (`tools`, `sm`, `canopen`) — same lead
  module, but misses the line-mass principle for `exec`; rejected.

### D2 — Hardware is the accepted tail, not an exclusion

`hw` + `tools-hw` (597 lines) fit inside the 5 % uncovered budget, so 95 % is
reachable without touching the denominator or the exclusion table. The coverable
modules over-perform to compensate.

- *Alternative*: exclude `hw`/`tools-hw` from scoring — a measurement change that
  would need ratchet rework and contradicts "re-include later"; rejected.

### D3 — Raise the aggregate floor once, at the end

Keep the floor at 82.0/79.7 (it already passes) while coverage rises, then set
it to 95.0 in a single ratchet change once the 95 % aggregate is measured. A
floor rise needs no ADR.

- *Alternative*: raise the floor incrementally (90, then 92, then 95) — more
  ratchet churn for no added safety; rejected.

### D4 — Tools: cover logic, not just more glue

The glue tests (help/hostile/safety) are already wired; the remaining `tools`
gap is the daemon logic. Prefer unit tests on tool-local logic extracted to the
library where possible, and subprocess tests for the `main.cpp` orchestration
paths that cannot move.

*Re-scope (2026-12-13, change `close-hygiene`).* Task 5.2 closed on the
aggregate criterion rather than its per-module stretch lines: with `tools` at
93.4 % non-COM / 91.4 % COM and `com` at 94.9 %, the 95.0/95.0 aggregate was
reached through the shared modules, and every enforced module floor passes, so
the stretch targets stay dated in `quality/ratchet.tsv` instead of blocking the
archive.

### D5 — Extract cold child-setup and pure suite helpers

The supervisor/child code is not visible to libgcov when it runs in a forked
process (`GCOV_PREFIX` is cached at process start, so a runtime prefix does not
isolate forks). Move the pure cold-path pieces into `detail` headers and cover
them in-process:

- `include/nexigen/exec/process/detail/child_setup.hpp` — cgroup, capabilities,
  credentials, resource limits, executable-trust and working-directory setup.
- `include/nexigen/exec/suite/detail/suite_helpers.hpp` — initial Function Group
  state, dependency-ordered termination, recovery/restart admission and the
  start-request outcome.
- `include/nexigen/exec/instance/detail/instance_stop.hpp` — group signalling, settle
  polling and exit-record finalization.
- `include/nexigen/exec/state/detail/state_client_helpers.hpp` — startup-config
  comparison and command selection.

The move is behavior-preserving; `execution_manager.cpp` and
`suite_supervisor.cpp` keep their call sites and runtime responsibilities.

### D6 — A module floor is per configuration

The COM build compiles a larger source set than the non-COM build: `app` gains
the iceoryx2 policies (1 072 → 1 749 lines) and `recorder` gains the COM drain
paths (2 636 → 2 821 lines). A single floor per module therefore cannot hold for
both builds. Keep the plain `coverage.module` row as the non-COM floor and add a
`coverage.module.com` row that only applies when `NEXIGEN_ENABLE_COM=ON`.

- *Alternative*: set one floor per module to the smaller of the two
  measurements. Rejected: it would lower the strict non-COM ratchet (`app`
  96.7 → 93.9) to accommodate a configuration the non-COM build never runs.
- *Alternative*: exclude the COM-only sources. Rejected: the change's non-goal
  forbids changing the denominator or the exclusion table.

Measurement (2026-12-10): `app` 93.9 % COM vs 96.7 % non-COM; `recorder` 96.0 %
COM vs 96.1 % non-COM.

## Risks / Trade-offs

- [The effort is large and multi-session] → task groups are independent and each
  leaves the aggregate monotonically higher, so partial progress is safe.
- [`tools` logic is unevenly testable] → prefer extracting to library modules
  (recorder/export) where the harness is ergonomic, as in `raise-tools-coverage`.
- [A module plateaus below its target] → reassess at the group boundary rather
  than forcing low-value tests for the last percent.

## Open Questions

- Whether `tools` can realistically reach 88 %+ or the aggregate must lean
  harder on `exec`/tail to compensate — resolved by the group-by-group re-measure,
  not a prerequisite to starting.
