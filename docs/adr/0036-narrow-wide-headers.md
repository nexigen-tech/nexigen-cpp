# ADR 0036 — Narrowing the wide header set: mechanical and structural cuts

- **Status:** Accepted
- **Date:** 2026-12-13
- **Scope:** `include/nexigen/app/{command_line,telemetry_layout,app_settings,telemetry_core}.hpp`,
  `src/app/{app_settings,command_line,telemetry_layout}.cpp`,
  `src/app/settings_bootstrap.cpp`, `src/exec/control/execution_manager.cpp`,
  `include/nexigen/metrics/metrics_settings.hpp`,
  `include/nexigen/logging/file_logger.hpp`,
  `include/nexigen/hw/can/com/{can_receiver,can_transmitter}.hpp`, their units and tests,
  `quality/build-budget.tsv`, `openspec/specs/app/settings/spec.md`,
  `CHANGELOG.md`, `docs/agents/architecture-rules.md`, `README.md`
- **Change:** `openspec/changes/narrow-wide-headers`
- **Spec:** `app/settings`, `quality/header-cost`
- **Gates:** `cmake/check_header_closure.py`, `cmake/check_build_budget.py`,
  `cmake/check_layering.py`, `cmake/check_vocabulary.py`, the logging allocation trap
  and producer latency gate (`nexigen_logging_tests`), the chrono TSC gates,
  `tests/packaging/smoke_test.sh`

## Context

`header_closure_over_50` was the last unmet dated target: the count of public headers whose
transitive project-include closure exceeds 50 against a target of 12 by 2027-06-30. The
baseline measured on 2026-12-13 with the shared `cmake/header_graph.py` walk plus the
`api_headers` rule of `cmake/check_build_budget.py` is **22** wide public headers.

A graph simulation over candidate include eliminations said the target needed two groups: four
mechanical include removals (22 → 16) and four structural edits (16 → 12). The measured outcome
is **13**: three structural cuts work, and the logger composition the simulation assumed is not
implementable for a header-only class template (D3). The target is re-scoped to the measured
value (D5).

## Baseline: the 22 wide headers

Measured 2026-12-13 (closure = transitive project headers, the header itself not counted):

| # | Header | Closure |
|---:|---|---:|
| 1 | `app/policies/iceoryx2_policy.hpp` | 141 |
| 2 | `app/policies/policies.hpp` | 130 |
| 3 | `app/telemetry_core.hpp` | 125 |
| 4 | `app/policies/file_policy.hpp` | 119 |
| 5 | `app/policies/console_policy.hpp` | 117 |
| 6 | `exec/instance/instance_lifecycle.hpp` | 108 |
| 7 | `app/policies/null_policy.hpp` | 104 |
| 8 | `app/command_line.hpp` | 102 |
| 9 | `exec/instance/instance_settings.hpp` | 102 |
| 10 | `synchro/sync_generator.hpp` | 102 |
| 11 | `app/telemetry_layout.hpp` | 101 |
| 12 | `app/app_settings.hpp` | 98 |
| 13 | `synchro/sync_runner.hpp` | 98 |
| 14 | `synchro/sync_consumer.hpp` | 91 |
| 15 | `hw/can/com/can_client.hpp` | 70 |
| 16 | `logging/iceoryx2_logger.hpp` | 64 |
| 17 | `hw/can/com/virtual_can_driver.hpp` | 60 |
| 18 | `metrics/metrics_settings.hpp` | 60 |
| 19 | `app/application_events.hpp` | 57 |
| 20 | `hw/can/com/can_receiver.hpp` | 55 |
| 21 | `hw/can/com/can_transmitter.hpp` | 53 |
| 22 | `logging/file_logger.hpp` | 52 |

## Simulation and measured per-cut results

The simulation removes one include edge at a time and recomputes every closure. It says which
edges must disappear; it does not prove the edit compiles, so every step was re-measured after
the edit. The table records both numbers; the measured column is the record.

