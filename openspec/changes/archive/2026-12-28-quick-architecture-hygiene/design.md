# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD c0eb4ce3`:

- facts: 19 modules, 553 headers (500 public + 53 detail), 283 `source_cpp`,
  23 CLI, 246 capabilities, 1 922 requirements, 5 878 scenarios, 127 ADRs,
  419 archived changes; 70 ratchet rows / 246 risk rows (critical 103,
  standard 92, low 51); scenario map 3 999 / 5 878 = 68.03 %, critical 100 %,
  standard 53.12 %, low 18.58 %; 14 contracts; 28 schemas (24 config),
  62/114; 24/26/1/9; field coverage 1 141/2 365/76; generated outputs
  390/5426/5816; build budget 500/0.958/1.4 %/6/2; matrix 187/337 PASS,
  wall sum 1 286 s;
- `cmake/json_contract_model.py` defines `_ident(schema_id)` at line 73 and
  `cmake/json_contract_render.py` duplicates the same function at line 56;
  neither module imports the other's copy (render imports constants/maps but
  not `_ident`);
- `include/nexigen/chrono/timestamp.hpp` lines 31–70 define/use
  `g_clock_fault_for_test` under `NEXIGEN_ENABLE_FAULT_INJECTION`; the shared
  `include/nexigen/core/fault_injection.hpp` defines
  `FaultPoint::Chrono_clock_gettime`, `set_fault_hook` and `fault()`;
  `src/chrono/utc_offset.cpp` and `time_sync_monitor.cpp` already call
  `core::fault_injection::fault(...)`; `tests/chrono/chrono_test_support.hpp`
  already owns `g_clock_fault`/`chrono_fault_hook`;
- `quality/traceability-risk.tsv` has 21 rows with positive floor and stale
  `measured 0/N scenarios bound at baseline` text; the actual bound/total
  values are computed by `cmake/gen_scenario_map.py` from
  `openspec/specs/**/spec.md` + `quality/scenario-map.tsv`; floors/ADR cells
  stay unchanged;
- `docs/adr/0128-critical-traceability-closure.md` line 124 claims no
  production API/header changes while the closure audit lists header/src/tool
  fixes including `Gauge::to_string()`, `ResourceGroupConfig::from_json`,
  `CanMessage::validate()`, `lifecycle_diagnostics`, atomic stop flags,
  affinity consolidation and chrono fault injection;
- `docs/adr/0127-tooling-closeout-efficiency.md` line 63 and `CHANGELOG.md`
  line 48 say 372 lines for `json_schema_compiled_data_ownership_test.py`;
  `wc -l` reports 368;
- `TODO.md` lines 1–24 hold a dated `2026-12-25` block claiming coverage/TSan/
  flaky-matrix failures; the current canonical matrix is all-PASS (187/337
  tests) and the open `nexigen-hub` dashboard item is line 24.

## Goals / Non-Goals

**Goals:**

- Eliminate duplicate `_ident` implementation and lock the module boundary
  with a tiny import/AST assertion; generated outputs stay byte-identical.
- Route `Timestamp::now()` fault injection through the existing shared
  `core::fault_injection::FaultPoint::Chrono_clock_gettime` hook, remove the
  public `g_clock_fault_for_test` global, update tests to use existing
  `chrono_fault_hook`/`set_fault_hook` only; preserve behavior and
  fault-injection builds.
- Refresh all 21 stale risk-reason rows with actual bound/total data and no
  floor/tier changes; add a repository guard against positive-floor `measured
  0/` reasons.
- Correct ADR 0128/ADR 0127/CHANGELOG factual inaccuracies with dated
  append-only correction notes where historical bodies are affected; add ADR
  0129 for this change.
- Replace the stale `TODO.md` baseline-failure block with an accurate current
  status pointer while preserving historical TODO sections and open hub work.
- Add `quality/quick-architecture-hygiene` (5 req/20 scenarios), one compact
  test file/CTest, traceability records, facts and final verification.

**Non-Goals:**

- No production behavior/API/schema/contract/public-surface/header-count/
  source-count/build-budget change; no new module/target/CLI/header.
- No redesign of `core::fault_injection` or of `chrono` provider logic; no
  change to `utc_offset`/time-sync paths beyond tests using shared hook.
- No closeout-helper duplicate-row hardening, no generator/test refactor,
  no engine/gate split and no public-surface exception removal (future
  follow-ups).
- No floor lowering/raising from reason edits; no archive/ADR historical body
  rewrites beyond factual correction notes and changelog entry.

