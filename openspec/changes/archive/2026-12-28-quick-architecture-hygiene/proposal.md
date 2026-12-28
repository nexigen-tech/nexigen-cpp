# Proposal

## Why

Several small, low-risk architecture/hygiene defects remain after the recent
tooling and traceability changes. Each is quick to fix and independently
verifiable, and none requires a redesign:

- `cmake/json_contract_render.py` duplicates the private `_ident()` helper
  already owned by `cmake/json_contract_model.py` (the renderer split in ADR
  0127 left two identical copies);
- `include/nexigen/chrono/timestamp.hpp` exposes a mutable test-only global
  `inline bool g_clock_fault_for_test` in the public `nexigen::chrono`
  namespace, while the repository already has the shared
  `core::fault_injection::fault(FaultPoint::Chrono_clock_gettime)` hook used
  by `utc_offset.cpp`/`time_sync_monitor.cpp` and chrono tests; two injection
  mechanisms duplicate state and pollute the public header;
- `quality/traceability-risk.tsv` still has **21** rows with a stale
  `measured 0/N scenarios bound at baseline` reason despite non-zero floors
  (`app/policies`, `app/settings`, `logging/config-json`,
  `logging/console-logger`, `metrics/*`, `tracing/*`, etc.) after critical
  traceability closure refreshed only critical rows;
- ADR 0128 says in its summary that there were «No production API, header,
  schema, platform contract or build budget changes», while its own closure
  audit lists fixes in four public headers, five `src/` files and two tools
  files; ADR 0127/CHANGELOG also state `372` lines for
  `json_schema_compiled_data_ownership_test.py` although the file has `368`;
- `TODO.md` starts with a `2026-12-25` block claiming current coverage/TSan/
  flaky-matrix baseline failures, while all eight sequential matrix cells now
  pass and those claims are stale.

These are fast hygiene fixes with measurable documentation/code-quality gain
and minimal blast radius. They do not change production behavior, schemas,
contracts, public surface counts or budgets.

## What Changes

- **Generator helper deduplication.** Import `_ident` from
  `cmake/json_contract_model.py` in `json_contract_render.py` and delete the
  duplicate definition; add an AST/import guard in the new hygiene test and
  prove generated outputs/manifest remain byte-identical.
- **Unified chrono fault injection.** Remove `g_clock_fault_for_test` and its
  branch from the public `timestamp.hpp`; include
  `<nexigen/core/fault_injection.hpp>` and make `Timestamp::now()` consult
  `core::fault_injection::fault(FaultPoint::Chrono_clock_gettime)` (the
  production stub is `constexpr false`). Update the chrono tests
  (`chrono_test.cpp`, `chrono_provider_test.cpp`,
  `provider_counters_test.cpp`) to use the existing
  `chrono_fault_hook`/`set_fault_hook` mechanism only; preserve all existing
  `chrono/timestamp` and `chrono/stamp-source` assertions and fault-injection
  behavior with no public hook.
- **Current risk-registry reasons.** Rewrite all 21 stale
  `measured 0/N ... at baseline` reason strings in
  `quality/traceability-risk.tsv` to state their actual `bound/total`
  coverage from `quality/scenario-map.tsv` (and retain floor/tier/ADR
  columns); no floor is changed and no row is removed. Add a repository
  assertion that a positive-floor row cannot claim `measured 0/` coverage.
- **ADR/CHANGELOG factual corrections.** Correct ADR 0128's summary sentence
  to state no new public API signatures/schemas/contracts/build-budget (while
  listing the existing production header/src/tool fixes under the closure
  audit, including the test-only fault hook), append a dated correction note,
  and correct `372 -> 368` ownership-test line counts in ADR 0127 and
  CHANGELOG; add ADR 0129 for this hygiene change.
- **TODO baseline cleanup.** Replace/close the stale `2026-12-25` baseline
  failures block at the top of `TODO.md` with a current status note pointing
  to the canonical generated quality summary and current PASS matrix; keep
  the genuine open `nexigen-hub` dashboard item and all historical sections
  untouched.
- **Records/tests.** Add capability `quality/quick-architecture-hygiene`
  (5 requirements / 20 scenarios, floor 100.0) and
  `tests/quality/quick_architecture_hygiene_test.py` (<=500 lines) covering
  all five fixes and negative guards; add ADR 0129; update traceability/risk
  rows, scenario map/floors, quality summary and facts. Expected facts after
  archive: `capabilities 246 -> 247`, `requirements 1922 -> 1927`,
  `scenarios 5878 -> 5898`, `adrs 127 -> 128`,
  `archived_changes 419 -> 420`; modules 19, headers 553 (500+53),
  `source_cpp` 283, CLI 23 unchanged.

## Capabilities

### New Capabilities

- `quality/quick-architecture-hygiene`: duplicate generator-helper removal,
  unified chrono fault injection, refreshed risk reasons, corrected
  ADR/CHANGELOG statements, cleaned TODO baseline block and verification
  records (5 requirements, 20 scenarios).

### Modified Capabilities

- None; this change fixes implementation placement, test maintenance,
  registry reason text and documentation truthfulness without changing
  existing requirement/scenario contracts.

## Impact

- **Performance/latency/memory:** no hot-path, runtime, latency, allocation or
  production behavior change. `Timestamp::now()` keeps the same single
  `clock_gettime` call; `core::fault_injection::fault()` compiles to constant
  `false` when fault injection is disabled. No production binaries change
  beyond the compiled-out guard path.
- **Code/API:** `cmake/json_contract_render.py` imports `_ident` from model;
  `include/nexigen/chrono/timestamp.hpp` loses one test-only global and gains
  the existing core fault-injection include/check; chrono tests use the
  existing hook. No new public header/API/signature/schema/contract/target/
  module/CLI; public header counts stay 500/553/53; `source_cpp` 283.
- **Registries/docs:** 21 reason strings in `quality/traceability-risk.tsv`
  refreshed (counts/floors unchanged); ADR 0128 summary corrected, ADR
  0127/CHANGELOG line counts fixed, ADR 0129 added, TODO top block updated;
  no historical archive/ADR body outside append-only correction note
  rewritten.
- **Tests/gates:** strict OpenSpec validation; new `quick_architecture_hygiene`
  test/CTest (both Python branches, skip-77); targeted chrono tests in fault-
  injection and normal builds; `check_json_contract_generated`,
  `gen_scenario_map --check`, `check_ratchet`, `check_docs_links`,
  `check_architecture_docs`; final sequential CI/coverage/full matrix.
