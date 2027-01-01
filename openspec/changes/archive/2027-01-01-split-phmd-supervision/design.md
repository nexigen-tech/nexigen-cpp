# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 7fceb77b` (`2027-01-01`):
facts `18/534/480/54/276/22/251/1928/5931/142/438`, ledger 2,704 rows,
`header_ratio` ceiling `0.9006` (480/533), clean worktree, no active changes,
matrix 8/8 PASS (193/343 tests), coverage non-COM 96.8%/86.2% and COM
95.6%/83.3%, tools 94.2%/81.2% and 94.0%/79.5%, tidy baseline 79 rows / 237
findings (20 in `include/`/`src/`).

`tools/nexigen-phmd/phmd_supervision.cpp` is 931 lines and is the largest
remaining split tool translation unit. It defines functions already declared in
`tools/nexigen-phmd/phmd_state.hpp` plus file-local anonymous helpers in two
hidden namespaces. Its line ranges mix:

- lines ~6–227: status snapshot configure, row marks, status-publication
  initialize/refresh/publish and degraded logging;
- lines ~228–285: health update/drain (`apply_health_update`,
  `drain_health_one`, `drain_health`);
- lines ~286–601: recovery/ack/recorder-status open/drain/expiry, lifecycle
  channel open/drain, `to_phm_lifecycle` and `handle_exhausted_process`;
- lines ~603–767: claim channel open/drain, security event publication and
  WaitSet attachment dispatch for checkpoints/ticks/health/claims/acks/
  lifecycle/recorder events;
- lines ~769–931: fault-storage open/poll checks, recovery-rule dispatch and
  application, unknown-group escalation, expired predicate and watchdog feed.

Constraints: `phmd_state.hpp` already declares every cross-TU phmd function;
the existing tool-private `nexigen_phmd_runtime` static library is linked
`PRIVATE` by `nexigen-phmd` and `nexigen_phmd_internal_tests`; no public or
`include/nexigen/` header is touched. `quality/build-budget.tsv` is shrink-only;
`cmake/tidy-baseline.tsv` has path-scoped findings for `phmd_supervision.cpp`;
`tests/quality/standard_scenario_traceability_test.py` aggregates assertions
across a source list that currently names `phmd_supervision.cpp`; configure
baseline fixtures pin `nexigen_phmd_runtime SOURCES`.

## Goals / Non-Goals

**Goals:**

- Remove the 931-line `phmd_supervision.cpp` monolith by moving its bodies
  verbatim into four cohesive private `.cpp` units inside the existing
  `nexigen_phmd_runtime` target, each target ≤ ~350 lines, with every function
  CCN ≤ 12 target (hard gate 15).
- Preserve every function declaration/signature in `phmd_state.hpp`, all
  behavior, loop/WaitSet/poll ordering, status/log/metric bytes, recovery and
  watchdog decisions, struct layouts and atomic memory orders.
- Keep all existing tests/CTest names/assertions/scenario bindings intact and
  update only source-list/CMake/configure/tidy/budget/traceability bookkeeping
  plus ADR 0144/docs.

**Non-Goals:**

- No new phmd feature/flag/telemetry/log message or behavior change; no new
  header/target/module/public surface; no change to `phmd_state.hpp`
  (unless a missing declaration is genuinely required, which would be called
  out in ADR 0144 and kept private).
- No changes to other monoliths, no test-suite redesign, no coverage/ratchet
  floor lowering, no budget increase.

## Decisions

### D1 — Four-file seam map under `tools/nexigen-phmd/`

Replace `phmd_supervision.cpp` with these private sources (all include
`"phmd_state.hpp"`; no new headers expected):

