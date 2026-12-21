# ADR 0070: Mutation wave 1 — behavior tests and raised module floors

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `mutation-wave1`
- **Decision:** Add deterministic behavior-asserting tests in existing suites
  only, re-measure the three mutation modules with pinned Mull 18 and the
  serialized no-cache two-run protocol, and raise the three `mutation.score`
  ratchet floors to **core 90.0 / chrono 80.0 / com 80.0** (ADR-linked to this
  record). No production, public API, CMake target, analyzer/mutation pin,
  scoring rule, timeout cap or coverage/test-cycle budget changes.

## Context

Baseline is clean `HEAD e1c9f3b` (2026-12-21, after
`tidy-critical-burndown` and its verification-deviation record): 19 modules,
620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 525 requirements, 4 351 scenarios, 68 ADRs and 352 archived
changes; no active pre-existing changes.

The previously recorded `quality/mutation.tsv` (last run 2026-12-10) was
older than the gate's seven-day freshness window and its survivor paths
predated decomposition moves (`raw_subscriber.cpp` moved under
`src/com/pubsub/`, runtime files moved under `nexigen/runtime/`). A fresh
serialized, no-cache, two-run baseline was therefore run before any test edit
on a fresh `build/mutation` tree configured with pinned Mull 18
(`mull-runner 0.39.1`, LLVM 18.1.8 plugin) and the CI flags:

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

The fresh honest baseline (owned mutants only; tests excluded; borrowed shared
headers not scored; timeout share under the 15 % cap) was:

| Module | Mutants | Killed | Survived | Timeout | Strict | Borrowed | Existing floor | Planned floor |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `core` | 159 | 135 | 20 | 4 | 84.9 | 179 | 85.0 | **90.0** |
| `chrono` | 304 | 185 | 119 | 0 | 60.9 | 194 | 75.0 | **80.0** |
| `com` | 304 | 188 | 115 | 1 | 61.8 | 127 | 65.0 | **80.0** |

The fresh numbers are lower than the stale 2026-12-10 rows because ownership
follows the current tree (compiled event-system, time-base serialization,
history-writer, service-flags and event-time files now score under their
module) and because the honest protocol requires a two-run kill (one chrono
mutant mixed between runs and correctly counts as survived). The fresh
baseline is authoritative; the stale rows were not trusted for planning.

The owned survivor clusters driving this wave were:

- `core`: `integrity/sha256.hpp` 6, `sink_io.hpp` 6, `settings_io.hpp` 5,
  `detail/json_field.hpp` 2, `src/core/vocabulary_json.cpp` 1.
- `chrono`: `src/chrono/time_base_serialization.cpp` 45,
  `time_sync_monitor.cpp` 10, `provider.hpp` 9, `json_file_sink.hpp` 8,
  `civil_time.cpp` 8, `domain_map.hpp` 7, `time_base_history_writer.cpp` 7,
  `console_sink.hpp` 5, `stamp_source.hpp` 5, `service_flags.cpp` 4,
  `civil_time.hpp` 2, `timestamp.hpp` 2, `settings.cpp` 2 and small
  `service_flags.hpp` / `time_base_history_writer.hpp` / `provider_config.cpp`
  / `stamp_source.cpp` / `vocabulary_json.cpp` clusters.
- `com`: `event_sequence_tracker.cpp` 22, `event.hpp` 9, `event_header.hpp` 9,
  `variable_subscriber.hpp` 9, `event_system.cpp` 9, `event_consumer.hpp` 8,
  `subscriber.hpp` 8, `raw_subscriber.cpp` 7, `variable_publisher.hpp` 6,
  `event_time_source.cpp` 6, `publisher.hpp` 4, `event_producer.hpp` 3,
  `event_sequence_tracker.hpp` 3, `server.hpp` 3, `video_stream_config.cpp` 2,
  small e2e/video/transport-header clusters.

## Decision

### D1. Deterministic behavior tests in existing suites only

All new assertions were added to existing test suites already executed by the
mutation runner (no new test files, targets, headers or production hooks):
`tests/core/core_test.cpp`, `tests/chrono/chrono_test.cpp`,
`tests/com/com_failures_test.cpp` and `tests/com/com_test_main.cpp`. Each test
asserts a documented observable contract (hashing/padding/boundaries, JSON
round-trip and hostile-input behavior, descriptor/error mapping, sequence
tracking, counter progression, metering, serialized options and validation
boundaries) with deterministic fakes, injected clocks/fault state or temporary
directories; no fixed sleeps, retries, quarantine, timeout inflation, NOLINT
suppressions, mutant-ID checks or production changes were introduced.

### D2. Evidence mapping

#### `core` (`+9` kills, baseline 135/159 → 144/159 = 90.6)

- `test_integrity_wave1` in `tests/core/core_test.cpp`: FIPS 180-4 vectors at
  32/55/56/57/63/64/65/100/128-byte padding and block boundaries plus a
  63+2 incremental split; kills `sha256.hpp` L87 (two chunk-subtraction
  mutants), L115 (both padding-length mutants) and L118 (length-byte loop
  increment).
