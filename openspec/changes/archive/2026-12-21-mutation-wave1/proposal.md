# Proposal

## Why

Mutation testing is the release bar's strongest signal that tests detect real
behavioral defects rather than merely execute lines. The honest, owned scores
in `quality/mutation.tsv` are currently **core 87.5 / chrono 75.8 / com 74.1**
against floors **85.0 / 75.0 / 65.0**: all three clear their floors, but the
remaining owned survivors are concentrated in a few high-value clusters and
the floors do not yet lock in stronger test coverage.

Recorded baseline (`quality/mutation.tsv`, last run 2026-12-10):

| Module | Owned mutants | Killed | Survived | Timeout | Strict score | Borrowed | Floor |
|---|---:|---:|---:|---:|---:|---:|---:|
| `core` | 336 | 294 | 32 | 10 | 87.5 | 0 | 85.0 |
| `chrono` | 244 | 185 | 59 | 0 | 75.8 | 166 | 75.0 |
| `com` | 228 | 169 | 58 | 1 | 74.1 | 123 | 65.0 |

The recorded report is older than the gate's seven-day freshness window and
the survivor path list predates recent decomposition moves
(for example `raw_subscriber.cpp` now lives under `src/com/pubsub/` and
`thread_management.hpp`/`shard_pool.hpp`/`spsc_ring_buffer.hpp` live under
`nexigen/runtime/`). A fresh serialized baseline on the current tree is
therefore the first implementation step. The largest survivor clusters to
work first are:

- **`com` (58 survived + 1 timeout):** `event.hpp` 10,
  `pubsub/subscriber.hpp` 10, `pubsub/variable_subscriber.hpp` 9,
  raw-subscriber logic 7, `pubsub/variable_publisher.hpp` 6,
  `pubsub/publisher.hpp` 5, `pubsub/server.hpp` 3,
  `pubsub/transport_header.hpp` 2 and small e2e/video clusters.
- **`chrono` (59 survived):** `time_sync_monitor.cpp` 10,
  `provider.hpp` 9, `json_file_sink.hpp` 8, `civil_time.cpp` 8,
  `domain_map` 7, `console_sink.hpp` 5, `stamp_source.hpp` 4 and small
  civil-time/timestamp/settings/provider-config clusters.
- **`core` (32 survived + 10 timeout):** `integrity/sha256.hpp` 6,
  `settings_io.hpp` 5, `runtime/shard_pool.hpp` 5, `sink_io.hpp` 5,
  `runtime/spsc_ring_buffer.hpp` 5, `json_field.hpp` 2 and small
  thread-management/affinity/settings-diagnostic clusters (ownership to be
  confirmed by the fresh report).

## What Changes

- **Add focused behavior-asserting tests** in existing suites only:
  - `tests/com/` (`com_pubsub_test.cpp`, `com_failures_test.cpp`,
    `com_e2e_test.cpp`, `event_system_*_test.cpp` where exact) for
    event/subscriber/variable-subscriber/raw-subscriber/publisher/server/
    transport-header/e2e/video contracts;
  - `tests/chrono/` (`chrono_test.cpp`, `time_base_test.cpp`,
    `provider_counters_test.cpp`) for time-sync monitor, provider, JSON/console
    sink, civil-time/domain-map, stamp-source and settings contracts;
  - `tests/core/` (`core_test.cpp`, `worker_thread_test.cpp`,
    `diagnostic_test.cpp`, JSON-free tests where exact) for SHA-256,
    settings I/O, sink I/O, shard-pool/SPSC/thread-management/affinity/
    JSON-field contracts where the fresh report attributes the survivors to
    `core`.
  Each new test asserts a documented observable contract, not a Mull-specific
  implementation detail. No production code, public API, header, `src/`,
  `tools/`, CMake target or new test file changes.
- **Keep tests deterministic and within the architecture rules:** no fixed
  sleeps, retries, quarantine or timeout inflation; inject clocks/fakes/temp
  dirs where needed; test CCN target ≤12 (hard ≤15); preserve existing test
  names, order, assertions and coverage floors/exclusions.
