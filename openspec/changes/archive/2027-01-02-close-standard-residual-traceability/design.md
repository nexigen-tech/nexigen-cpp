# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD d9e6a635` (`2027-01-01`):
facts `18/534/480/54/276/22/251/1928/5931/144/440`, ledger 3,134 rows,
`header_ratio` ceiling `0.8617594254937163` (480/557), traceability
`4 803 / 5 931 = 80.98 %`, `tier:critical` 2 699/2 699 = 100 %,
`tier:standard` 1 884/2 134 = 88.28 % (floor/target 88.28), `tier:low`
220/1 098 = 20.04 % (floor 20.03).

The 14 partially bound standard capabilities and registered test owners:

| Capability | Residual / total | Registered test owners |
|---|---:|---|
| `tracing/com-trace-sink` | 38 / 43 | `nexigen_tracing_com_tests`, `nexigen_tracing_tests` |
| `logging/composite-logger` | 30 / 34 | `nexigen_logging_*` / COM daemon suites |
| `logging/console-logger` | 28 / 33 | `nexigen_logging_*` / COM suites |
| `logging/com-logger` | 25 / 37 | `nexigen_logging_*`, `nexigen_metrics_bridge_publisher_tests` |
| `app/settings` | 25 / 26 | `nexigen_app_policies_com_tests`, `app_runtime_com`, `app_suite`, `app_tests` |
| `metrics/snapshot-format` | 19 / 22 | `nexigen_metrics_*` suites |
| `app/policies` | 13 / 32 | `nexigen_app_policies_com_tests`, app runtime/suite/policy negative-link |
| `tracing/tracing-settings` | 12 / 33 | `nexigen_tracing_com_tests`, `nexigen_tracing_tests` |
| `metrics/metrics-settings` | 12 / 31 | `nexigen_metrics_*` suites |
| `metrics/com-metric-sink` | 11 / 28 | `nexigen_metrics_*` suites |
| `metrics/policy-enums` | 11 / 19 | `nexigen_metrics_*` suites |
| `logging/logger-options` | 9 / 18 | `nexigen_logging_*` suites |
| `metrics/metrics-daemon` | 9 / 11 | `nexigen_metrics_*` suites |
| `logging/config-json` | 8 / 14 | `nexigen_logging_*` suites |

Key constraints:

- `cmake/gen_scenario_map.py` currently rejects `tier:standard` and `tier:low`
  target `100.0` (`tests/quality/traceability_risk_test.py`
  `test_standard_or_low_tier_cannot_target_100`; `--self-test` fixtures; docs
  ADR 0091/0093). Closing all 250 residual scenarios makes `tier:standard`
  `2 134 / 2 134 = 100.00 %`; `--update-floors` would need a floor of `100.0`
  and a target >= floor, impossible under the current `<100 %` standard rule.
  `quality/standard-scenario-traceability` and
  `tests/quality/standard_scenario_traceability_test.py` also assert the
  standard target stays below 100.
- `tests/quality/standard_scenario_traceability_test.py` hardcodes the
  39-capability closure state and checks old docs/ADR 0142 values; it and other
  quality fixtures must be updated closed-standard-aware without weakening.
- Baseline enforcement caveat: `build-matrix/test-matrix-summary.tsv` has
  `asan-com` FAIL (`nexigen_can_client_tests`, 1 failed / 341 passed / 1
  skipped, known timing-sensitive CAN queue-full test) and report-only
  `release-nocom 67/64` + `asan-nocom 72/68` OVER; the closure must not claim
  matrix PASS until a fresh sequential all-PASS matrix is recorded. Report-only
  OVER warnings never lower the canonical rubric but are recorded beside it.

## Goals / Non-Goals

**Goals:**

- Bind all 250 residual scenarios of the 14 standard capabilities after an
  assertion-level semantic audit; add focused tests only for real gaps; correct
  drifted specs via explicit reviewed deltas; record the audit in ADR 0146.
- Implement a narrow, fail-closed **closed-standard target policy**: allow
  target `100.0` for `tier:standard` only when the standard tier is actually
  closed; keep incomplete standard and `tier:low` target `100.0` rejected and
  critical policy untouched.
- Raise the 14 capability floors and all affected global/module/tier floors
  without lowering any floor; add the new guardrail capability/fixture/ADR/docs/
  facts; produce fresh all-PASS matrix and coverage evidence.

**Non-Goals:**