- `test_settings_vocabulary_wave1`: wrong-typed `SettingsDiagnostic` JSON
  leaves the target unchanged; kills `src/core/vocabulary_json.cpp` L116.
- `test_sink_io_wave1`: `fsync_fd(0)` on a valid descriptor, a deterministic
  full-pipe EINTR signal handshake (handler confirms before the reader drains),
  and a deterministic partial-write handshake with a 4 KiB pipe window; kills
  `sink_io.hpp` L127, L87 and L90 (`written < 0` → `>=`).

Remaining `core` survivors are equivalent/unreachable comparisons
(`json_field.hpp` size-boundary equality, `settings_io.hpp` loop/EOF/EINTR
arms, `sha256.hpp` overwritten out-of-bounds word read, `sink_io.hpp`
zero-write/observer arms) and four timeouts in `sha256.hpp` (`update`/`finish`
loop mutants) and `sink_io.hpp` (EINTR/errno loop mutant); no timeout was
traded for a kill.

#### `chrono` (`+74` kills, baseline 185/304 → 259/304 = 85.2)

- `test_wave1_domain_coefficient_json`: full `DomainCoefficient` JSON
  round-trip, name truncation/full-width bound including `reserved[0]`,
  uint16 max/overflow rejection, int64 min/max acceptance and hostile inputs;
  kills `time_base_serialization.cpp` `read_uint`/`read_int`/`read_name`/
  `name_view` clusters.
- `test_wave1_timebase_serialization`: `TimeBaseBlock`/`TimeSnapshot`
  to_json/from_json with two rows/domains and 33-item cap, count-only fallback,
  boot-UUID short/full/37/40-byte bounds and history JSON; kills the remaining
  serialization/block/snapshot/history-entry survivors.
- `test_wave1_time_sync_monitor`: negative elapsed window suppression,
  overflow-guard boundary and scale-down arithmetic, negative-rate boundary
  and clock-backed offset bracket; kills `time_sync_monitor.cpp` arithmetic,
  guard and rate-window survivors.
- `test_wave1_provider`: direct-provider destructor flush, custom meter
  `acquire_exhausted`/`snapshot_failed` counters and realtime/offset bracket;
  kills `provider.hpp` guard and arithmetic survivors.
- `test_wave1_sinks_and_writer`: `JsonFileSink` descriptor-0 lifecycle and
  JSON-line write/flush, exact `ConsoleSink` line including newline,
  `TimeBaseHistoryWriter` descriptor-0 append/flush/destructor and sink thunk;
  kills the fd-guard/append/buffer and writer survivors.
- `test_wave1_flags_civil_and_config`: `ServiceFlags` text/array/numeric
  parsing and flags, civil dates across century leap rules (1900-03-01,
  2000-02-29, 2100-03-01) and year-zero rendering, and
  `ProviderConfig` zero/negative interval parsing.
- `test_wave1_stamp_source`: calibrated fast-path re-anchor boundary using the
  fault-injection test state and `__rdtsc()` ticks anchor.

Residual `chrono` survivors (45 incl. one timeout) are dominated by
equivalent boundary comparisons in `domain_map.hpp` (7), `timestamp.hpp` (2)
and `time_base_serialization.cpp`/`json_file_sink.hpp`/`console_sink.hpp`
equality-only arms, unreachable year/era arms in `civil_time.cpp` (6),
`provider.hpp` clock-failure branches without a clock-failure injection point
(3), `time_sync_monitor.cpp` clamped/duplicate arms (4), mixed-run fast-path
counting in `stamp_source.hpp` (1 of 4), and the `service_flags.cpp`
separator mutant that times out only in the mutated binary (1).

#### `com` (`+75` kills, baseline 188/304 → 263/304 = 86.5)

- `test_wave1_event_options_and_try_wait`: default event-service limits
  (16/16/36), configured notifier/listener limits and non-blocking
  `try_wait` collection/empty behavior; kills `event.hpp` option and try_wait
  branches.
- `test_wave1_pubsub_options_config`, `test_wave1_transport_header_edges`,
  `test_wave1_subscriber_sequence_cursor`,
  `test_wave1_publisher_and_variable_moves`,
  `test_wave1_variable_moves_and_invalid`,
  `test_wave1_publisher_header_exhaustion_and_raw`,
  `test_wave1_method_and_server_edges`: fixed/variable service option config,
  full-width app-id view and long JSON truncation, duplicate/backward/gap
  sequence cursor behavior and 16-publisher overflow, fixed/variable
  move/self-move paths, raw no-header fixed service, and server pending count
  with both `received > answered` and `answered > 0`.
- `test_wave1_event_header_and_values`: `EventHeader` full-width app-id view,
  all five flag predicates, legacy domain promotion, long app-id truncation
  with sentinel, `HardwareMetadata` legacy tick flag and `ChannelConfig`
  validation boundaries plus `max_nodes` sum.
- `test_wave1_event_sequence_tracker`: direct single-publisher progression,
  gap, duplicate, reset boundary, restart, app-id change and multi-publisher
  cursor table/overflow/identity behavior; kills 21 of the 22 observable
  `event_sequence_tracker.cpp` survivors (the remaining `>` → `>=` gap arm is
  equivalent after the equality arm returns).
