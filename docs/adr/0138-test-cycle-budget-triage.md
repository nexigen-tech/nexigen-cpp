# ADR 0138: Test-cycle budget triage and scheduling refresh

- **Status:** Accepted
- **Date:** 2026-12-30
- **Change:** `test-cycle-budget-triage`
- **Decision:** Triage the report-only test-cycle overruns from ADR 0080,
  remove the optional `nexigen_packaging_tests` mutex from the shared
  `nexigen-heavy-com` chain while keeping its isolated temporary work and
  assertions, isolate the resulting nested-build and compile-cost probe
  contention through test scheduling rather than thresholds, refresh all ten
  `quality/test-cycle-budget.tsv` rows from the final clean matrix and coverage
  measurements with `ceil(measured_s × 1.15)` and ADR 0138, and keep the budgets
  strictly report-only. No production C++/header/API/target/behavior, test
  name/count/assertion/timeout/skip, coverage floor, ratchet row or
  release-bar gate changes.

## Context

ADR 0080 set the report-only ceilings from its 2026-12-22 measurement. Since
then the suite grew from 141/248 to 191/341 tests per COM-free/COM mode because
of new quality capabilities and guards, and `com-transport-backend-seam`
(ADR 0136) added `nexigen_test_mutual_exclusion(nexigen_packaging_tests)`
(~16–17 s nested configure/stub build) to the shared `nexigen-heavy-com`
chain plus the ~3 s `nexigen_com_transport_backend_test` in every cell. The
last all-PASS evidence before this triage (2026-12-30, matrix wall sum
1307 s) showed 5 of 10 report-only scopes over budget, and a later local rerun
recorded an `asan-com` `nexigen_can_client_tests` failure. The triage therefore
started from a clean all-PASS sequential matrix, separated seam scheduling
overhead from legitimate growth and host noise, and never adjusted a ceiling
from a failing cell.

Facts on entry: 18 modules, 534 headers (480 public + 54 detail), 276
`source_cpp`, 22 CLI tools, 249 capabilities, 1 913 requirements, 5 880
scenarios, 136 ADRs and 428 archived changes; ledger at 1 180 data rows
(96 snapshots, zero preflight).

## Triage

Clean pre-optimization baseline measured on 2026-12-30 after clearing stale
`/tmp/iceoryx2` and `/dev/shm/iox2_*` service state (`scripts/run-test-matrix.sh
-j 64`, all eight cells PASS, 191/341 tests per mode, only the existing named
skips):

| Scope | Old budget (s) | Clean baseline measured (s) | Seam contribution | Remaining growth vs ADR 0080 |
|---|---:|---:|---|---|
| `debug-nocom` | 68 | 60 | packaging lock ~17 s on the build-only/quality chain; not on the longest unlocked path | +1 s vs ADR 0080 59 s (noise / +50 tests) |
| `debug-com` | 166 | 249 | packaging lock 16.5 s + `nexigen_com_tests` lock 3.2 s + seam test 3.0 s | ~83 s vs ADR 0080 144 s (+93 COM tests) |
| `release-nocom` | 67 | 58 | packaging lock ~17 s chain-only | 0 s vs ADR 0080 58 s |
| `release-com` | 163 | 240 | packaging lock 16.2 s + `nexigen_com_tests` 2.9 s + seam test 2.9 s | ~77 s vs ADR 0080 141 s |
| `tsan-nocom` | 98 | 81 | packaging lock ~17 s chain-only | -4 s vs ADR 0080 85 s |
| `tsan-com` | 203 | 286 | packaging lock 16.8 s + `nexigen_com_tests` 3.4 s + seam test 3.2 s | ~87 s vs ADR 0080 176 s |
| `asan-nocom` | 80 | 62 | packaging lock ~17 s chain-only | -7 s vs ADR 0080 69 s |
| `asan-com` | 195 | 287 | packaging lock 17.2 s + `nexigen_com_tests` 3.7 s + seam test 3.4 s | ~94 s vs ADR 0080 169 s |
| `coverage` | 208 | 162.02 | none (COM-free); unchanged suite | -18.3 s vs ADR 0080 180.34 s |
| `coverage-com` | 327 | 397.15 | packaging lock ~17 s + `nexigen_com_tests` ~3 s + seam test ~3 s | ~90 s vs ADR 0080 283.96 s |

The wall-time sum of the clean baseline was 60 + 249 + 58 + 240 + 81 + 286 +
62 + 287 = 1 323 s (rounded per-cell wall). The seam contribution is ~20–24 s
per COM cell; the rest is stable test-count/runtime growth since ADR 0080
(+50/+93 tests per mode) rather than removable host noise. The two repeat
Debug soak sets after the scheduling change confirmed stable walls (233–234 s
COM, 56 s COM-free each run).

## Decisions

### D1. Reclaim the safe packaging serialization overhead

`nexigen_packaging_tests` configures and builds only isolated temporary
directories under `tempfile.TemporaryDirectory`, uses no raw iceoryx2 services
or shared test resources, and already ran unlocked from other tests only
because of an inherited lock. `nexigen_test_mutual_exclusion(
nexigen_packaging_tests)` was removed from `tests/CMakeLists.txt`; its test
name, labels, timeout, coverage and assertions are unchanged. The
`nexigen_com_tests` shared lock remains because its raw COM usage was not
proven collision-safe and its ~3 s saving is not worth a service-collision
risk. No other `RESOURCE_LOCK`/`RUN_SERIAL` assignment and no `RUN_SERIAL`
allowlist entry changed (nine allowlisted exclusive tests remain).