### D1. Group A — mechanical (22 → 16)

| Header | Edge removed | Closure before → measured | Wide count after |
|---|---|---:|---:|
| `app/command_line.hpp` | `app/app_settings.hpp` (forward-declare `Settings`) | 102 → **10** | 21 |
| `app/telemetry_layout.hpp` | `app/app_settings.hpp` (forward-declare the subsystem settings; the settings overload moved to `telemetry_layout.cpp`) | 101 → **6** | 18 |
| `metrics/metrics_settings.hpp` | `metrics/metric_provider.hpp` → `metric_provider_config.hpp` | 60 → **35** | 17 |
| `logging/file_logger.hpp` | `logging/concepts/logger_concept.hpp` | 52 → **50** | **16** |

Side effects: `exec/instance/instance_lifecycle.hpp` (108) and
`exec/instance/instance_settings.hpp` (102) leave the wide set because they included
`app/command_line.hpp` and `app/telemetry_layout.hpp`; `app/app_settings.hpp` falls 98 → 82
through the `metrics` swap.

*Measured correction:* the `file_logger` cut also removes the header-level
`static_assert(concepts::Logger<FileLogger<>>)`, because the concept header was the only source
of the concept. The pin is already in `tests/logging/null_logger_test.cpp` for `FileLogger<>`
and `FileLogger<64, 128>`, so the contract stays tested, not asserted at the header.

### D2. Group B — the CAN adapters forward-declare the producer

`can_receiver`/`can_transmitter` already hold `com::EventProducer<T>*` members; the include only
supplied the template head. Both headers now declare the same constrained template
(`template <com::concepts::EventPayload T, core::concepts::MeterLike M> class EventProducer;`)
and spell `EventProducer<T, core::NullMeter>` at the use sites, because a class-template
declaration may not repeat the definition's default argument. The units include
`event_producer.hpp` where the producer is complete.

| Header | Closure before → measured | Wide count after |
|---|---:|---:|
| `hw/can/com/can_receiver.hpp` | 55 → **48** | 15 |
| `hw/can/com/can_transmitter.hpp` | 53 → **40** | 14 |

### D3. Group B — the Iceoryx2 logger keeps inheritance (measured blocker)

The design's first choice was composition of `detail::LoggerCore<...>`. It is not implementable:

- `Iceoryx2Logger<ShardCapacity, MessageCapacity, MaxThreads, M>` is a header-only class
  template. The core type is a different type per instantiation, and both constructing it and
  calling `log()`/`flush()`/diagnostics need the complete type inside the template.
- Out-of-line definitions would need explicit instantiation of a public template with an open
  parameter set; the tree alone uses five combinations.
- A type-erased core would put a virtual dispatch on the producer hot path, which the wait-free
  mandate and the producer latency gate forbid.

The recorded fallback (narrow `logger_core.hpp`) does not reach 50 either: the core's `Producer`
and `Worker` members are the heavy types and must stay complete for the derived class. The
logger therefore keeps inheritance and stays at **64**; the cut moves to a redesigned,
non-template logging core (runtime capacities or a pimpl transport) in a separate programme. No
producer-path code changed, so the allocation trap and the latency gate are unaffected.

### D4. Group B — tracing settings behind an accessor

`Settings` holds `std::shared_ptr<const tracing::Settings> tracing_storage` and exposes
`const tracing::Settings& tracing() const`; empty storage returns the built-in defaults.
`void set_tracing(tracing::Settings)` publishes a merged value copy-on-write (cold path).

The accessor alone cannot keep the loading, serialization and startup-rewrite behaviour: the
loader, the execution manager's stream-path rewrite and the tests mutate tracing after the
aggregate exists. Copies share the immutable value, so the aggregate stays cheaply copyable and
`Settings` stays an aggregate; only the fourth positional slot changed type, and the
compatibility test exercises it with the storage and `set_tracing`. The complete type is needed
only in `app/app_settings.cpp` (accessor, setter, serializer, loader).

