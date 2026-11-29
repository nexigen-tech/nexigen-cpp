# Design

## Context

See `proposal.md` — Why. The producer pipeline already has the right order:
level filter → optional window throttle → argument packing → anti-spam checks →
ring push. `SpamProtection` already lives on the producer with per-shard state,
but `LoggerOptions::spam_protection` is not published to it; only the file
settings mapping reuses its quota as a separate `ThrottleConfig`. The accepted
path currently costs ≤20 ns and the logging latency gate enforces that ceiling;
enabling repeat suppression adds one FNV hash per accepted record (~70 ns), so
the default must stay off. `Infrastructure` creates the logger before the
metric provider, which is why the logger never receives a meter today; the
provider diagnostics binding is created at provider construction.

## Goals / Non-Goals

**Goals:**

- One anti-spam policy (`SpamProtectionConfig`) is honored by console, file,
  and iceoryx2 loggers, with `Fatal` always passing the token bucket.
- Default logging latency stays within the existing 20 ns accepted-path gate;
  repeat suppression is opt-in and documented.
- Suppressed repeat and rate-limited totals are visible through the provider.
- The standard `App` exposes the six logging counters without adding hot-path
  atomics or changing the producer shard layout.
- Counter registration failure is reported at startup instead of silently
  producing an uninstrumented logger.

**Non-Goals:**

- Fixing Prometheus exposition of the legacy dot-separated metric names; the
  new counters use underscore names, but renaming existing names is separate.
- Adding a reusable episode gate, log daemon, or post-processing suppression.
- Instrumenting control-plane daemons with `nexigen::logging`.
- Passing a meter to the tracer provider or adding trace self-metrics.
- Changing the `dropped()` snapshot, the producer ring layout, or the default
  token-bucket quota.

## Decisions

### D1: Repeat suppression is opt-in (`false` by default)

`SpamProtectionConfig` keeps its structure but defaults
`enable_repeat_suppression` to `false`. The hash is a serial dependent-multiply
chain; paying it on every accepted record would break the 20 ns budget and
charge all users for a feature only storms need. Deployments opt in through
logging settings. The spec's `LogLevel::Critical` spelling is corrected to the
real `LogLevel::Fatal` bypass value.

*Alternative rejected:* keep `true` and raise the latency gate. That regresses
every logger for a condition most runs never hit.

### D2: One anti-spam policy reaches every sink; the throttle stays independent

Add `SpamProtectionConfig spam_protection` to `ConsoleLoggerConfig`,
`FileLoggerConfig`, and `Iceoryx2LoggerConfig`. Each `initialize` calls
`producer_.set_spam_protection_config(cfg.spam_protection)` before starting the
worker; the producer's atomic publication path already exists. The
`logging-settings` file mapping copies the merged policy and **no longer**
synthesizes `FileLoggerConfig::throttle` from
`max_messages_per_sec_per_shard`; the file throttle remains a direct-config
policy with its own window and `dropped.rate_limited` counter. The application
name stays in the app layer.

*Alternative rejected:* enable both the synthesized throttle and anti-spam.
Two overlapping rate limiters with different windows would double-count and
make `bypass_min_level` ineffective for the throttle path.

### D3: Suppression counters live on the meter, not in the shard layout

The producer registers six `MultiThreaded` counters through the supplied meter:
`accepted`, `dropped.rate_limited`, `dropped.buffer_full`,
`dropped.slot_exhausted`, `suppressed_repeat_total`, `suppressed_rate_total`.
The existing four become `MultiThreaded` because every producer thread records
them; a single-threaded counter is a latent data race. `check_repeat` returning
`false` advances `suppressed_repeat_total`; `check_rate_limit` returning
`false` advances `suppressed_rate_total`. `dropped()` and the
`SpamShardState` layout stay unchanged. `bind_meter` returns `core::Status`; a direct `initialize(config, meter)`
returns the provider error without starting a worker, and the app's late
`bind_meter` fails initialization and rolls back. With `NullMeter` no counter code exists.

Memory layout: no new per-shard state; the metrics provider's
`MultiThreaded` counter storage (32 exclusive 64-byte shards plus the
fallback cell) is already fixed by `nexigen::metrics`. The producer shard
rings and `SpamShardState` (`alignas(64)`, 64 bytes) are untouched.

### D4: `App` late-binds an immutable counter table after the metric provider starts

The documented initialization order stays unchanged: time base, logger, metric
provider, tracing. After `build_metrics` succeeds and before tracing starts,
`Infrastructure` obtains the `logging`/`1` meter and calls
`logger_->bind_meter(meter)`. A binding failure is logged through the now-ready
logger, fails initialization, and rolls back in the existing reverse order.

`Producer` owns one immutable `Counters` table (six instrument pointers) and one
`alignas(64) std::atomic<const Counters*> counters_{nullptr}`. `bind_meter`
constructs all six `MultiThreaded` counters on the cold path, then publishes
the table with `counters_.store(&table, std::memory_order_release)`; a failure
leaves the pointer null and returns the provider error. The accepted path does
one `counters_.load(std::memory_order_acquire)` and dereferences the read-only
table when non-null; a `NullMeter` instantiation takes an `if constexpr` branch
and performs no load at all. Records emitted before the publish (time-base
startup diagnostics) are accepted but uncounted. The pointer and the table are
`alignas(64)` so the read-only line does not share a cache line with the shard
rings.

*Alternative rejected:* reorder initialization so metrics precede the logger.
That contradicts the fixed-order contract and forces a bootstrap/logger
diagnostics relay. *Alternative rejected:* keep six independent atomic counter
pointers; one acquire load of a single table is cheaper and simpler.

