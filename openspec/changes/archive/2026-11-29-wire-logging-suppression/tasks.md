# Tasks

## 1. Anti-spam policy and configuration surface

- [x] 1.1 Change `SpamProtectionConfig` so `enable_repeat_suppression` defaults
  to `false` and `bypass_min_level` defaults to `LogLevel::Fatal`; update the
  header docs and the `logger-options` serialization/formatter tests.
- [x] 1.2 Add `spam_protection` to `ConsoleLoggerConfig`, `FileLoggerConfig`,
  and `Iceoryx2LoggerConfig`; include it in `to_string()`, `std::formatter`
  (adding the specialization where missing), and non-throwing JSON; cover
  defaults, round-trip, malformed input, and formatter parity.
- [x] 1.3 In each logger's `initialize`, call
  `producer_.set_spam_protection_config(cfg.spam_protection)` before the worker
  starts; add per-sink tests proving repeat suppression and the token bucket
  take effect.

## 2. Settings mapping

- [x] 2.1 Update the file and console `apply_to` helpers to copy the merged
  `spam_protection`; stop synthesizing `FileLoggerConfig::throttle` from the
  anti-spam quota; test that the throttle stays disabled on the settings path.
- [x] 2.2 Map the merged `spam_protection` into `Iceoryx2LoggerConfig` inside
  `Iceoryx2Policy::emplace_logger`; cover the mapping with a policy test.
- [x] 2.3 Update logging-settings tests for absent/default policy, explicit
  policy precedence, and the file/console mappings.

## 3. Producer suppression counters

- [x] 3.1 Change `Producer::bind_meter` to return `core::Status`; create
  `accepted`, the three `dropped.*`, `suppressed_repeat_total`, and
  `suppressed_rate_total` as `ConcurrencyPolicy::MultiThreaded`; make logger
  `initialize` return the provider error and start no worker on failure.
- [x] 3.2 Increment `suppressed_repeat_total` when `check_repeat` suppresses a
  record and `suppressed_rate_total` when `check_rate_limit` rejects one; test
  exact counts, no counter advance for the opposite cause, and `NullMeter`
  compile-out.
- [x] 3.3 Add a multi-producer test with a meter: many threads log through one
  logger, totals equal recorded events, and ThreadSanitizer reports no race.

## 4. App startup wiring

- [x] 4.1 Add a `bind_meter(metrics::Meter*) -> core::Status` method to the
  console, file, and iceoryx2 loggers (and a no-op on `NullLogger`) that
  forwards to the producer; keep `initialize(config, meter)` as the direct-use
  shortcut.
- [x] 4.2 Add an immutable `Counters` table and an `alignas(64)
  std::atomic<const Counters*>` to `Producer`; `bind_meter` constructs all six
  `MultiThreaded` counters and publishes the table with a release store, while
  the accepted path does one acquire load (compiled out for `NullMeter`).
- [x] 4.3 In `Infrastructure::initialize`, after `build_metrics` succeeds and
  before tracing starts, obtain the `logging`/`1` meter and bind it to the
  running logger; log the failure through the ready logger and roll back in the
  existing order. Do not change `InfrastructurePolicy` or the documented
  initialization order.
- [x] 4.4 Add app tests for the harvested six counters, records emitted before
  binding staying uncounted, meter/counter capacity failure and rollback, and
  direct logger use without a meter.
- [x] 4.5 Verify logger/provider lifetime: the counter table and its meter
  outlive the logger, and shutdown orders destruction without dangling
  pointers.

## 5. Storm, latency, and allocation coverage

- [x] 5.1 Add a storm test: 10,000 identical messages with suppression off
  enqueue all; with suppression on only the first occupies a slot; token-bucket
  overflow advances `suppressed_rate_total`; `Fatal` still passes.
- [x] 5.2 Add a bounded-output test asserting the ring never exceeds capacity,
  the metric totals match the injected storm, and the summary line reports the
  suppressed run.
- [x] 5.3 In the Release latency gate keep the default accepted path at ≤20 ns
  (repeat suppression off); add a separate opt-in measurement that records the
  suppression cost without gating the default.
- [x] 5.4 Extend the allocation-arena test across accepted, dropped, throttled,
  and suppressed paths to prove zero allocation with a meter bound.

## 6. Documentation

- [x] 6.1 Update README logging settings, `docs/observability-embedding.md`, and
  the logging/metrics guides: opt-in repeat suppression, `Fatal` bypass, the six
  counter names, the `logging`/`1` meter, and app self-metrics.
- [x] 6.2 Update Doxygen comments (`/// @brief`, `@param`, `@return`, `@tparam`)
  in every touched `include/` header.
- [x] 6.3 Update the relevant Mermaid diagram in `docs/architecture.md` to show
  logger self-metrics and late meter binding; verify the diagram renders and
  links resolve.

## 7. Verification

- [x] 7.1 Build Debug and run the full CTest suite; verify 100% pass.
- [x] 7.2 Build Release (`-O3 -march=native -flto`) and run the full CTest suite
  including the latency gates; verify 100% pass.
- [x] 7.3 Build with `-DNEXIGEN_ENABLE_TSAN=ON` and run the full CTest suite;
  verify no ThreadSanitizer reports, especially multi-producer counters,
  reconfiguration, and the relay.
- [x] 7.4 Build with `-DNEXIGEN_ENABLE_ASAN=ON` and run the full CTest suite;
  verify no AddressSanitizer reports.
- [x] 7.5 Run `clang-format`/`format-check`, clang-tidy on the changed sources,
  and `openspec validate --strict`; verify all are clean.
- [x] 7.6 Run the storm benchmark and record the accepted/dropped/suppressed
  totals plus the opt-in suppression cost in the change notes.

## 8. Verification follow-ups

- [x] 8.1 Add an App-level test where the policy logger emits a record during
  `emplace_logger`, before `bind_logging_meter`, and assert the harvested
  `accepted` counter excludes it.
- [x] 8.2 Require `bind_meter(metrics::Meter*) -> core::Status` in
  `InfrastructurePolicy`; update the built-in policies and test loggers, and
  remove the runtime `requires` fallback.
- [x] 8.3 Move `ConcurrencyPolicy` (and its vocabulary/serialization surface)
  to `nexigen::core`; keep `metrics::ConcurrencyPolicy` as a `using` alias and
  include only the core header from logging.
- [x] 8.4 Re-run Debug, Release, TSan, ASan and COM CTest plus format-check,
  clang-tidy and `openspec validate --strict`.