- `test_wave1_event_channel_and_time_source`: EventChannel consumer with a
  custom meter and manual enveloped publisher for delivered/gap/duplicate
  counts and loss-domain mapping, EventProducer meter binding, and
  `event_now_ns` bracket/epoch/id helpers.
- `test_wave1_variable_options_and_equal_delivery`: zero/positive variable
  service option enforcement and equal-delivery peak behavior (`queued=0`).
- `test_wave1_e2e_and_video_edges`: E2E pending/server/client counter
  progression and descriptor extradata parsing order.

Residual `com` survivors (41 incl. one timeout) are concentrated in
`subscriber.hpp` (7) / `raw_subscriber.hpp`-driven `raw_subscriber.cpp` (7) /
`variable_publisher.hpp` (5) / `variable_subscriber.hpp` (3) /
`publisher.hpp` (3): pointer guards that are no-ops under the default
`NullMeter`, zero-option branches whose transport clamp/default matches the
base path, `sizeof(T)==1` arithmetic identity in variable payload bounds,
per-port `subscriber_history_request` branches, and equality-only comparisons.
The remaining survivors are one timeout in `waitset.hpp`, unreachable
`UINT32_MAX` video-frame size, `event_time_source.cpp` epoch internals not
observable beyond nonzero/uniqueness, and equality-only header/name bounds.

### D3. Measured result and ratchet

Final serialized no-cache two-run measurement (`MUTATION_NO_CACHE=1
MUTATION_WORKERS=1 MUTATION_RUNS=2 scripts/run-mutation.sh build/mutation`):

| Module | Mutants | Killed | Survived | Timeout | Strict | Borrowed | Timeout share | Floor | Plan met |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| `core` | 159 | 144 | 11 | 4 | 90.6 | 179 | 2.5 % | 90.0 | yes (+9 kills) |
| `chrono` | 304 | 259 | 44 | 1 | 85.2 | 194 | 0.3 % | 80.0 | yes (+74 kills) |
| `com` | 304 | 263 | 40 | 1 | 86.5 | 127 | 0.3 % | 80.0 | yes (+75 kills) |

Only the three `mutation.score` rows in `quality/ratchet.tsv` were changed:

```tsv
mutation.score	core	90.0	90.0	-	0070-mutation-wave1.md
mutation.score	chrono	80.0	80.0	-	0070-mutation-wave1.md
mutation.score	com	80.0	80.0	-	0070-mutation-wave1.md
```

The floors equal the planned targets, `target_date` stays `-`, and no other
ratchet row was lowered, removed or altered. No spec delta is required
(`skip_specs: true`): the existing `quality/definition-of-done` requirement
already requires every module to meet its `mutation.score` floor.

### D4. Residual survivors and rejected alternatives

Residual survivors per module (kept in
`quality/mutation-survivors.tsv`): `core` 15 (11 survived, 4 timeout),
`chrono` 45 (44 survived, 1 timeout), `com` 41 (40 survived, 1 timeout).
They are equivalent/unreachable boundary or no-op-guard mutants, or
hard-to-inject clock-failure/timeout arms described above; they were left
surviving and recorded rather than chased with mutant-specific assertions,
suppressions or timeout inflation. All three strict scores meet the planned
floors with timeout shares far below the 15 % cap.

Rejected alternatives: lowering floors; removing modules from the runner;

Rejected alternatives: lowering floors; removing modules from the runner;
crediting timeouts or the effective score; hand-editing `mutation.tsv`;
suppressing/skipping tests or adding `NOLINT`; adding production hooks or
mutant-specific constants; changing Mull configuration, analyzer pin, worker
count, run count, freshness window or timeout cap; and adding new test targets
or files. Residual equivalent/unreachable mutants are recorded rather than
chased, and no behavior-asserting kill was replaced by a timeout.

## Verification

- Accounting self-tests pass:
  `python3 cmake/mutation_score.py --self-test`,
  `python3 cmake/check_mutation.py --self-test`.
- Final serialized no-cache two-run measurement:
  `MUTATION_NO_CACHE=1 MUTATION_WORKERS=1 MUTATION_RUNS=2
  scripts/run-mutation.sh build/mutation`; `python3 cmake/check_mutation.py
  --root .` passes with fresh timestamps, arithmetic consistency, timeout
  shares under 15 % and strict floors met.
- Static gates pass: `openspec validate mutation-wave1 --strict`,
  `check_ratchet.py --root .`, `check_architecture_docs.py --root .`,
  `check_docs_links.py --root .`, `check_vocabulary.py --root .`,
  `check_complexity.py --threshold 15`, `run-quality-gates.sh`,
  `report_test_cycle.py --self-test`.
- No production, header, `src/`, `tools/`, `cmake/`, `scripts/`, CMake target,
  spec, coverage exclusion, compile-budget or test-cycle-budget edits; only
  existing tests, mutation metadata, three ratchet rows, this ADR, current
  docs/changelog changed.
