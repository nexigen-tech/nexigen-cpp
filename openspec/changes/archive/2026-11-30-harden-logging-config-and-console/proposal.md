# Proposal

## Why

The sink configurations parse JSON with three different dialects:
`ConsoleLoggerConfig` and `FileLoggerConfig` reject the document when a known
field is malformed, `Iceoryx2LoggerConfig` silently keeps the default, and
`SpamProtectionConfig::from_json` is tolerant everywhere — even for Console and
File, although `logging/logger-options` already requires that a malformed
document leaves the target unchanged. The same JSON therefore behaves differently
depending on the logger type, and each field carries its own `parse_*` copy.

The console sink has the opposite problem: a failed `::write` (closed
stdout/stderr, EPIPE) is ignored, `on_event` always reports OK and `flush()`
always returns OK, so log loss is invisible. Worse, writing to a closed pipe
raises SIGPIPE, so a standalone `ConsoleLogger` (outside `App`/`SigpipeGuard`)
can terminate the process even though the code documents "consumer-side loss
only".

## What Changes

- One strict document-level dialect for `from_json` of the three sink configs and
  the nested `ThrottleConfig`, `RotationConfig` and `SpamProtectionConfig`: any
  malformed **known** field (type, range, unknown enum name) leaves the target
  unchanged; unknown keys are ignored; a non-object document is ignored; no
  exception escapes.
- Nested objects gain bool parsers (`parse_*_json`) so the parent can reject the
  whole document; the ADL `from_json` stays a thin strict wrapper.
- Shared helpers in `include/nexigen/logging/detail/config_json.hpp` for
  throttle, rotation, spam, level, worker, poll interval and application id,
  plus the matching writers; the local `parse_throttle`, `parse_worker_thread`
  and `try_read_*` copies are deleted.
- `SpamProtectionConfig::from_json` becomes strict, aligning the implementation
  with the already-written `logger-options` scenario.
- The settings-override layer (`logging/logging-settings`) stays best-effort per
  field with diagnostics; the new capability records that document strictness
  and override tolerance are different levels.
- `ConsoleSink` records failed writes: `flush()` returns `SystemError` when a
  write failed since the previous flush and clears the flag, so the failure
  surfaces through `ConsoleLogger::flush()`/`quiesce()`.
- The console worker thread blocks SIGPIPE on itself and consumes a pending
  signal after EPIPE, so a closed stdout/stderr cannot kill the process.
- Tests: one malformed-document table across all three configs (including ice),
  spam strictness, unknown keys and round-trip; a closed-stdout case proving the
  producer stays unblocked, `flush()` reports `SystemError`, a second flush is
  OK, and the process survives.

## Capabilities

### New Capabilities

- `logging/config-json`: the single strict JSON dialect shared by the logger
  sink configurations and their nested policy objects, while the settings
  override layer remains best-effort.

### Modified Capabilities

- `logging/console-logger`: `flush()` reports accumulated write failures, and a
  closed console stream no longer terminates the process.

## Impact

- **Code:** new `include/nexigen/logging/detail/config_json.hpp`;
  `src/logging/{console,file,iceoryx2}_logger_config.cpp`,
  `src/logging/spam_protection_config.cpp`, `throttle_config.hpp`,
  `rotation_config.hpp`, `detail/console_sink.hpp`, and the logging tests.
- **Performance:** no hot-path change. The console worker gains one flag check
  per write (set only on failure) and one `pthread_sigmask` call in `start()`.
  The Release latency gates (accepted <= 20 ns, metered <= 20 ns) must stay
  green.
- **Memory:** one bool in `ConsoleSink`; no new allocation.
- **APIs:** signatures are unchanged; `ConsoleLogger::flush()` can now return
  `SystemError` where it always returned OK (a behavioral correction, not a
  breaking API change).
- **Dependencies:** none.
- **Docs:** Doxygen on the touched headers, `docs/articles/logging.md` (console
  failure visibility), and `docs/architecture.md` wording if needed.
