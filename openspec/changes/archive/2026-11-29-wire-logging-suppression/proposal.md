# Proposal

## Why

`LoggerOptions::spam_protection` is currently a dead configuration surface for
its two semantic fields: `enable_repeat_suppression` and `bypass_min_level` are
never published to the producer, so a log storm from repeated messages is not
collapsed, and `Fatal` records can still be dropped by the file throttle. The
same settings JSON also silently fails to protect the console and iceoryx2
sinks. The standard `App` never passes a meter to the logger, so accepted,
dropped, and suppressed records are invisible in production metrics. The result
is exactly the failure the observability contract exists to prevent: repeated
errors flood the ring and hide the first event that mattered, while operators
cannot see how much was suppressed.

## What Changes

- **Wire the anti-spam policy into every async sink.** Add
  `SpamProtectionConfig` to `ConsoleLoggerConfig`, `FileLoggerConfig`, and
  `Iceoryx2LoggerConfig`; apply it to the producer at initialization on all
  three paths.
- **Make repeat suppression opt-in.** Change the documented default of
  `SpamProtectionConfig::enable_repeat_suppression` to `false`. Enabling it adds
  an FNV hash to every accepted record on the hot path (~70 ns); the default
  logging budget is 20 ns. Deployments opt in through settings.
- **Honor the bypass level.** `bypass_min_level` defaults to `LogLevel::Fatal`
  (the existing spec text names the non-existent `LogLevel::Critical`) and
  records at or above it always pass the token bucket.
- **Stop synthesizing the file throttle from the anti-spam quota.** The merged
  settings path applies `spam_protection` to all sinks; `FileLoggerConfig`
  keeps its independent `throttle` policy for direct users. Settings users get
  one policy (anti-spam) instead of two overlapping rate limiters.
- **Make suppression visible.** Add `suppressed_repeat_total` and
  `suppressed_rate_total` counters to the logging producer, alongside the
  existing `accepted` and `dropped.*` counters. All logging self-counters use
  `ConcurrencyPolicy::MultiThreaded` (a logger has many producer threads), and
  a counter-creation failure fails the logger's initialize/bind call when
  a meter is supplied instead of silently running blind.
- **Wire logging self-metrics into `App`.** Keep the documented initialization
  order (logger before providers), and after the metric provider is built,
  obtain the `logging`/`1` meter and bind it to the running logger. The binding
  publishes one immutable counter table with a release store; the producer
  reads it with one acquire load on the accepted path, so no per-counter
  atomics are added and early startup records are simply uncounted.
- **Extend the policy contract with meter binding.** `InfrastructurePolicy`
  SHALL require the logger type to expose `bind_meter(metrics::Meter*)`;
  `Infrastructure` calls that hook, and the built-in logger types implement it
  (the null logger accepts it as a no-op).
- **Move `ConcurrencyPolicy` to `nexigen::core`.** Logging needs the policy
  without including a metrics header; metrics keeps the public spelling through
  a `using` alias, so existing callers are unchanged.
- **Cover the change with storm tests.** Verify bounded record emission,
  exact metric counts, `Fatal` pass-through, opt-in/off latency, multi-thread
  counter safety, the app-level self-metric snapshot, and pre-bind records
  staying uncounted under Debug, Release, TSan, and ASan.

**BREAKING**: the default value of
`SpamProtectionConfig::enable_repeat_suppression` changes from `true` to
`false`, and settings no longer populate `FileLoggerConfig::throttle` from the
anti-spam quota.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/logger-options`: `SpamProtectionConfig` default policy (opt-in
  repeat suppression, `Fatal` bypass level) and serialization coverage.
- `logging/spam-protection`: repeat suppression accumulates a suppressible
  total; the token bucket names `Fatal` correctly and records its throttled
  total on the meter.
- `logging/multi-producer`: logging self-counters add suppression totals, use
  `MultiThreaded`, and fail the initialize/bind call when a supplied meter
  cannot create them.
- `logging/logging-settings`: merged anti-spam policy reaches every sink
  configuration; the file throttle is not synthesized from it.
- `logging/console-logger`: `ConsoleLoggerConfig` carries the anti-spam policy.
- `logging/file-logger`: `FileLoggerConfig` carries the anti-spam policy
  independently of its throttle.
- `logging/iceoryx2-logger`: `Iceoryx2LoggerConfig` carries the anti-spam
  policy.
- `app/application`: the app binds the `logging`/`1` meter to the running
  logger after the metric provider starts and exposes the logger self-metrics.
- `app/policies`: the policy logger contract gains the `bind_meter` hook.
- `metrics/policy-enums`: `ConcurrencyPolicy` moves to `nexigen::core` and is
  re-exported by `nexigen::metrics`.

## Impact

- **Code:** `include/nexigen/logging/` (options, configs, producer, loggers),
  `src/logging/` (settings mapping, config serialization),
  `include/nexigen/core/concurrency_policy.hpp`,
  `include/nexigen/app/infrastructure.hpp`, and their tests/examples.
- **Performance:** the default accepted path gains the token-bucket check
  (one atomic read plus a compare, ~1 ns) and one acquire load of the immutable
  counter table (only when a meter is bound); repeat suppression stays off, so
  the 20 ns logging latency gate remains. Opting into repeat suppression adds
  ~70 ns per accepted record, documented in the setting and never the default.
  No new allocation on any logging path.
- **Memory:** six counters per logger on the provider's preallocated registry
  (`accepted`, three `dropped.*`, `suppressed_repeat_total`,
  `suppressed_rate_total`), one meter slot (`logging`/`1`), and one
  cache-line-aligned pointer/counter table in the producer. No ring or shard
  layout change.
- **APIs:** async loggers gain `bind_meter(metrics::Meter*) -> core::Status`;
  logger configuration structs gain an additive `spam_protection` field.
  `InfrastructurePolicy` gains the logger `bind_meter` requirement; the
  `emplace_logger` hook signatures are unchanged. `ConcurrencyPolicy` is
  re-exported from `nexigen::core` with a metrics alias.
- **Initialization:** the documented order (logger before providers) is
  preserved. After the metric provider starts, `Infrastructure` obtains the
  `logging`/`1` meter and binds it; a binding failure fails initialization and
  rolls back in the existing order.
- **Docs:** logging settings/README anti-spam guidance and the observability
  embedding guide are updated to state the opt-in default and the metric names.
