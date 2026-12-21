# Design

## Context

Baseline is the archived `scenario-traceability-wave3` tree (ADR 0069,
2026-12-21): 19 modules, 620 headers (567 public + 53 detail), 249 `src/`
`.cpp`, 20 CLI tools, 198 capabilities, 1 525 requirements, 4 351 scenarios,
68 ADRs, 351 archived changes; no active changes. `quality/scenario-map.tsv`
has 771 data rows / 17.72 % and `quality/ratchet.tsv` has 63 gates.

`cmake/tidy-baseline.tsv` currently has **143 rows / 450 findings**, all
deadline `2027-03-31`. The selected burndown slice is **62 rows / 203
findings (45.1 %)**:

| Check | Scope | Rows | Findings | Approach |
|---|---|---:|---:|---|
| `bugprone-unchecked-optional-access` | production `include/` + `src/` | 22 | 68 | Check `has_value()` / early return / `value_or`; preserve behavior and hot path. |
| `bugprone-implicit-widening-of-multiplication-result` | production `include/` + `src/` | 6 | 6 | Explicit widening/cast before multiply; preserve arithmetic semantics. |
| `clang-analyzer-optin.core.EnumCastOutOfRange` | tests | 24 | 66 | Avoid out-of-range enum formation; keep negative-path assertions. |
| `clang-analyzer-cplusplus.NewDeleteLeaks` | tests/app | 5 | 45 | RAII / `unique_ptr` / stack ownership. |
| `clang-analyzer-unix.StdCLibraryFunctions` | 1 include + 4 tests | 5 | 18 | Correct return-value/short-read handling. |
| **Total** | | **62** | **203** | |

Target baseline after fixes: **81 rows / 247 findings**; unselected **81 rows
/ 247 findings** stay unchanged. The baseline deadline and policy (ADR 0041)
do not change.

## Goals / Non-Goals

**Goals:**

- Remove all 203 selected findings without suppressions, preserving public
  API, documented behavior, allocation/latency contracts, test intent and
  coverage.
- Shrink `cmake/tidy-baseline.tsv` through a real pinned-analyzer
  `--write-baseline` run to 81 rows / 247 findings (or document any retained
  confirmed false positive without growing the baseline).
- Keep scenario map/ratchet, coverage floors/exclusions, compile budgets,
  test-cycle budgets and all non-tidy metadata unchanged.
- Sync the tidy counts in active documentation and `CHANGELOG.md`.

**Non-Goals:**

- No zero-tidy chase and no burndown of the remaining 81 rows / 247 findings
  in this change.
- No fixes for unselected checks, no test/tools `optional`/`widening` rows
  unless they are required by a selected row's fix.
- No `NOLINT`, suppressions, check/scope changes, analyzer pin change,
  deadline renewal, threshold lowering or exclusion widening.
- No new ADR or spec delta: no policy, threshold, budget or documented
  behavior change.
- No product backlog, compile-surface, mutation or scenario-wave work.

## Decisions

### D1. Exact selected slice and ownership

Select exactly the 62 rows / 203 findings listed above. Production findings
are the priority for `bugprone-unchecked-optional-access` (22 rows / 68) and
`bugprone-implicit-widening-of-multiplication-result` (6 rows / 6); the three
analyzer families cover the largest remaining high-signal groups
(`EnumCastOutOfRange` 24/66, `NewDeleteLeaks` 5/45, `StdCLibraryFunctions`
5/18). All other baseline rows stay untouched.

### D2. Production fixes preserve behavior and API

- **Optional access:** check the optional before dereference, return early or
  use an explicit fallback; do not add allocations, locks or new hot-path
  branches beyond the missing guard. Preserve public headers' API and
  behavior; no new headers/sources/targets.
- **Widening:** make the intended widening explicit by casting an operand
  before multiplication (or using the wider type); where overflow is
  intentional, make it explicit without silently changing semantics.
- **False positives:** if a selected finding is a confirmed false positive
  where a code change would obscure intent, keep its baseline row and record
  the path/check/site and rationale in the change/CHANGELOG/quality-gates;
  never add `NOLINT` or grow the baseline.

### D3. Analyzer fixes in tests keep test intent

- **EnumCastOutOfRange:** avoid forming out-of-range enum objects; exercise
  invalid wire/input values through the underlying integer/parse path or a
  valid enum value that still asserts the rejection/error branch. Preserve
  test names/order and assertions.
- **NewDeleteLeaks:** replace raw owning `new` with stack/RAII/`unique_ptr`;
  keep test behavior and any deliberate lifetime checks.
- **StdCLibraryFunctions:** check return values and short reads using the
  correct standard-library API; preserve observable behavior and error paths.
- Keep test CCN ≤12 target (≤15 hard), no fixed sleeps/retries/quarantine,
  no production behavior changes.

### D4. Baseline regeneration and documentation

Run the pinned analyzer on a fresh `build-tidy`:
`clang-tidy==19.1.0.1` (`.venv-tidy/bin/clang-tidy`, `cmake/tidy-toolchain.txt`)
with `python3 cmake/check_tidy.py --build-dir build-tidy --scope all
--clang-tidy .venv-tidy/bin/clang-tidy --write-baseline`. Verify check mode
reports **81 rows / 247 findings** (or the exact honest residual with
documented false positives), zero new findings, zero stale/expired rows, no
`NOLINT`/suppression, unchanged pin/checks/scope.

Update `docs/agents/quality-gates.md` tidy section with the new baseline and
residual; update `quality/traceability.tsv` `quality/tidy-baseline` note;
sync active tidy counts in `docs/project-overview-rus.md` (regenerate
`docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
`docs/project-overview.md`, `docs/project-brief.md` where present, and
`CHANGELOG.md`. No new ADR: ADR 0041 already records the policy; no spec
delta: `quality/tidy-baseline` behavior is unchanged.

## Verification

- `openspec validate tidy-critical-burndown --strict`;
  `openspec validate --archived --strict` before archiving.
- `python3 cmake/check_tidy.py --self-test`;
  `python3 tests/quality/tidy_gate_test.py`; pinned
  `NEXIGEN_CLANG_TIDY=.venv-tidy/bin/clang-tidy scripts/validate.sh --tier tidy
  --j 64`; check baseline 81 rows / 247 findings (or documented residual).
- `python3 cmake/gen_scenario_map.py --self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check` (771 bindings, 17.72 %,
  63 ratchet gates unchanged); `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`.
- Affected unit suites in COM and COM-free builds (app, canopen, chrono, com,
  core, diagnostics, exec, hub, logging, metrics, phm, recorder, sm, synchro,
  tracing, tools smoke); verify existing assertions/names unchanged.
- Canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no floor/exclusion changes. `report_test_cycle.py --root .` is
  report-only; do not tighten/fail budgets.
- Archive: `graphify update .`, archive, `check_architecture_docs.py --root .
  --write` twice (second clean), `--check-change-facts` on the archived change
  and affected predecessor archives per quality-gates item 7 (append-only
  amendments if their `archived_changes` after-value moved). Expected facts:
  modules 19, headers 620 (567+53), `source_cpp` 249, CLI 20, capabilities
  198, requirements 1 525, scenarios 4 351, ADRs 68 unchanged; archived
  changes 351 → 352.