| New file | Responsibility | Source range in current monolith | Target size |
|---|---|---|---:|
| `phmd_status.cpp` | status snapshot configure/initialize/refresh/publish, row fault/recovery/checkpoint marks, `log_status_degraded`, watchdog status refresh, health update/drain helpers | lines ~6–285 | ≤ ~300 |
| `phmd_recovery.cpp` | `open_recovery`/`open_ack`/`open_recorder_status`, `drain_recorder_status`, `drain_acks`, `expire_recoveries`, `open_lifecycle`, `to_phm_lifecycle`, `handle_exhausted_process`, `drain_lifecycle` | lines ~286–601 | ≤ ~340 |
| `phmd_claims.cpp` | `open_claims`, `publish_security_event`, `drain_claims`, `handle_checkpoint_attachments`, `handle_tick_attachment`, `handle_attachment` | lines ~603–767 | ≤ ~190 |
| `phmd_fault_recovery.cpp` | fault-storage `check_fault_open`/`poll_fault_storage`, recovery rule `recover_unknown_group`/`dispatch_recovery_rule`/`apply_recovery`, `any_expired_status`, `feed_watchdog` | lines ~769–931 | ≤ ~190 |

Anonymous helpers move with the only unit that uses them (health helper with
`phmd_status.cpp`, lifecycle row helper with `phmd_recovery.cpp`, recovery-rule
helpers with `phmd_fault_recovery.cpp`); no anonymous symbol becomes shared
across TUs. Cross-unit calls (`handle_attachment` -> health/ack/claims/
lifecycle drains; `drain_lifecycle` -> `handle_exhausted_process`) continue
through the existing `phmd_state.hpp` declarations. If an existing declaration
is missing for a moved cross-unit call, add only that private declaration to
`phmd_state.hpp` with the same signature and record it in ADR 0144; do not add
a new header or alter public types.

### D2 — Behavior, layout and concurrency invariants

- Move bodies/comments verbatim; do not reorder statements in `run_loop`
  (`phmd_runtime.cpp`), WaitSet callbacks, `drain_health`, `apply_recovery`,
  `feed_watchdog`, status publication or recovery dispatch. The one documented
  exception is the behavior-equivalent optional-sample binding in
  `drain_claims` (`phmd_claims.cpp`), which eliminates one
  `bugprone-unchecked-optional-access` finding to keep the tidy baseline within
  the ≤ 79-row budget; ADR 0144 D2/D3 records the mapping and equivalence.
- Keep every `Session`/`TelemetryRuntime`/watch field, type, order,
  `alignas(64)`, size and `static_assert` unchanged; no new shard/capacity or
  per-thread state. Keep every `std::atomic` load/store/RMW/wait/notify with
  the exact `memory_order` and operand order currently present; no new mutex,
  lock, allocation or copy is introduced.
- Keep `phmd_state.hpp` structs and declarations unchanged in the normal case;
  no header is installed/public; public header count remains 480 public / 534
  total.
- CCN target ≤ 12 for every touched/new function; if a moved body is already
  over 12, extract a behavior-preserving helper in the same file without
  changing order/conditions; full hard gate stays 15.

### D3 — Build, fixtures, traceability and budgets

- `tools/CMakeLists.txt`: replace `nexigen-phmd/phmd_supervision.cpp` with
  `phmd_status.cpp`, `phmd_recovery.cpp`, `phmd_claims.cpp` and
  `phmd_fault_recovery.cpp` in the existing `nexigen_phmd_runtime` source list;
  no new target, include directory, link library, compile definition or install
  rule.
- `tests/quality/fixtures/configure-baseline-com.tsv`: update the
  `nexigen_phmd_runtime SOURCES` row in the same order; verify
  `nexigen_configure_equivalence` and any fixture tests that inspect the row
  pass. No `configure-baseline-nocom.tsv` phmd row exists because phmd is
  COM-only; leave that file unchanged unless the gate expects a corresponding
  update.
- `tests/quality/standard_scenario_traceability_test.py`: replace
  `tools/nexigen-phmd/phmd_supervision.cpp` in the `DECOMPOSED_TOOL_SOURCES`
  phmd group with the four new files (same grouping/aggregation semantics) so
  moved tool assertions remain guarded; verify the test passes.
- `quality/build-budget.tsv`: adding 4 `.cpp` while removing 1 raises the
  `header_ratio` denominator 533 → 536 while the numerator stays 480; lower the
  shrink-only ceiling from `0.9006` to the exact measured value (expected
  480/536 = `0.8955`) with ADR 0144 governing (`0144-split-phmd-supervision.md`).
  Do not change any other budget row or raise a ceiling.
