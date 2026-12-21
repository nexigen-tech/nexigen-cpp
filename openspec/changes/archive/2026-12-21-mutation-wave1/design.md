# Design

## Context

Baseline is clean `HEAD e1c9f3b` (2026-12-21, after
`tidy-critical-burndown` and its verification-deviation record): 19 modules,
620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools,
198 capabilities, 1 525 requirements, 4 351 scenarios, **68 ADRs**,
**352 archived changes**; no active changes.

The mutation gate (ADR 0010/README change `honest-mutation-measurement`,
schema v2) scores only owned product mutants; `tests/` are excluded, shared
headers borrowed by another module are excluded from the score, timeouts are
not kills, and a module above the 15% timeout cap fails even when strict
passes. Current `quality/mutation.tsv` (last recorded run 2026-12-10):

| Module | Mutants | Killed | Survived | Timeout | Strict | Borrowed | Floor | Planned floor | Min kills for plan |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `core` | 336 | 294 | 32 | 10 | 87.5 | 0 | 85.0 | **90.0** | 303 (+9) |
| `chrono` | 244 | 185 | 59 | 0 | 75.8 | 166 | 75.0 | **80.0** | 196 (+11) |
| `com` | 228 | 169 | 58 | 1 | 74.1 | 123 | 65.0 | **80.0** | 183 (+14) |

Timeout shares are well below the 15% cap: `core` 10/336 = 3.0%, `chrono`
0%, `com` 1/228 = 0.4%. The recorded report's `last_run` is stale (older than
7 days at 2026-12-21), and `quality/mutation-survivors.tsv` includes paths
from before recent decomposition (`src/com/raw_subscriber.cpp`,
`include/nexigen/core/thread_management.hpp`,
`include/nexigen/core/shard_pool.hpp`,
`include/nexigen/core/spsc_ring_buffer.hpp`). A fresh measurement must run
before choosing the exact owned clusters; the old cluster counts are hints,
not targets.

## Goals / Non-Goals

**Goals:**

- Add truthful, behavior-asserting tests in existing `tests/` suites that kill
  surviving owned mutants until each module reaches its planned floor:
  `core 90.0`, `chrono 80.0`, `com 80.0` under the strict score.
- Refresh `quality/mutation.tsv` and `quality/mutation-survivors.tsv` with a
  fresh serialized, no-cache, two-run measurement using pinned Mull 18.
- Raise only the three `mutation.score` rows in `quality/ratchet.tsv`, with
  `0070-mutation-wave1.md`, and record the measured and decision evidence in
  ADR 0070 and active documentation.
- Preserve public API, product behavior, test names/order, coverage
  floors/exclusions, compile/test-cycle budgets, layering and all non-mutation
  ratchet rows.

**Non-Goals:**

- No production/header/source/tool/CMake edits and no new test binaries or
  headers; add focused tests to existing suites where possible.
- No change to Mull configuration, analyzer pin, schema, scoring rules,
  timeout cap, freshness window, nightly schedule or gate scripts.
- No lowering of any ratchet row, no `NOLINT`/suppressions, no timeout
  inflation, retries, quarantine or fixed-sleep tests.
- No scenario-traceability wave, tidy burndown, compile-surface, coverage
  exclusion or product-backlog work.

## Decisions

### D1. Fresh serialized baseline before edits

Because the recorded report is stale and path drift exists, configure a fresh
Clang mutation build (`build/mutation`) with the documented Mull 18 plugin and
run the honest protocol exactly:

```sh
cmake -S . -B build/mutation -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_C_FLAGS="-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line" \
  -DCMAKE_CXX_FLAGS="-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line" \
  -DNEXIGEN_ENABLE_COM=ON -DNEXIGEN_ENABLE_FAULT_INJECTION=ON \
  -DNEXIGEN_BUILD_TESTS=ON -DNEXIGEN_BUILD_TOOLS=OFF -DNEXIGEN_BUILD_EXAMPLES=OFF
cmake --build build/mutation --parallel 2 \
  --target nexigen_core_tests nexigen_chrono_tests nexigen_com_tests
MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2 \
  scripts/run-mutation.sh build/mutation
```

Use the fresh `quality/mutation-survivors.tsv` (owned survivors by current
path) to pick clusters; borrowed/other-module survivors are not scored and not
a target. The reference list from the 2026-12-10 run is: `com` event 10,
subscriber 10, variable subscriber 9, raw subscriber 7, variable publisher 6,
publisher 5, server 3, transport header 2, plus small e2e/video files; `chrono`
time-sync monitor 10, provider 9, JSON file sink 8, civil-time 8, domain map
7, console sink 5, stamp source 4, plus small civil-time/timestamp/settings
files; `core` SHA-256 6, settings I/O 5, shard pool 5, sink I/O 5, SPSC ring
buffer 5, JSON field 2, plus small runtime/thread/affinity/diagnostic files.

### D2. Raise floors only after measured behavior tests

Planned floors are `core 90.0`, `chrono 80.0`, `com 80.0`; each equals its
target and keeps `target_date` `-`. These require at least 303/336, 196/244
and 183/228 killed owned mutants respectively (see table). Add tests per
cluster in small verified batches: after each batch rerun the relevant suite
and remeasure with the serialized protocol, keeping only tests that assert a
real behavior contract. If a fresh baseline is already at/above a target, lock
the floor at the planned minimum (or higher measured value if justified); if
a module cannot honestly reach its target without flaky/non-behavioral tests,
raise it to its measured strict score above the old floor and record the
deviation and rationale in ADR 0070 and CHANGELOG. Never lower a floor, never
trade a timeout for a kill, and never inspect mutant IDs from production code.
The timeout cap remains 15% and must stay satisfied.

