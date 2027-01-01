# Proposal

## Why

After `decompose-tool-monoliths` (ADR 0143), `tools/nexigen-phmd/phmd_supervision.cpp`
is the largest remaining split tool translation unit at **931 lines**, just
above the ~900-line guideline. It still mixes four independent responsibilities
in one TU: status snapshot publication plus health draining; recovery/ack/
recorder/lifecycle event handling; identity-claim/security/attachment dispatch;
and fault-storage recovery/watchdog feeding. Splitting it now keeps the
`nexigen-phmd` decomposition wave coherent and brings every private phmd unit
below the line target without any behavior or public-surface change.

Baseline on clean `HEAD 7fceb77b`: 18 modules, 534 headers (480 public + 54
`detail/`), 276 `src/` `.cpp`, 22 CLI tools, 251 capabilities, 1,928
requirements, 5,931 scenarios, 142 ADRs, 438 archived changes; `header_ratio`
ceiling `0.9006` (480 public headers / 533 `.cpp`), ledger 2,704 rows.
`nexigen_phmd_runtime` already owns the private implementation sources and is
linked by both `nexigen-phmd` and `nexigen_phmd_internal_tests`; declarations
for the supervision functions already live in `phmd_state.hpp`, so the split
needs no new headers or target graph changes.

## What Changes

- Replace `tools/nexigen-phmd/phmd_supervision.cpp` with four focused private
  translation units in the existing `nexigen_phmd_runtime` static target:
  - `phmd_status.cpp` — status snapshot configure/initialize/refresh/publish,
    row fault/recovery/checkpoint marks, status-degraded logging, watchdog
    status refresh and health update/drain helpers;
  - `phmd_recovery.cpp` — recovery/ack/recorder-status channel open/drain,
    recovery expiry, lifecycle channel open/drain, `to_phm_lifecycle` and
    exhausted-process handling;
  - `phmd_claims.cpp` — claim channel open/drain, security-event publication and
    WaitSet attachment dispatch for checkpoints/ticks/health/claims/acks/
    lifecycle/recorder events;
  - `phmd_fault_recovery.cpp` — fault-storage open/poll checks, recovery-rule
    dispatch/application, unknown-group escalation, expired-status predicate
    and watchdog feeding.
- Move bodies, comments and anonymous helpers verbatim; keep every existing
  function declaration in `tools/nexigen-phmd/phmd_state.hpp` unchanged (no new
  header, no public/installed surface, no behavior/order/timing/atomic/layout
  change). No new helper extraction is expected; all moved bodies must retain
  CCN ≤ 12 target (hard gate 15).
- Update `tools/CMakeLists.txt` (`nexigen_phmd_runtime` source list),
  `tests/quality/fixtures/configure-baseline-com.tsv`
  (`nexigen_phmd_runtime SOURCES` row), and
  `tests/quality/standard_scenario_traceability_test.py`
  (`DECOMPOSED_TOOL_SOURCES` phmd group replacing `phmd_supervision.cpp` with
  the four new files) while preserving every assertion/scenario binding.
- Lower the shrink-only `header_ratio` ceiling in `quality/build-budget.tsv`
  from `0.9006` (480/533) to the measured value after the +3 net tool `.cpp`
  files (expected 480/536 = `0.8955`), governed by ADR 0144; remap the
  `phmd_supervision.cpp` tidy-baseline row (`bugprone-unchecked-optional-access`
  4 findings) onto the new files without increasing total findings; preserve
  all coverage floors (`coverage.file tools/nexigen-phmd/main.cpp 85.0` and
  module/total/branch floors) and both coverage tiers.
- Add ADR 0144 recording line counts/seam map/build-budget/tidy/coverage
  evidence and rejected alternatives; update ADR index, `CHANGELOG.md`,
  architecture/architecture-rules/quality-gates prose and active facts/records
  at archive closeout.
- **Out of scope:** no changes to other tool monoliths (next-tier files below
  1,300 lines), no new phmd features/flags/telemetry/log text, no public or
  tool-local API changes, no new CTest executable names, no threshold/budget
  relaxation beyond the shrink-only header-ratio ceiling update.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — behavior-preserving private translation-unit split with
`.openspec.yaml` `skip_specs: true`; all capability requirements/scenarios stay
unchanged.

## Impact

- **Performance/latency/memory:** zero runtime, hot-path, allocation or
  latency impact (`0 ns`, `0 bytes`); only translation-unit boundaries change.
  WaitSet/poll ordering, status publication cadence, logs/metrics, recovery and
  watchdog decisions, atomic memory orders and struct layouts remain identical.
  Local compile-time improvement from smaller private units is a development
  benefit, not a runtime claim.
- **Code/API:** private `.cpp` files only under `tools/nexigen-phmd/`; no
  `include/nexigen/`/`src/` change, no new header, no new module/target,
  public headers stay 480 public / 534 total, `source_cpp` stays 276, CLI
  count 22, privileges/contracts unchanged.
- **Tests/build:** `nexigen_phmd_runtime` and `nexigen_phmd_internal_tests`
  keep sharing the same source set; `phmd_internal_test.cpp` needs no new
  include/link change, and all `nexigen_phmd_*` suites remain the behavioral
  oracle. Only CMake source list, configure fixture and traceability source
  group/QA fact lists change; CTest names/assertions/bindings stay intact.
- **Docs/registries:** ADR 0144 + ADR index, `CHANGELOG.md`, active
  architecture/quality-gates/architecture-rules facts and archive closeout
  records. Baseline facts after archive: ADRs `142 -> 143`,
  archived_changes `438 -> 439`, everything else unchanged; ledger grows with
  implementation/archive snapshots.