### D5: Logger meter identity and capacity

The logger uses meter name `logging`, version `1`. Six counters consume six
provider counter slots and one meter slot; the default provider (16 meters, 64
counters) still fits. A failure to create the meter or a counter fails the
binding with the provider error. The app does not retry or continue with a
partially instrumented logger.

### D6: Configuration changes are additive and serialized

New `spam_protection` fields participate in each config's `to_string`,
`std::formatter`, and non-throwing JSON. Existing settings JSON keys remain
valid. `FileLoggerConfig` keeps `throttle`; no JSON key is removed.

### D7: Measurement gates

The default accepted path adds the token-bucket check (one atomic load, one
window compare, and a counter compare; expected ≈1 ns) and keeps repeat
suppression off, so the Release logging latency gate stays at 20 ns. A separate
opt-in test enables repeat suppression and records its cost without using it as
the default gate. A storm test asserts bounded ring occupancy and exact counter
totals; TSan covers multi-producer counter increments and dynamic reconfiguration.

### D8: The policy contract includes the meter-binding hook

`InfrastructurePolicy` requires the selected logger type to expose
`bind_meter(metrics::Meter*) -> core::Status`. `Infrastructure` calls that hook
with the borrowed meter; the file, console, and iceoryx2 logger types implement
it, and `NullLogger` accepts it as a no-op. This removes the previous `requires` fallback
that silently skipped self-metrics for a custom logger: a policy whose logger
cannot bind a meter no longer satisfies the contract and is rejected at compile
time. Test capture/sequencing loggers implement the no-op hook explicitly.

*Alternative rejected:* keep the runtime `requires` check and emit a warning;
that leaves a documented contract unenforced and makes the loss invisible in
the type system.

### D9: `ConcurrencyPolicy` lives in `nexigen::core`

The enum, its `EnumTraits` table, `to_string`/`from_string`, JSON adapters, and
the generic formatter move to `include/nexigen/core/concurrency_policy.hpp`.
`include/nexigen/metrics/concurrency_policy.hpp` becomes a compatibility header
that includes the core header and re-exports the same type and helpers with
`using` declarations, so every `metrics::ConcurrencyPolicy` spelling and test
keeps working. Logging includes only the core header and no longer reaches into
metrics headers. No numeric value, name, JSON shape, or formatter output changes.

*Alternative rejected:* duplicate a logging-local concurrency enum; that would
fork two incompatible template policies at the meter factory boundary.

## Risks / Trade-offs

- **Late binding adds one acquire load to the accepted path** → the load is a
  cache-line-aligned read of an immutable pointer and only exists when the
  logger is instantiated with a real meter; the Release latency gate proves the
  20 ns budget still holds.
- **Startup records before binding are uncounted** → accepted by design; the
  time-base attach diagnostics happen before the metric provider exists.
- **Counter capacity failure now fails the app** → document the +6 counter
  budget; the error names the failing counter. Deployments with tight capacity
  must raise `max_counters`.
- **Settings users lose the synthesized throttle** → the anti-spam token bucket
  provides the same per-second bound with a working `Fatal` bypass; direct
  `FileLoggerConfig` users keep throttle unchanged.
- **Opt-in suppression still costs ~70 ns when enabled** → documented in the
  setting and tested separately; it is never the default.
- **Legacy dot metric names remain Prometheus-unsafe** → new names are
  underscore-only; renaming legacy names is a separate change with dashboards.

## Migration Plan

1. Land the config fields, producer counters, and settings mapping; run the
   logging suites under Debug/Release/TSan/ASan.
2. Land late binding in `Infrastructure` and the logger `bind_meter` methods;
   run app/example suites and the shutdown/rollback cases.
3. Update docs and the observability embedding guide.
4. Rollback: revert the change; settings JSON remains valid and the prior
   logger still builds (the new config field is additive). No persisted data
   migration.

## Open Questions

None. Renaming the legacy dot-separated metric names and sanitizing the
Prometheus renderer are explicitly deferred to a separate change.

## Verification Notes (2026-11-29)

- **Builds/CTest:** Debug 59/59, Release 59/59 (latency gates on), TSan 59/59,
  ASan 59/59; COM-enabled trees: Debug 127/127, TSan 146/146, ASan 146/146.
- **Latency (Release, median):** default accepted enqueue ≤10 ns (gate 20);
  metered + anti-spam accepted path ≤10 ns (gate 20, best-of-3);
  opt-in repeat suppression ≈ 110 ns/accepted (not gated).
- **Storm:** suppression off → 10,000 accepted, 0 suppressed, 0 dropped;
  suppression on → 1 accepted, 9,999 repeat-suppressed, ring holds 1;
  bounded ring (capacity 8) → 8 accepted, 9,992 ring-full drops, ring stays 8.
  Token bucket: 2 accepted + 1 suppressed `Info`, `Fatal` always accepted.
  The transition summary (`[SUPPRESSED] Last message repeated 10 times`) is
  asserted before the replacement record.
- **App wiring:** harvested batch contains the six `logging`/`1` counters;
  `max_counters = 0` fails startup with `BufferFull` and rolls back the
  logger/provider; records before late bind stay uncounted.
- **Follow-up alignment:** an App-level pre-bind test proves that a logger
  record emitted during `emplace_logger` is not counted; `InfrastructurePolicy`
  now requires `bind_meter`, and test loggers implement the no-op hook;
  `ConcurrencyPolicy` moved to core with a metrics alias, and the full matrix
  was re-run after each change.
- **Quality:** `format-check` clean; clang-tidy clean on changed sources and
  the new suppression suite; `openspec validate --strict` valid.