### D2. Contain nested-build and compile-probe contention by scheduling

Unlocking the nested packaging build exposed CPU contention with the
compile-cost self-test `nexigen_com_dependencies_gate_selftest`, whose
`error.hpp` standalone-compile CPU bound is 0.45 s (alone ~0.42–0.43 s). Under
full `-j 64` load the probe measured 0.475–0.641 s when scheduled beside
compile-heavy work. Chosen fallback (no assertion, threshold, timeout or test
contract changed):

- reduce the nested stub-smoke build target scope to the `nexigen_com` target
  (the configured compile-command database leak scan still covers all
  configured sources and the stub configure/build smoke assertions are kept),
  build it with `-j 4`, run the packaging test at nice 19, and reserve CTest
  `PROCESSORS 32` so it only starts once the machine is not saturated and its
  ~14 s runtime stays hidden behind the heavy-COM chain;
- reserve CTest `PROCESSORS 64` for `nexigen_com_dependencies_gate_selftest`
  so the tight CPU-bound compile probe runs alone at the end of a cell
  (+~2.6 s per cell), still without changing its assertions or timeout.

The soak results confirm no new flakes, service collisions or wall regression:
three consecutive clean Debug COM runs (234/233/234 s) and three clean Debug
COM-free runs (56/56/56 s).

### D3. `asan-com` CAN client failure diagnosis and fix

The earlier `asan-com` `nexigen_can_client_tests` failure (`full publisher
queue reports BufferFull and increments failed count`) initially disappeared
after clearing stale iceoryx2 services in `/tmp/iceoryx2` and `/dev/shm`, which
showed stale-service residue can contaminate a rerun, but a clean standalone
ASAN reproduction failed 3/10 runs with no service residue and no peer CAN
test running (ruling out an unlocked CAN-peer collision). Root cause is
test-local scheduling: `CanPublisher::send` fills a single-producer ring while
the `CanPublisher` worker thread drains it concurrently; when main and worker
run on different CPUs the 20 000-send loop can be drained as fast as it is
filled, so the ring never reports `BufferFull`. Pinning the test to one CPU
serializes main and worker: 10/10 standalone runs passed. The test now carries
`set_tests_properties(nexigen_can_client_tests PROPERTIES PROCESSOR_AFFINITY TRUE)`
in `tests/CMakeLists.txt`; no assertion, contract, test name or timeout
changed.

### D4. Refresh report-only ceilings with ADR 0138

After D1–D3 the final clean sequential matrix and coverage runs measured:

| Scope | Measured (s) | Old budget (s) | New budget `ceil(measured × 1.15)` (s) |
|---|---:|---:|---:|
| `debug-nocom` | 57 wall | 68 | 66 |
| `debug-com` | 234 wall | 166 | 270 |
| `release-nocom` | 55 wall | 67 | 64 |
| `release-com` | 227 wall | 163 | 262 |
| `tsan-nocom` | 78 wall | 98 | 90 |
| `tsan-com` | 268 wall | 203 | 309 |
| `asan-nocom` | 59 wall | 80 | 68 |
| `asan-com` | 271 wall | 195 | 312 |
| `coverage` | 160.21 CTest real | 208 | 185 |
| `coverage-com` | 396.13 CTest real | 327 | 456 |

All ten rows in `quality/test-cycle-budget.tsv` use the ADR column
`0138-test-cycle-budget-triage.md` and the report shows 10/10 `within` against
these final measurements (matrix wall sum 1 249 s, down from the clean
baseline 1 323 s). `cmake/report_test_cycle.py` grammar, self-test,
warning-only exit-0 behavior and gate wiring are unchanged: overruns remain
report-only warnings and never fail a cell, tier, gate or release bar.

## Rejected alternatives

- Deleting, skipping or merging tests, or weakening assertions/latency gates,
  including raising the compile-cost bound instead of scheduling isolation.
- Adding retries, quarantine rows or inflating timeouts for daemon smoke or CAN
  tests.
- Increasing lock coverage or keeping `nexigen_packaging_tests` on the shared
  `nexigen-heavy-com` chain (reclaims none of the ~17 s and hides a
  temp-directory-only test behind COM serialization).
- Enforcing wall-time gates or adding release-bar rows; budgets stay planning
  references only (ADR 0068).
- Leaving the stale ADR 0080 ceilings in place without triage or recording
  values from a failing cell.

## Verification

- Clean baseline matrix all PASS; after D1–D3 the final sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` all PASS with only the existing named
  skips, 100 % of tests, and fresh per-cell logs/`test-matrix-summary.tsv`.
- `scripts/validate.sh --tier coverage --j 64` and `--tier coverage-com -j 64`
  both PASS with fresh gcov logs; `python3 cmake/report_test_cycle.py --root .`
  reports 10/10 `within`; `--self-test` passes; `check_test_scheduling.py`
  (`--root` and `--self-test`) and `test_scheduling_policy_test.py` pass.
- Three consecutive Debug COM-free and COM `-j 64` soak runs pass with zero
  failures, only the pre-existing named skips and no service collisions.
- Targeted quality/docs tests, static gates, strict OpenSpec validations
  (`test-cycle-budget-triage`, `--specs`, `--archived`) pass; no production
  `include/`/`src/`/target/API/schema/floor/budget change; facts close out at
  18/534/480/54/276/22/249/1913/5880/137/429 with the 1 277-row ledger (97
  snapshots, zero preflight).