- `cmake/tidy-baseline.tsv`: run the pinned clang-tidy configuration on the
  split phmd sources and remap the 4
  `tools/nexigen-phmd/phmd_supervision.cpp` /
  `bugprone-unchecked-optional-access` findings onto the actual new files;
  keep total findings ≤237 and production (`include/`/`src/`) findings ≤20; do
  not add/increase rows or silently delete findings.
- Coverage: keep `coverage.file tools/nexigen-phmd/main.cpp 85.0` and all
  module/total/branch floors; run both coverage tiers sequentially and verify
  `phm`/`tools`/total coverage does not fall below current floors; record
  measured line/branch counts in ADR 0144. `phmd_internal_test.cpp`,
  `nexigen_phmd_*` shell/helper tests and full matrix remain the oracle; no new
  CTest names or source-include changes are expected.

### D4 — ADR, documentation and archive closeout

Write ADR 0144 `docs/adr/0144-split-phmd-supervision.md` (Accepted
`2027-01-01`) with baseline/after per-file line counts, seam map, verify
commands/coverage/tidy/budget measurements, rejected alternatives (keep
`phmd_supervision.cpp` with comments, include fragments in one TU, create a
new library/header, split unrelated phmd units) and the fact that this is the
follow-up to ADR 0143's deferred largest-unit note. Update
`docs/adr/README.md`, `CHANGELOG.md`, `docs/agents/architecture-rules.md`
refinement log, active `docs/architecture.md` phmd paragraph and
`docs/agents/quality-gates.md` if it names the old file/ratio, ADR 0143 stays
frozen; refresh generated facts/quality summary and active docs at pre-archive
and archive closeout. `expected-facts.tsv` records computed baseline/after facts
(only `archived_changes` changes on archive; `adrs` reflects ADR 0144 once the
file exists per repository expected-facts convention; recompute actual values
at implementation time and verify `--check-change-facts`). No Doxygen changes
in `include/nexigen/` are expected; no Mermaid module-boundary change (tool
internal only).

## Risks / Trade-offs

- **[Hidden cross-TU helper dependency]** → Keep anonymous helpers in the
  owning new unit; all cross-unit calls use existing `phmd_state.hpp`
  declarations; compile `nexigen_phmd_runtime` + internal tests after each
  move; only add a private declaration to `phmd_state.hpp` if genuinely
  missing and record it.
- **[Behavior/order/atomic drift while moving code]** → Move verbatim, do not
  alter loop/callback order or atomic memory orders; snapshot diff of moved
  function bodies/lines; run all `nexigen_phmd_*` suites, internal tests, full
  matrix and both coverage tiers.
- **[Tidy/coverage baseline shifts]** → Run real clang-tidy to remap 4 findings
  without increasing totals; run both coverage tiers and verify floors,
  including `coverage.file tools/nexigen-phmd/main.cpp`.
- **[Header-ratio/configure/traceability fixture drift]** → Update
  `nexigen_phmd_runtime SOURCES` in CMake and configure baseline, update
  `DECOMPOSED_TOOL_SOURCES`, lower only the shrink-only header-ratio ceiling
  with ADR 0144, verify configure-equivalence and quality tests.
- **[Scope creep into next-tier tool files]** → Keep strictly to
  `phmd_supervision.cpp` split into four units; leave other monoliths for a
  separate wave.

## Migration Plan

1. Snapshot baseline line counts/test lists/coverage/tidy/fixtures and create
   `expected-facts.tsv`; confirm baseline static gates and `nexigen_phmd_*`
   tests.
2. Create `phmd_status.cpp`, `phmd_recovery.cpp`, `phmd_claims.cpp`,
   `phmd_fault_recovery.cpp` via behavior-preserving moves; remove
   `phmd_supervision.cpp`; update `nexigen_phmd_runtime` CMake source list and
   configure fixture; build/run internal and phmd shell/helper suites.
3. Update traceability source group, tidy baseline after clang-tidy, lower
   header-ratio ceiling, add ADR 0144/docs/facts; verify static gates and all
   affected quality tests.
4. Run `scripts/validate.sh --tier ci --j 64`, both coverage tiers, explicit
   probe build/tests remain unaffected, and the canonical eight-cell matrix
   sequentially; then archive and closeout facts/ledger/active docs and
   re-verify. Rollback is a normal revert (no API/behavior/data migration).