## Decisions

### D1 — Reuse `_ident` from the model module

In `cmake/json_contract_render.py`, add `_ident` to the existing
`from json_contract_model import (...)` list and delete the local
`def _ident(...)`. No behavioral change: both implementations are
`schema_id.replace("-", "_")`. A new test parses
`cmake/json_contract_*.py` with `ast` and asserts no duplicate top-level
private function names across modules (specifically one `_ident`, owned by
`json_contract_model.py`, and referenced/imported by render). Run
`generate_json_schema_contracts.py --check` and `check_json_contract_generated
--report` to prove byte-identical outputs.

### D2 — Single chrono fault-injection path

- In `include/nexigen/chrono/timestamp.hpp`, add
  `#include <nexigen/core/fault_injection.hpp>` and remove the
  `#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)` public global and branch.
  In `Timestamp::now()` (before `clock_gettime`), call:
  ```cpp
  if (core::fault_injection::fault(
          core::fault_injection::FaultPoint::Chrono_clock_gettime)) {
      return std::unexpected(core::ErrorCode::SystemError);
  }
  ```
  The non-fault stub is `constexpr bool fault(FaultPoint) noexcept { return
  false; }`, so normal build code is unchanged; `timestamp.hpp` is a core-
  downward include and stays within closure/header budgets.
- Update `tests/chrono/chrono_test.cpp`,
  `tests/chrono/chrono_provider_test.cpp` and
  `tests/chrono/provider_counters_test.cpp` (where `g_clock_fault_for_test`
  is assigned) to use only the existing `tests/chrono/chrono_test_support.hpp`
  `g_clock_fault` + `chrono_fault_hook` +
  `core::fault_injection::set_fault_hook(...)` pattern; where a test needs a
  fault during `Timestamp::now()`, install `chrono_fault_hook` and set
  `g_clock_fault=true`, then restore both/`nullptr`. Keep every existing
  assertion and `@scenario` annotation; no test helper may reference
  `g_clock_fault_for_test` after the change.
- Verify with fault-injection ON and OFF builds/tests (Debug/Release/TSan/
  ASan matrix covers both flags; targeted chrono suite for fast loop); ensure
  `utc_offset.cpp`/`time_sync_monitor.cpp` continue using the same
  `Chrono_clock_gettime` point.

### D3 — Current risk-reason refresh and guard