- No low-tier closure (878 residual low scenarios remain), no re-tiering, no
  deletion/renaming of requirements/scenarios to reach 100 %, no arbitrary
  weakening of partial-tier policy, no public/installed API/header/schema/
  contract change, no budget/coverage floor lowering.

## Decisions

### D1 — Closure and semantic audit strategy

Close all 14 baseline residual standard capabilities (250 scenarios) in one
change, module-grouped in `tasks.md`:

1. Snapshot baseline before edits: 14 capability headings/scenario titles
   (250), registered owners, suite check counts/order, affected CTest metadata,
   current partial floors. Confirm all 250 are represented in the scenario map
   as unbound and preserve a copy under `/tmp/nexigen-standard-residual-baseline/`.
2. For every scenario, inspect the WHEN/THEN and annotate the existing assertion
   that verifies it (`// @scenario <capability>#<Scenario>` or `#` in Python/
   shell) immediately beside the assertion/test block. Existing tests are
   annotated first; add focused tests in existing test executables/sources only
   where no assertion covers the behavior, keeping files ≤1 500 lines and no
   new CTest names except the new closure fixture.
3. Record a per-capability **closure audit** in ADR 0146 (existing-test
   annotations vs focused new tests vs spec-drift corrections vs any minimal
   product defect fix). A scenario whose spec drifted from long-settled behavior
   gets an explicit reviewed MODIFIED OpenSpec delta with rationale and matching
   tests; a real product defect gets a minimal focused fix + test recorded in
   ADR 0146. Never delete/rename requirements/scenarios or weaken existing
   assertions/checks/skips/order/CTest metadata/CLI behavior to inflate shares.
   Spec-drift rationale for the four corrected residual capabilities:
   - `app/settings`: supervision settings expose a static Result `from_json`
     factory (unknown fields ignored, invalid fields rejected atomically)
     rather than a mutating ADL overload.
   - `logging/logger-options`: runtime reconfiguration is logger `set_level`
     plus producer `set_spam_protection_config` (not `set_log_level`), and
     malformed spam-protection JSON is rejected atomically.
   - `metrics/snapshot-format`: `MetricIdentity` names are bounded by
     `max_name_length` (63) and `copy_name` ignores over-long strings while
     preserving the destination field, not truncating at 64/65.
   - `tracing/tracing-settings`: retired `core_mask` and its environment
     variable are ignored; merge precedence is shown with
     `NEXIGEN_TRACING_MAX_TRACERS` overriding file `max_tracers`.
4. Accounting: existing corpus after 250 bindings is `5 053 / 5 931 = 85.20 %`
   global, `tier:standard 2 134 / 2 134 = 100.00 %`, low unchanged
   `220 / 1 098 = 20.04 %`. Add new capability
   `quality/standard-residual-traceability` (5 requirements / 20 scenarios) and
   the `quality/definition-of-done` residual/closed-target requirement
   (1 requirement / 2 scenarios); post-archive totals become capabilities 252,
   requirements 1 934, scenarios 5 953, global `5 075 / 5 953 = 85.25 %`,
   `tier:standard 2 154 / 2 154 = 100.00 %`, `tier:low 222 / 1 100 = 20.18 %`,
   ADRs 145, archived_changes 441.

### D2 — Closed-standard target policy (explicit decision on `<100%` rule)

Policy: **do not weaken the partial-tier rule; add a narrowly scoped
closed-tier allowance.**

- Define a computed predicate `standard_closed`: `tier:standard` exists and
  has total > 0; every capability with tier `standard` has
  `bound == total` (zero unbound) and risk floor `100.0`; measured standard
  share is `100.00 %`. It is independent of whether the current ratchet row
  has already been updated.
- In `evaluate()` (`cmake/gen_scenario_map.py`), for `scope == "tier:standard"`:
  - if `target >= 100.0` and `not standard_closed`, reject with a clear
    diagnostic naming the incomplete standard closure and the target rule
    (existing partial-tier rejection semantics preserved).
  - if `target >= 100.0` and `standard_closed`, accept target `100.0`
    (floor must still be `100.0` and `target >= floor`; target==floor uses date
    `-`; a dated target remains allowed by general rules).
  - `tier:low` keeps unconditional `target must be below 100.00%`.
  - `tier:critical` keeps floor `100.0`, target `100.0`, date `2027-12-31`.
- In `update_floors()`, for `tier:standard`: when `standard_closed`, set
  floor `100.0` and target `100.0` with date `-` (or keep a valid existing
  date only if target>floor? closed target=floor => date `-`); when not closed,
  preserve floor-only `target=floor <100` behavior. Keep critical target/date
  preserved, low target=floor (<100), atomic no-write on errors and idempotent
  second run.
