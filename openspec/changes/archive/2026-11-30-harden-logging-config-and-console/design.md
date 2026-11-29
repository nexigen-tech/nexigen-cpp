# Design

## Context

See `proposal.md` — Why. `ConsoleSink::write_all` ignores a failed `::write`
(`include/nexigen/logging/detail/console_sink.hpp:100-106`), `flush()` always
returns OK, `Iceoryx2LoggerConfig` parses tolerantly
(`src/logging/iceoryx2_logger_config.cpp:29-80`), and
`SpamProtectionConfig::from_json` is best-effort
(`src/logging/spam_protection_config.cpp:39-43`), while Console and File reject
malformed documents. The settings layer keeps its own per-field sanitizers.

## Goals / Non-Goals

**Goals:**

- One document-level dialect for logger configs; spam matches its own scenario.
- Console write failures become observable without blocking producers.
- A closed console stream cannot terminate a standalone process.
- Delete the per-TU parsing copies.

**Non-Goals:**

- Making the settings-override layer strict (it stays best-effort with
  diagnostics).
- Changing the hot path, the record layout, or any public signature.
- Batching file or console writes (separate performance change).

## Decisions

### D1: Strict document-level semantics for `from_json`

`void from_json(const json&, T&)` has no error channel, so the only honest
failure signal is "target unchanged". Every parser builds into a local copy and
assigns only when all known fields validate; a rejected field rejects the whole
document. Unknown keys and non-objects are ignored (nlohmann convention).

*Alternative rejected:* best-effort everywhere — a typo in `max_file_size`
silently yields defaults, and `logger-options` already specifies the strict
outcome for spam.

### D2: Nested objects expose bool parsers

`parse_throttle_json`, `parse_rotation_json` and `parse_spam_json` return `bool`
and parse into a local value; the parent calls them through
`core::detail::read_optional_object` and propagates failure. ADL `from_json`
wrappers call the parser and assign only on success. `AppId` and the worker
spec follow the same shape (`core::parse_thread_spec_json` already returns
`bool`).

### D3: One helper header

`include/nexigen/logging/detail/config_json.hpp` owns the compound-field readers
and writers, replacing the per-TU `parse_throttle`, `parse_worker_thread` and
`try_read_*` copies. It depends on logging config types, so it stays in the
logging module rather than `core`.

### D4: Spam becomes strict

`SpamProtectionConfig::from_json` delegates to `parse_spam_json`. This closes the
gap with the existing `logger-options` scenario; the settings sanitizers keep
their own per-field tolerance, so a user-facing settings file still degrades
field by field with diagnostics.

### D5: Console failures are a worker-owned flag

`ConsoleSink` gains `pending_write_error_` (plain bool, touched only by the
worker). `on_event` sets it when `write_all` fails and still returns OK so the
producer side is unaffected; `flush()` returns `SystemError` when the flag is
set and clears it. The worker's existing `publish_sync` already publishes the
sink status to the waiting caller, so `ConsoleLogger::flush()` surfaces it with
no new atomics.

*Alternative rejected:* a cross-thread atomic counter — the flush barrier already
carries the status, and the sink is single-threaded.

### D6: SIGPIPE is blocked on the worker thread

`ConsoleSink::start()` blocks `SIGPIPE` with `pthread_sigmask` for the worker
thread; after an `EPIPE` the worker consumes a pending `SIGPIPE` with a
zero-timeout `sigtimedwait` in a bounded loop. The caller's mask and the
process-wide disposition stay untouched.

*Alternative rejected:* process-wide `SIG_IGN` in the sink — a logging component
must not change global signal semantics for the application.

### D7: Tests pin the shared dialect and the console failure path

One table-driven `expect_rejected<Config>` runs the same malformed documents
through the Console, File and Iceoryx2 configs (including the spam sub-object),
plus unknown-key and valid round-trip cases. The console suite adds a
closed-stdout case: the producer stays unblocked, `flush()` returns
`SystemError`, a second flush is OK, and the process survives.

## Risks / Trade-offs

- **Console flush semantics** -> a previously always-OK `flush()` can now report
  `SystemError`; existing tests write to redirected pipes and never fail, and the
  new scenario pins the transition.
- **Strict spam parsing** -> documents that used to keep defaults silently are
  now rejected; this matches the spec and the other configs.
- **SIGPIPE masking** -> a pending signal could leak if not consumed; the error
  path drains it, and the mask is thread-local.
- **Helper header growth** -> one internal header, no public surface.

## Migration Plan

1. Add the helper header and nested parsers; make spam strict.
2. Rewrite the three config translation units; run the logging tests.
3. Add the console flag, flush reporting and SIGPIPE handling; run the suite.
4. Full matrix and latency gates; rollback is a revert (no persisted data).

## Open Questions

None. File/console write batching and a throughput gate remain separate.