- For each of the 21 rows in `quality/traceability-risk.tsv` with `floor > 0`
  and reason matching `measured 0/\d+`, compute actual `bound,total` from
  `quality/scenario-map.tsv` (or `gen_scenario_map.evaluate`), replace the
  stale tail with `measured <bound>/<total> scenarios bound` (keeping the
  row's category prefix and avoiding unsupported `at baseline` claims).
  Do not modify `capability`, `tier`, `floor` or optional ADR columns; row
  count remains 246 and summary counts remain unchanged (reason text is not
  part of generated summary fields).
- Add a repository assertion in the new hygiene test: every risk row with
  positive floor has a reason that does not match `measured 0/`, and for the
  21 previously stale capabilities the reason's `measured B/T` matches the
  current scenario-map aggregation. Keep `gen_scenario_map --check` and
  `check_ratchet` behavior otherwise unchanged.
- Verify `quality/traceability-risk.tsv` parse/ratchet and
  `check_quality_gates_docs.py` remain green; no floor is altered.

### D4 — ADR/CHANGELOG corrections and TODO cleanup

- Correct `docs/adr/0128-critical-traceability-closure.md` line ~124: replace
  «No production API, header, schema, platform contract or build budget
  changes» with accurate wording: no new public API signatures/header files/
  schemas/platform contracts/build-budget rows were added, and the existing
  production header/src/tool fixes are the closure-audit items listed below
  (including the test-only chrono fault-injection path under
  `NEXIGEN_ENABLE_FAULT_INJECTION`). Append a short dated
  `## Correction note (2026-12-28)` recording the clarified statement (keep
  the original closure audit/history content intact); update ADR 0127 line
  `372 lines` -> `368 lines` and `CHANGELOG.md` line 48 similarly (append a
  correction note to ADR 0127 if treating accepted text as append-only).
- Add ADR 0129 `docs/adr/0129-quick-architecture-hygiene.md` (Accepted,
  2026-12-28) recording all five hygiene fixes, measured outcomes, rejected
  alternatives and verification, plus `docs/adr/README.md` row and CHANGELOG
  entry.
- In `TODO.md`, replace the top `## Известные baseline-провалы тяжёлых
  прогонов (2026-12-25)` block: keep a brief historical note that those
  observations were from 2026-12-25 and are superseded by the current
  all-PASS sequential matrix/coverage validation, mark each stale item
  resolved or move it to a closed section with evidence pointer to
  `docs/agents/quality-gates.md`/`build-matrix/test-matrix-summary.tsv`
  (do not edit generated logs), and preserve the open hub dashboard bullet
  and all later TODO sections verbatim. No active sentence may claim current
  coverage/TSan/flake failures.

### D5 — Capability, tests, records and verification

- Add `quality/quick-architecture-hygiene` (5 requirements / 20 scenarios,
  standard / 100.0) and `tests/quality/quick_architecture_hygiene_test.py`
  (<=500 lines, 20 `@scenario` annotations, registered as
  `nexigen_quick_architecture_hygiene_test` in both Python branches with
  `LABELS "quality"`, timeout 120, `SKIP_RETURN_CODE 77`).
- New test covers: `_ident` single ownership/import/AST + byte-identical
  generator outputs; no public `g_clock_fault_for_test`, `timestamp.hpp`
  includes fault_injection and checks `Chrono_clock_gettime`, chrono tests
  use only shared hook and preserve annotations; 21 risk reasons match actual
  scenario-map counts and no positive-floor row has `measured 0/`; ADR 0128
  accurate wording/no "No production API, header" contradiction, ADR
  0127/CHANGELOG 368 line count; TODO top block superseded/no open stale
  failure claims; adr 0129/docs links/spec consistency; final matrix/
  verification contract.
- Update `quality/traceability.tsv` with new capability row/test owner;
  `quality/traceability-risk.tsv` with `quality/quick-architecture-hygiene`
  standard 100.0 measured 20/20; `quality/ratchet.tsv` and
  `quality/scenario-map.tsv` via `gen_scenario_map.py --update-floors` after
  archive (never lower); quality summary via
  `check_quality_gates_docs.py --write`; facts via
  `check_architecture_docs.py --write`. Expected facts after archive:
  capabilities 246 -> 247, requirements 1 922 -> 1 927, scenarios
  5 878 -> 5 898, ADRs 127 -> 128, archived changes 419 -> 420; modules 19,
  headers 553 (500+53), `source_cpp` 283, CLI 23 unchanged.

## Risks / Trade-offs

- **Header include change** — adding `core/fault_injection.hpp` to
  `timestamp.hpp` could alter closure/header metrics; verify
  `check_header_closure`, `check_header_size`, `check_json_free` and
  `check_build_budget` remain within ceilings (no threshold relaxation).
- **Fault-injection test conversions** — removing the global affects three
  chrono test TUs; preserve every assertion and run targeted chrono tests
  with `NEXIGEN_ENABLE_FAULT_INJECTION` enabled/disabled; avoid leaving a
  dangling fault hook between tests by restoring `nullptr`/flag.
- **Registry reason edits** — only reason strings change; recompute exact
  bound/total from the authority; never touch floors/tiers/ADRs. Add a test
  guard so stale `measured 0/` cannot silently return.
- **Historical ADR edits** — use explicit dated correction notes and minimal
  wording correction; preserve original closure audit content and do not
  rewrite archived changes or old facts.
- **TODO cleanup** — do not delete genuine open items (hub dashboard);
  distinguish historical observations from current state and link canonical
  evidence rather than editing generated logs.

## Migration and verification

1. Apply D1 renderer import/dedupe and D2 chrono fault hook unify; run
   targeted generator/runtime/compiled-data and chrono suites in fault and
   non-fault builds; update tests and verify annotations unchanged.
2. Apply D3 risk reasons and D4 ADR/CHANGELOG/TODO corrections; run
   `check_ratchet.py`, `gen_scenario_map.py --check`,
   `check_quality_gates_docs.py`, `check_docs_links.py`,
   `check_architecture_docs.py --self-test` and new hygiene test.
3. Add capability spec/test/CTest, ADR 0129, traceability/risk rows and docs;
   validate active change with `openspec validate quick-architecture-hygiene
   --strict` and `check_architecture_docs.py --check-change-facts`; run CI
   tier/coverage tiers, archive, run `record_archive_fact_corrections.py
   --write --successor quick-architecture-hygiene --date 2026-12-28` once
   after final facts (verify no duplicate `(archive,successor,date)` rows),
   update scenario map/floors/facts/quality summary, then run final
   sequential eight-cell matrix and `graphify update .`.