- Update specs: MODIFY the existing
  `quality/standard-scenario-traceability` requirement "Standard closure
  floors and risk reasons are ratcheted" (incomplete standard/low targets stay
  below 100; closed standard permits target 100); ADD the residual/closed-target
  requirement to `quality/definition-of-done`. New capability
  `quality/standard-residual-traceability` defines the residual closure,
  semantic audit, closed-standard rule, floors and evidence.
- Update tests/fixtures/docs for the new rule without weakening:
  `cmake/gen_scenario_map.py --self-test` (partial standard target-100 still
  rejected; closed standard target-100 accepted; low target-100 rejected;
  update-floors closed transitions + idempotence), `tests/quality/traceability_risk_test.py`
  (split `test_standard_or_low_tier_cannot_target_100` into incomplete-standard
  rejection + low rejection + closed-standard acceptance fixtures),
  `tests/quality/standard_scenario_traceability_test.py` (replace
  `assertLess(tier:standard target, 100)` with closed-aware expectation),
  `traceability_floor_ratchet_test.py`/`scenario_map_soundness_test.py`/
  `quality_gates_docs_gate_test.py` as grep finds; docs/agents/quality-gates.md
  policy prose; ADR 0146 records rationale and rejected alternatives (allow
  target 100 for all standard, re-tier capabilities, leave intentional
  residual/never record 100).

### D3 — Floors, risk rows, sequencing and archive accounting

- Pre-archive after annotations: regenerate `quality/scenario-map.tsv`; update
  the 14 baseline residual risk rows to floor `100.0` with refreshed
  `measured N/N scenarios bound` reasons referencing ADR 0146. Implement
  closed-standard policy first so `--update-floors` can record standard
  floor/target `100.0` when all existing standard caps are bound (the 22 new
  guardrail scenarios are provisional until archive). Run
  `gen_scenario_map.py --root . --update-floors`:
  - existing corpus floors: global `85.20` (`5 053 / 5 931`), standard
    floor/target `100.0` (closed), low `20.04`, affected module rows raised to
    their truncated shares (app, tracing, logging, metrics; core/hw/etc only if
    changed by measured share; no new module rows unless existing pattern
    requires); critical remains `100.0 / 100.0 / 2027-12-31`; no floor lowered.
- New capability `quality/standard-residual-traceability` risk row and
  `quality/traceability.tsv` owner row are added at archive closeout (its spec
  is an active delta pre-archive), along with the DoD requirement's two
  scenarios; the new closure test's annotations remain provisional until
  archive. After archive run `--update-floors` again for final post-archive
  shares (global 85.25, standard 100.0 closed, low 20.18, DoD floor 36.78 for
  32/87) and verify idempotence, no lowering, critical unchanged.
- No capability tier changes; critical capability floors/targets untouched; no
  ADR override lowering; `check_ratchet.py` must accept raised floors/risk rows
  and reject any lower.

### D4 — Guardrails, closure fixture, ADR and documentation

- New capability `quality/standard-residual-traceability` (5 requirements /
  20 scenarios; exact spec in change deltas) + `quality/definition-of-done`
  ADDED requirement (1 requirement / 2 scenarios).
- Add `tests/quality/standard_residual_traceability_test.py` (≤1 500 lines)
  carrying 20 `@scenario` annotations for the new capability plus 2 for the
  new DoD scenarios:
  - repository checks: 14/14 baseline residual capabilities `bound == total`
    (250/250), risk floor `100.0`/current reasons, standard 100 %, global and
    module floors equal truncated shares, closed-standard `tier:standard`
    floor/target `100.0`, critical 100/100/2027-12-31, 22 new guardrail
    scenarios bound, no floor lowered, semantic audit/ADR records present;
  - temporary fixture trees invoke real `gen_scenario_map.py` for:
    closed-standard target-100 accepted; incomplete standard target-100
    rejected; low target-100 rejected; duplicate/unresolved residual
    annotations fail closed; stale floor/lowered floor rejection; update-floors
    closed transition and idempotence; read-only check behavior;
  - register as `nexigen_standard_residual_traceability_test` in both Python
    CTest branches (`LABELS "quality"`, timeout 300, `SKIP_RETURN_CODE 77`
    fallback), mirroring existing closure fixtures.