*Alternative:* `unique_ptr` + a deep-copying copy constructor. Rejected: the aggregate is copied
in setup paths and the deep copy adds allocations for no benefit.

| Header | Closure before → measured | Wide count after |
|---|---:|---:|
| `app/app_settings.hpp` | 82 → **47** | **13** |

### D5. Scope stops at 13

The dated target is re-scoped from 12 to the measured **13**. The remaining clusters need object
graphs to change (policies hold logger/meter/sink instances, `synchro` holds a consumer,
`telemetry_core` holds every subsystem), which is a separate programme with its own risk profile.
The budget carries the measured value as both ceiling and target, following ADR 0035's rule that
"the ceiling is the truth".

*Alternative:* keep 12 as the dated target. Rejected: the last cut is not header hygiene, and a
target the tree cannot reach by design would sit as a stale aspiration.

## Blast radius: `settings.tracing` as a member

`git grep '\.tracing\b'` on 2026-12-13 found these member uses of the aggregate; every one is
updated:

| Site | Use | Accessor form |
|---|---|---|
| `app/telemetry_core.hpp:859` | pass to `emplace_trace_sink` | read → `tracing()` |
| `app/telemetry_core.hpp:866` | read `options` | read → `tracing()` |
| `src/app/settings_bootstrap.cpp:146` | read `diagnostics` | read → `tracing()` |
| `src/exec/control/execution_manager.cpp:173` | **write** `sink.path` | write → `set_tracing()` |
| `src/exec/control/execution_manager.cpp:197` | serialize | read → `tracing()` |
| `src/exec/control/execution_manager.cpp:198` | read `sink.path` | read → `tracing()` |
| `tests/app/app_settings_test.cpp:118,130` | read | read → `tracing()` |
| `tests/app/app_settings_test.cpp:241,481` | **assign** the member | write → `set_tracing()` |
| `tests/app/app_settings_test.cpp:486,488` | render | read → `tracing()` |
| `tests/app/app_settings_test.cpp:574` | positional aggregate init | update construction |
| `tests/app/telemetry_core_test.cpp:817` | **write** `options` | write → `set_tracing()` |
| `tests/app/telemetry_layout_test.cpp:223` | pass as `const&` | read → `tracing()` |
| `tests/app/telemetry_layout_test.cpp:228` | **write** `sink.path` | write → `set_tracing()` |
| `examples/app/ex_app_cli_settings.cpp:270,477` | read `diagnostics` | read → `tracing()` |
| `examples/integration/…` (4 files, 8 sites) | read `diagnostics` | read → `tracing()` |
| `examples/suite/ex_suite_app.cpp:397,417` | read `diagnostics` | read → `tracing()` |
| `README.md:998,1003` | sample code | update the sample |

`AppSettingsPaths::tracing` (the path, not the aggregate member) is unchanged. `Settings` is
copied by value in `settings_bootstrap`; the shared pointer makes that a pointer copy, not a
deep copy.

`app/telemetry_core.hpp` now includes `tracing/tracing_settings.hpp` directly, because it reads
`tracing().options` where the type must be complete; it previously received the header through
`app_settings.hpp`.

## Measurements after the change

`python3 cmake/check_header_closure.py`, `python3 cmake/check_build_budget.py` and the shared
graph walk, 2026-12-13:

| Fact | Before | After |
|---|---:|---:|
| `header_closure_over_50` | 22 | **13** |
| Wide-count progression | — | 22 → 16 (group A) → 14 (CAN) → **13** (settings) |
| `json_reach_share` | 10.9 % (62 / 570) | **10.4 % (59 / 570)** |
| `json_direct_carriers` | 17 | 17 |
| `public_headers` | 570 | 570 |
| `header_ratio` | 1.508 | 1.508 |