- **Re-measure with the pinned Mull 18 serialized protocol** on a fresh
  `build/mutation` tree:
  `MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2
  scripts/run-mutation.sh build/mutation` (the two-run merge keeps a mutant
  killed only when every run kills it and timeout only when every run times
  out). Update `quality/mutation.tsv` and `quality/mutation-survivors.tsv`.
- **Raise the mutation ratchet floors** in `quality/ratchet.tsv` (rows
  `mutation.score` only) to the measured wave-1 targets:
  - `core` **85.0 → 90.0** (needs at least 303 / 336 kills, +9 over baseline);
  - `chrono` **75.0 → 80.0** (needs at least 196 / 244 kills, +11);
  - `com` **65.0 → 80.0** (needs at least 183 / 228 kills, +14).
  Target equals floor, so `target_date` stays `-`; cite
  `0070-mutation-wave1.md`. Never lower or remove an existing row; if the
  final measured score exceeds a target, the floor still is the planned minimum
  (or the higher measured floor if recorded in ADR 0070). If a module cannot
  honestly reach its planned floor without non-behavioral or flaky tests,
  raise it to the strictly measured value above the old floor and record the
  deviation and rationale in ADR 0070/CHANGELOG.
- **Record the decision and documentation:** add
  `docs/adr/0070-mutation-wave1.md` (Accepted, 2026-12-21) with baseline,
  survivor clusters, test/assertion mapping, measured scores, floor rows,
  residual survivors and verification; update the mutation section of
  `docs/agents/quality-gates.md`, active score/floor mentions in
  `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`),
  `docs/project-overview.md`, `docs/project-brief.md`, `docs/architecture.md`
  where numbers are present, `quality/traceability.tsv` `quality/definition-of-done`
  note/tests if needed, and `CHANGELOG.md`. No spec delta: the existing
  `quality/definition-of-done` requirement already requires every module to
  meet its `mutation.score` floor; `.openspec.yaml` sets `skip_specs: true`.

## Capabilities

### Modified Capabilities

None. This adds tests, refreshes the honest measurement artifacts and raises
existing ratchet floors without changing requirements, scenarios or product
behavior; no spec delta is required.

## Impact

- **Tests only in product tree:** existing `tests/com/`, `tests/chrono/` and
  `tests/core/` sources; no `include/`, `src/`, `tools/`, `cmake/`, `scripts/`
  or `tests/CMakeLists.txt` changes.
- **Quality metadata:** `quality/mutation.tsv`,
  `quality/mutation-survivors.tsv`, `quality/ratchet.tsv` (only three
  `mutation.score` rows), `quality/traceability.tsv` note if applicable.
- **Docs:** `docs/adr/0070-mutation-wave1.md`, `docs/agents/quality-gates.md`,
  `docs/project-overview-rus.md` (+ `.doc`), `docs/project-overview.md`,
  `docs/project-brief.md`, `docs/architecture.md` where current mutation
  scores/floors are stated, and `CHANGELOG.md`.
- **No behavior, dependency, budget or exclusion changes:** no new test
  targets, no new libraries, no analyzer/mutation pin or runner changes, no
  coverage exclusions, compile budgets or test-cycle budget edits.
- **Gates:** `openspec validate mutation-wave1 --strict`;
  `python3 cmake/mutation_score.py --self-test`;
  `python3 cmake/check_mutation.py --self-test`; fresh serialized
  `scripts/run-mutation.sh build/mutation`; `python3 cmake/check_mutation.py
  --root .`; `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; affected core/chrono/com suites in COM and
  COM-free builds; canonical coverage tiers sequentially with `-j 64`; full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 525, scenarios 4 351 unchanged; ADRs **68 → 69**, archived
  changes **352 → 353**.

See [amendment.md](amendment.md) for the successor archive fact correction.
