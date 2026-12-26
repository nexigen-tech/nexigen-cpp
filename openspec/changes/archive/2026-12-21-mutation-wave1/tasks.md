# Tasks

Run builds/tests/coverage/matrix/mutation sequentially with `-j 64` (or the
documented mutation build parallelism); never run two heavy jobs concurrently
(AGENTS.md). Tests, measurement metadata, ratchet floors, ADR and docs only:
no production/header/source/tool/CMake/spec edits, no new test targets,
no `NOLINT`/suppressions, no fixed sleeps/retries/quarantine, no timeout
inflation, no lowering/removing any ratchet row, no coverage/compile/test-cycle
budget changes. Keep test CCN ≤12 target (≤15 hard).

## 0. Baseline and fresh mutation measurement

- [x] 0.1 Confirm clean baseline at `HEAD e1c9f3b`: 19 modules, 620 headers
  (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 525 requirements, 4 351 scenarios, 68 ADRs, 352 archived changes; no active
  changes. Record `quality/mutation.tsv` (last run 2026-12-10): core 336 /
  294 killed / 32 survived / 10 timeout / 87.5 / 0 borrowed (floor 85.0),
  chrono 244 / 185 / 59 / 0 / 75.8 / 166 (floor 75.0), com 228 / 169 / 58 / 1 /
  74.1 / 123 (floor 65.0). Note the report is stale (>7 days) and survivor
  paths may have moved after decomposition; stop if active changes or
  overlapping dirty files exist.
- [x] 0.2 Verify the accounting self-tests before any run:
  `python3 cmake/mutation_score.py --self-test` and
  `python3 cmake/check_mutation.py --self-test`; confirm pinned Mull 18
  (`mull-runner`/`mull-ir-frontend-18`) is available and record its version.
- [x] 0.3 Configure/build a fresh `build/mutation` with the CI Mull flags
  (`-DCMAKE_BUILD_TYPE=Debug`, `clang`/`clang++`, `-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line`, `-DNEXIGEN_ENABLE_COM=ON`,
  `-DNEXIGEN_ENABLE_FAULT_INJECTION=ON`, tests ON, tools/examples OFF) and
  build `nexigen_core_tests`, `nexigen_chrono_tests`, `nexigen_com_tests`.
  Run `MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2
  scripts/run-mutation.sh build/mutation`; record the fresh scores, timeout
  shares and owned survivor clusters from `quality/mutation-survivors.tsv`.
  Do not edit tests until this baseline is recorded.

## 1. Behavior tests for `com` survivors

- [x] 1.1 Add focused behavior tests to existing `tests/com/` suites for the
  event/subscriber clusters (`include/nexigen/com/event/event.hpp` 10,
  `com/pubsub/subscriber.hpp` 10, `com/pubsub/variable_subscriber.hpp` 9):
  event metadata/ordering/validation, subscriber receive/lost/queue behavior,
  variable payload handling. Preserve existing test names/order/assertions
  and avoid production hooks or mutant-specific expectations.
- [x] 1.2 Add focused behavior tests for publisher/raw-subscriber/server/
  transport-header and e2e/video clusters (fresh report counts; baseline hints:
  `variable_publisher.hpp` 6, `publisher.hpp` 5, raw-subscriber 7,
  `server.hpp` 3, `transport_header.hpp` 2, small e2e/video files 1 each).
  Use deterministic transport/fake support and existing fixtures; no fixed
  sleeps or retries.
- [x] 1.3 Re-run the affected `com` suite and a fresh serialized mutation
  measurement; confirm the killed owned mutant count rises toward the
  `com` target (at least 183/228 = 80.0% strict) and timeout share stays under
  15%; record the cluster-to-test mapping/evidence for ADR 0070.

## 2. Behavior tests for `chrono` survivors

- [x] 2.1 Add focused behavior tests to existing `tests/chrono/` suites for
  `time_sync_monitor.cpp` (10), `provider.hpp` (9) and domain-map (7)
  clusters: clock/offset transitions, degraded/healthy/recovery selection,
  anchor/scale/domain mapping and rejected sample paths.
- [x] 2.2 Add focused behavior tests for JSON/console sinks (8 + 5), civil
  time (`civil_time.cpp` 8, `civil_time.hpp` 2), timestamp (2), stamp source
  (4 + 1), settings/provider config (2 + 1) and remaining owned clusters from
  the fresh report: serialization/rotation formatting, civil calendar
  boundaries, monotonic/invalid stamps, config/default/error behavior.
  Preserve determinism with injected clocks/temp directories; no fixed sleeps.
- [x] 2.3 Re-run the affected `chrono` suite and a fresh serialized mutation
  measurement; confirm the owned killed count reaches at least 196/244 = 80.0%
  strict and timeout share stays under 15%; record evidence for ADR 0070.

## 3. Behavior tests for `core` survivors

- [x] 3.1 Add focused behavior tests to existing `tests/core/` suites for
  `integrity/sha256.hpp` (6), `settings_io.hpp` (5) and `sink_io.hpp` (5):
  hashing edge/input cases, settings parse/write/error boundaries, sink
  read/write/short-read behavior where the fresh report attributes the
  survivors to `core`.
- [x] 3.2 Address remaining owned core clusters from the fresh report
  (baseline hints: `shard_pool.hpp` 5, `spsc_ring_buffer.hpp` 5,
  `json_field.hpp` 2, `thread_management.hpp` 2, affinity/settings-diagnostic
  1 each; confirm current module ownership after recent moves). Add
  behavior-asserting tests in existing suites; borrowed/other-module mutants
  are out of scope and must not be scored.
- [x] 3.3 Re-run the affected `core` suite and a fresh serialized mutation
  measurement; confirm the owned killed count reaches at least 303/336 = 90.0%
  strict and timeout share stays under 15%; record evidence for ADR 0070.

## 4. Final measurement, ratchet and documentation

- [x] 4.1 Run the final serialized two-run, no-cache measurement with
  `MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2
  scripts/run-mutation.sh build/mutation`; verify two-run reproducibility and
  no stale cache; regenerate `quality/mutation.tsv` and
  `quality/mutation-survivors.tsv`. Confirm strict scores meet planned floors
  `core 90.0`, `chrono 80.0`, `com 80.0` (or record honest measured deviation
  above the old floor with rationale; never lower any floor).
- [x] 4.2 Update only the three `mutation.score` rows in
  `quality/ratchet.tsv` to the final measured floors with `target` equal to
  `floor`, `target_date` `-`, and ADR `0070-mutation-wave1.md`; keep every
  other row byte-identical. Run `python3 cmake/check_ratchet.py --root .` and
  `python3 cmake/check_mutation.py --root .`.
- [x] 4.3 Write `docs/adr/0070-mutation-wave1.md` (Accepted, 2026-12-21):
  baseline table, clusters, tests/assertions evidence, final measured rows,
  floor rows, residual survivors and rejected alternatives. Update
  `docs/agents/quality-gates.md` mutation section, active mutation score/floor
  prose in `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `docs/project-overview.md`, `docs/project-brief.md`, `docs/architecture.md`
  where numbers appear, `quality/traceability.tsv` note if applicable, and
  `CHANGELOG.md`. No spec delta (`skip_specs: true`); no new ADR policy beyond
  the measured floor record.

## 5. Verification and archive

- [x] 5.1 Run static gates sequentially: `openspec validate mutation-wave1
  --strict`; `python3 cmake/mutation_score.py --self-test`;
  `python3 cmake/check_mutation.py --self-test`;
  `python3 cmake/check_mutation.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `python3 cmake/report_test_cycle.py
  --self-test`; `openspec validate --archived --strict` (352 passed / 0 failed
  before archive).
- [x] 5.2 Run affected core/chrono/com (and related) suites in COM and
  COM-free builds; confirm existing test names/order/assertions unchanged,
  new tests deterministic, and no production/header/source/tool/CMake edits.
- [x] 5.3 Run canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage`, `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` as required), then full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all PASS, zero failures, existing named
  skips only; no floor/exclusion changes. Run `report_test_cycle.py --root .`
  report-only; do not tighten/fail budgets. Do not commit generated logs.
- [x] 5.4 Inspect `git diff --name-status` for planned files only (existing
  tests, `quality/mutation.tsv`, `quality/mutation-survivors.tsv`,
  `quality/ratchet.tsv`, ADR 0070, docs/changelog; no production/CMake/spec/
  exclusion/compile-budget/test-cycle-budget files). Run `graphify update .`,
  archive, run `python3 cmake/check_architecture_docs.py --root . --write`
  twice (second clean), verify facts: modules 19, headers 620 (567+53),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525,
  scenarios 4 351 unchanged; ADRs 68 → 69, archived changes 352 → 353. Run
  `--check-change-facts` on the archived change and affected predecessor
  archives per quality-gates item 7 (append-only amendments in the same commit
  if their after-values moved). Confirm `openspec list` empty and `git status`
  clean after commit.

## Workflow follow-up

- Residual after wave 1: record remaining owned survivors and timeout status in
  ADR 0070/`quality/mutation-survivors.tsv`; do not chase zero survivors or
  add mutant-specific assertions. Next priorities remain `scenario-traceability-wave4`,
  tidy residual burndown (tests/tools), and stable compile-time measurement; do
  not lower floors or add suppressions.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