The share fell because three headers stopped reaching the parser when their includes were
removed; the ceiling is lowered with it, per the shrink-only rule.

Every edited public header is below 50 now: `command_line` 10, `telemetry_layout` 6,
`metrics_settings` 35, `file_logger` 50, `can_receiver` 48, `can_transmitter` 40,
`app_settings` 47.

### The 13 remaining wide headers (measured)

| Header | Closure | Why it stops here |
|---|---:|---|
| `app/policies/iceoryx2_policy.hpp` | 140 | holds the logger, meter and sink objects by value |
| `app/policies/policies.hpp` | 129 | composes every concrete policy |
| `app/telemetry_core.hpp` | 125 | owns every subsystem, including the tracing provider |
| `app/policies/console_policy.hpp` | 116 | holds the console logger and meter |
| `app/policies/file_policy.hpp` | 116 | holds the file logger and meter |
| `synchro/sync_generator.hpp` | 102 | generator + consumer object graph |
| `synchro/sync_runner.hpp` | 98 | owns a generator and consumer |
| `synchro/sync_consumer.hpp` | 91 | holds a consumer by value |
| `app/policies/null_policy.hpp` | 88 | composes the null sinks |
| `hw/can/com/can_client.hpp` | 70 | owns publishers and drivers |
| `logging/iceoryx2_logger.hpp` | 64 | header-only template composed with the logging core (D3) |
| `hw/can/com/virtual_can_driver.hpp` | 60 | owns the producer by value |
| `app/application_events.hpp` | 57 | event payload graph |

Going below 13 needs object-graph designs (policy composition, a consumer handle in `synchro`, a
redesigned logging core), not include removal.

## Verification run

- `openspec validate narrow-wide-headers --strict` — valid.
- `scripts/run-quality-gates.sh` — green (complexity, naming, result-value, safety traceability,
  ratchet, flake policy, traceability, vocabulary, build budget, layering, detail privacy, link
  graph, JSON-free, header closure, COM dependencies, header prints, public surface, module
  namespace, viewer duplication).
- `cmake/check_header_closure.py` — within budget.
- `cmake/check_build_budget.py` — 13 over 50; 570 public headers; 10.4 % reach; passes, and
  fails with 14 when the `file_logger` include is restored (checked in the same session).
- `scripts/build.sh build-verify build-release-com build-asan-com` — green.
- `scripts/validate.sh --tier coverage` and `--tier coverage-com` — green; the per-module
  coverage floors hold in both trees.
- `nexigen_logging_tests` in `build-release-com` (allocation trap and producer latency gate),
  the chrono TSC gates, the metrics/tracing latency suites and `nexigen_app_tests` — pass.
- `tests/packaging/smoke_test.sh build-release-com` and `build-verify` (COM and non-COM) —
  pass; the installed public header count is unchanged.

## Consequences

- The wide set falls 22 → 13 and the budget carries 13 as ceiling and target, so the gate now
  enforces "no regression" for the metric.
- `settings.tracing` is a source change (`tracing()` / `set_tracing()`); no release exists, so no
  compatibility shim is added and the change record plus this ADR list the sites.
- `Settings` stays an aggregate and stays cheaply copyable; its tracing storage is one shared
  immutable value, and default construction allocates nothing (the defaults are a static).
- The CAN adapters keep their signatures and pointer members; only the include and the
  two-argument `EventProducer` spelling changed.
- The logger cut is deferred with its measured reason, so the next programme does not repeat the
  graph-simulation assumption.
- No wire identity, JSON output, namespace, rank or runtime behaviour changed.

## Non-Goals

- A non-template logging core (runtime capacities or a pimpl transport) to take
  `iceoryx2_logger` below 50: a redesign, recorded for a follow-up.
- The five policies, `telemetry_core`, the three `synchro` headers, `can_client`,
  `virtual_can_driver` and `application_events`: object-graph programmes.
- Any change to the JSON program or the installed public surface (570 headers, unchanged).