- Update `cmake/gen_scenario_map.py --self-test` and existing quality tests/
  fixtures for the closed-standard policy and new closure state (include
  `tests/quality/standard_scenario_traceability_test.py`,
  `traceability_risk_test.py`, `traceability_floor_ratchet_test.py`,
  `scenario_map_soundness_test.py`, `quality_gates_docs_gate_test.py`,
  `critical_scenario_traceability_test.py` as needed) without weakening
  assertions. Existing test names/assertions/`@scenario` bindings preserved; no
  new CTest names except the new closure fixture.
- Write ADR 0146
  `docs/adr/0146-standard-residual-traceability-closure.md` (Accepted
  2027-01-01) with baseline inventory, per-capability semantic/closure audit
  (existing tests vs focused tests vs MODIFIED spec deltas vs minimal product
  fixes), closed-standard policy decision/rejected alternatives, floor/
  registry/evidence/facts and verification. Update ADR index, `CHANGELOG.md`,
  docs/agents/quality-gates.md policy/summary, active architecture/README/
  project docs/facts, hardcoded quality facts/tests; refresh generated summary
  with `--write`; archive closeout updates facts/ledger/active docs. No
  `include/nexigen/` change expected; any public header touched would need
  Doxygen/surface-gate treatment (none planned).

### D5 — Evidence and baseline matrix caveat

The change runs sequentially: static gates, explicit quality suites, both
coverage tiers, `scripts/validate.sh --tier ci --j 64`, and the canonical
eight-cell matrix. Before verification/archive, triage the current baseline
`asan-com` failure (`nexigen_can_client_tests` queue-full timing assertion):
re-run standalone/appropriate cell to determine flake vs regression; fix only
with a focused test/behavior-preserving change if reproducible and record in
ADR 0146; do not weaken assertions/timeouts/test names. Record report-only
`release-nocom`/`asan-nocom` OVER warnings as non-scoring diagnostic and keep
budgets without silent relaxation. Only a fresh all-PASS matrix may be cited in
the ADR/CHANGELOG closeout; criterion 13 architecture score remains below
10.000 until matrix is green.

## Risks / Trade-offs

- **[Semantic audit exposes spec drift or real defects]** → Record every
  disposition in ADR 0146; explicit reviewed MODIFIED spec deltas with matching
  tests; minimal product fixes with focused tests; do not hide drift or
  weaken specs to hit 100 %.
- **[Closed-standard target rule accidentally weakens partial-tier guard]** →
  Enforce strict computed closed predicate (all standard caps bound/floor 100,
  measured 100); keep incomplete standard and low target-100 rejection fixtures
  and diagnostics; keep critical 100/date untouched; update docs/specs/tests
  together.
- **[Hardcoded old standard-target expectations/facts in many fixtures]** →
  Grep all `tier:standard`/`target must be below`/`88.28`/`85.20`/`0142`
  assumptions; update closed-aware expectations without lowering floors;
  run full quality suite and fail-closed fixtures.
- **[Baseline matrix red / report-only OVER]** → Fresh sequential matrix after
  triage; record both PASS and non-scoring OVER honestly; no claim of green
  matrix without all cells PASS.
- **[Floor/archive sequencing errors]** → Apply closed-target policy before
  floor update; update floors pre-archive against existing corpus, then
  post-archive after guardrail scenarios merge; verify idempotence and no
  lowering; preserve critical target/date.
- **[Scope creep into low tier]** → Strictly 14 residual standard capabilities;
  no low-tier binding/re-tiering; 878 low residual remain explicit residual.

## Migration Plan

1. Snapshot baseline/inventory and triage current `asan-com` matrix failure;
   create `expected-facts.tsv` and verify baseline gates/suites.
2. Implement closed-standard policy in `gen_scenario_map.py` with self-tests and
   update policy specs/docs/tests.
3. Perform module-grouped semantic audit and annotations/focused tests for the
   14 capabilities; add explicit spec deltas/minimal fixes as found; regenerate
   map and update risk rows/floors pre-archive.
4. Add new guardrail specs/test/ADR 0146/docs/facts; run static gates, quality
   suites, explicit probe build/unaffected checks, both coverage tiers,
   `validate.sh --tier ci`, and fresh eight-cell matrix sequentially; fix
   failures without weakening tests.
5. Archive; closeout adds new capability/DoD risk/traceability rows, runs
   `--update-floors` for post-archive shares, refreshes facts/ledger/active
   docs and re-verifies strict validation, gates, coverage and matrix. Rollback
   is a normal revert (test/annotation/gate/docs only; no API/data migration).