### D3. Behavior-test rules

- Every new test names and asserts a documented behavior contract (validation
  result, ordering, boundary, error/fallback, state transition, serialization
  or allocation/latency invariant) — not a Mull-specific synthetic constant.
- Use existing fakes, injected clocks, deterministic seeds and temporary
  directories; no fixed sleeps, no retries/quarantine, no timeout inflation,
  no weakening existing assertions. Keep test CCN ≤12 target (≤15 hard).
- Add tests to existing suites (`tests/com/com_pubsub_test.cpp`,
  `com_failures_test.cpp`, `com_e2e_test.cpp`, `event_system_*`,
  `tests/chrono/chrono_test.cpp`, `time_base_test.cpp`,
  `provider_counters_test.cpp`, `tests/core/core_test.cpp`,
  `worker_thread_test.cpp`, `diagnostic_test.cpp`, `json_free_*` where exact).
  Preserve existing test names/order and avoid new files/targets.
- No production hooks or test-only product changes; if a survivor is an
  equivalent mutant impossible to kill through a behavior contract, leave it
  surviving and record the residual in ADR 0070 rather than adding a
  mutant-specific assertion or suppression.

### D4. Measurement artifacts, ratchet and ADR

- Update `quality/mutation.tsv` and `quality/mutation-survivors.tsv` only from
  the fresh serialized `scripts/run-mutation.sh` run (no hand-edited numbers);
  verify `python3 cmake/check_mutation.py --root .` passes with the new floors
  and fresh timestamps, arithmetic (`killed + survived + timeout == mutants`),
  timeout shares under 15% and strict scores met.
- Update only these rows in `quality/ratchet.tsv` (keep all other rows
  byte-identical):

```tsv
mutation.score	core	90.0	90.0	-	0070-mutation-wave1.md
mutation.score	chrono	80.0	80.0	-	0070-mutation-wave1.md
mutation.score	com	80.0	80.0	-	0070-mutation-wave1.md
```

- Add `docs/adr/0070-mutation-wave1.md` (Accepted, 2026-12-21) naming
  `mutation.score`, baseline table, clusters and test-to-assertion evidence,
  final measured rows, floor rationale, residual survivors and rejected
  alternatives (lowering floors, suppressing/skip tests, crediting timeouts,
  hand-editing scores, changing Mull config). No policy/schema change; the
  ADR records the raised thresholds and measurement.
- Update `docs/agents/quality-gates.md` mutation section with final scores,
  floors and ADR 0070; sync active mutation score/floor prose in
  `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` via `scripts/regenerate-rus-docs.py`),
  `docs/project-overview.md`, `docs/project-brief.md`, `docs/architecture.md`
  where numbers appear, `quality/traceability.tsv` `quality/definition-of-done`
  note if touched, and `CHANGELOG.md`. No spec delta (`skip_specs: true`):
  existing `quality/definition-of-done` requirement already covers floors;
  no new scenario/requirement is added.

## Verification

- `openspec validate mutation-wave1 --strict`;
  `python3 cmake/mutation_score.py --self-test`;
  `python3 cmake/check_mutation.py --self-test`.
- Fresh serialized two-run `scripts/run-mutation.sh build/mutation` with
  `MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2`; confirm
  `quality/mutation.tsv` and `quality/mutation-survivors.tsv` are regenerated
  and `python3 cmake/check_mutation.py --root .` passes.
- `python3 cmake/check_ratchet.py --root .` accepts the three raised rows
  (no other row lowered/removed); `check_architecture_docs.py --root .`,
  `check_docs_links.py --root .`, `check_vocabulary.py --root .`,
  `check_complexity.py --threshold 15`, `scripts/run-quality-gates.sh`, and
  `python3 cmake/report_test_cycle.py --self-test`.
- Affected suites in COM and COM-free builds (core/chrono/com and related
  suites) pass with existing test names/assertions unchanged; verify no
  production/header/source/tool/CMake/spec/exclusion/compile-budget/test-cycle
  budget edits.
- Canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`: all PASS, zero failures, existing named
  skips only; no floors/exclusions/budgets changed; report-only
  `report_test_cycle.py --root .` is informational (do not tighten/fail
  budgets).
- Archive: `graphify update .`, archive the change, run
  `python3 cmake/check_architecture_docs.py --root . --write` twice (second
  clean), verify facts: modules 19, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351
  unchanged; ADRs **68 → 69**, archived changes **352 → 353**. Run
  `--check-change-facts` on the archived change and affected predecessor
  archives per `quality-gates.md` Archive facts item 7; add append-only
  amendments in the same commit if their after-values moved.

## Risks / Trade-offs

- **Stale recorded baseline and moved survivor paths** → D1 mandates a fresh
  serialized measurement before edits; ownership follows the fresh report, not
  old paths.
- **Test overfit to mutants** → D3 requires behavior assertions and rejects
  mutant-specific constants or production hooks; equivalent survivors stay
  residual and are documented.
- **Timing flakiness / timeouts** → serialized `MUTATION_WORKERS=1`,
  `MUTATION_RUNS=2`, `MUTATION_NO_CACHE=1`; timeout is never credited, 15% cap
  remains, and no fixed-sleep/retry tests are added.
- **Mutation runtime cost** → work in cluster batches with targeted suite
  runs and two-run full measurement only at checkpoints; nightly job stays
  unchanged.
- **Floor too aggressive** → planned minima are below the expected measured
  result; if an honest residual blocks one module, the fallback is a recorded
  measured floor rise above the old floor, not lowering or suppression.
