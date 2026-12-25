# Design

## Context

`nexigen-observe` needs its own JSON-lines file log with size-based rotation and pruning of the oldest files, configured in an isolated log directory, plus configurable thread attributes for its logger writer. `logging::FileLogger` already provides the wait-free producer pipeline, async writer, JSON-lines rendering and size-based segment naming (`app.jsonl` -> `app.1.jsonl`), but has no retention and only a `background_cpus` affinity field. `logging::ConsoleLogger` has the same affinity-only config even though its spec already requires an optional `ThreadSpec`. `Iceoryx2LoggerConfig` already added `worker_thread` with a shared `effective_worker_thread` helper in `logger_cold_path.hpp`, giving a proven pattern.

This change is deliberately a prerequisite to `nexigen-observe`: the observer consumes the new fields directly and does not modify `logging` itself.

## Decisions

### D1. Retention fields live in `FileLoggerConfig` and `FileSink::Settings`

Add two flat cold-path fields to `FileLoggerConfig` (no new public type or header):

- `std::uint32_t max_files{0};` — maximum number of retained files matching this logger's file-name pattern across its output tree, **including** the active file; `0` disables the count cap.
- `std::uint64_t max_total_bytes{0};` — maximum sum of byte sizes of those matching files **including** the active file; `0` disables the byte cap.

Both default to `0`, so existing callers and `logging::Settings` mappings are unchanged and legacy behavior is preserved. Values are validated only by type/range during JSON parsing (`uint32_t`/`uint64_t`); the behavior has no artificial lower bound beyond `1` for a restrictive cap. The fields participate in `FileLoggerConfig::to_string()` and `to_json`/`from_json`; `from_json` rejects the whole document on wrong type/range and leaves the target unchanged, using the existing `core::detail::read_optional_unsigned` pattern. `apply_to(settings, out)` does not touch either field (no settings key is added).

`FileSink::Settings` copies both values into fixed inline storage, so the worker owns them after `initialize()` and producers never read them.

### D2. Pruning runs only on the `FileLogger` writer thread

`FileSink` gets a private, allocation-free `prune_retention()` called:

1. in `start()` after the active descriptor has been opened and promoted (so stale files from previous runs are pruned before steady state);
2. after a successful size-based segment switch (`rotate_segment()`), once the new active descriptor is live and the old descriptor has been `fsync`/closed;
3. after a successful scheduled period switch in `on_event()`, once the new active descriptor is live and the old period descriptor has been closed.

No pruning runs on producers, and no extra background thread/role is introduced. Retention is serialized with rotation on the same writer thread, eliminating cross-thread races with overlapping files/renames.

### D3. Candidate selection and oldest-first deletion

Candidate files are only the files this logger can create:

- Active directory depends on `RotationConfig`: `base_dir` directly for `RotationSchedule::None`; for `Hourly`/`Daily`/`Custom`, `base_dir` plus immediate subdirectories whose names match the schedule's period-label grammar (`YYYY-MM-DDTHH`, `YYYY-MM-DD`, `epoch-<signed integer>` as produced by `period_label`). Other directories and symlinks are never traversed.
- Inside a candidate directory, only regular files (or `DT_UNKNOWN` re-checked via `lstat`) whose name equals the configured `file_name` (segment 0) or matches the exact segment form `<stem>.<N><ext>` with the same extension-preserving rule as `open_segment` (decimal `N >= 1`, no leading `+`/space/other suffix) are candidates. Foreign names (including unrelated files with similar prefixes/suffixes), directories, and symlinks are ignored.
- The active file is excluded from deletion by comparing the candidate path/inode with the currently open active descriptor's path/`fstat` identity (held on the writer thread); the active descriptor is never unlinked or renamed by retention.

To satisfy both caps, repeatedly select and unlink the oldest **closed** candidate until the remaining count is at most `max_files` (when non-zero) and the remaining total size is at most `max_total_bytes` (when non-zero), or until only the active file remains. "Oldest" is ordered by the candidate's last-modification time (`st_mtim`, seconds then nanoseconds), then by period key, then by segment index; ties are resolved deterministically. Total size/count include the active file's `fstat` size (updated from the active descriptor) so the caps describe the whole retained set; if the active file alone exceeds a cap it is kept and the next rotation prunes again.

The scan uses fixed caller-owned buffers (path/name ≤512/64/288 bytes) and `opendir`/`readdir`/`lstat`/`unlink`/`closedir` with no explicit heap allocation; CCN stays within the project budget by splitting name matching, scan and unlink steps into small private helpers. A deletion failure stops the current pass, sets `pending_write_error_` so the next `flush()` returns `ErrorCode::SystemError` (matching existing rotation-error reporting) and never fails/terminates the writer or loses records. Successful deletion clears nothing already reported; a later flush clears the latch as usual. When both caps are `0`, `prune_retention()` is a no-op.

### D4. Optional `worker_thread` for `FileLoggerConfig` and `ConsoleLoggerConfig`

Add `nexigen::runtime::ThreadSpec worker_thread{};` to both configs, matching `Iceoryx2LoggerConfig`:

- Empty/default spec (`!has_requests()`): preserve legacy behavior — `detail::background_thread_spec(cfg.background_cpus)`: affinity-only if pool non-empty, inherited attributes if empty.
- Requested spec with name/scheduler/priority/mode but no CPUs and non-empty `background_cpus`: `detail::effective_worker_thread(cfg.worker_thread, cfg.background_cpus)` fills CPU affinity from the pool; explicit CPUs override the pool.
- Invalid spec: `config_error()` returns `"worker_thread"` and `initialize()` fails with `InvalidArgument` before starting the worker.
- `FileLogger::initialize()` passes the effective spec to `start_worker(thread, settings)`; `ConsoleLogger::initialize()` passes it to `start_worker(thread)`. Existing `Required`/`BestEffort` semantics of the worker start path apply: `Required` failure fails initialization and rolls back/no drain loop; `BestEffort` reports its existing startup diagnostic/warning and the writer continues with inherited attributes. Stream routing, backoff, flush and record pipelines are unchanged.
- Both configs include `worker_thread` in `to_string()`, `to_json`/`from_json` (strict, non-throwing) and `std::formatter`; `from_json` parses a malformed worker spec as a whole-document rejection.

No new atomic/concurrent structures are introduced by this change. Retention runs single-threaded on the existing writer; `worker_thread` is consumed only during existing worker initialization. Existing producer shard/atomic layouts in `logging` are untouched.

### D5. Compatibility and scope boundaries

- No new settings/env keys: `logging::load_logging_settings` and `sinks.file` schema remain unchanged. Direct `FileLoggerConfig`/`ConsoleLoggerConfig` users (including `nexigen-observe`) set retention and `worker_thread` programmatically or via their own config.
- No change to `nexigen-logd` (its own archive retention remains intact), `FileLogger` JSON record schema, rotation naming, default size limit (`104857600`), default schedule, spam/throttle behavior, or `Iceoryx2LoggerConfig`.
- No new public header, so the build-budget `public_headers`/`header_ratio` ceilings are not intentionally raised; if measurements shift due to edits to existing headers, record and re-check them per rule 7.8 rather than silently raising a ceiling.

### D6. Expanded verification stabilizations

The canonical matrix exposed unrelated failures outside the retention/placement feature boundary. Keeping them in this change is explicit rather than silent:

- **Spool replay callback lifetime:** add `TelemetrySpool::remove_replay_callbacks(void* context)` (`include/nexigen/com/telemetry_spool.hpp`, `src/com/telemetry_spool.cpp`) that serializes removal with replay delivery, and call it from `Iceoryx2MetricSink::stop()` and `Iceoryx2Sink::stop()` before releasing the publisher/notifier. This removes the TSan callback-vs-stop race observed in `nexigen_metrics_com_tests` and keeps the existing `bound_spool_` ownership contract.
- **Bridge logger readiness:** `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp` waits (bounded by 2 s) for `logger_->writer_started()` before reading `writer_thread_report()`, matching `TelemetrySpool`'s readiness wait and removing the TSan report-publication race in `nexigen_metrics_bridge_runtime_tests`.
- **Deterministic test/script fixes:** `tools/nexigen-metrics-bridge/tests/build_contract_test.sh` avoids `pipefail`/SIGPIPE on target-list greps; `tools/CMakeLists.txt` puts `nexigen_sm_required_spec` under the shared heavy-COM resource lock; `tests/tools/recd_smoke.sh` waits for `session.json` before its SIGKILL crash check; `tests/app/application_phase_test.cpp` widens the phase-event wait to 2 s under parallel test load; `tests/com/telemetry_spool_test.cpp` covers callback removal.
- These additions do not alter wire frames, channels, settings schemas, platform contracts, or the retention/placement behavior specified in D1–D5.

## Risks / Trade-offs

- **Deletion latency on writer rotation** → pruning runs only on the writer thread after rotation opens the new file; producers remain wait-free and never block, matching the existing rotation guarantee ("Producers feel nothing at rotation"). Directory scans are bounded by fixed buffers and only run when a retention cap is non-zero.
- **Accidental deletion of foreign files** → strict basename/extension grammar matching and recognized period-label directories only; active path/inode excluded; symlinks not traversed; tests cover near-miss names and foreign files.
- **Retention errors hidden** → deletion/open/stat errors latch `pending_write_error_` and surface on the next `flush()` without losing records; a failed pass retries on the next rotation/start.
- **Clock/mtime ordering ambiguity** → mtime is used only for choosing oldest retained files, never for record timestamps; period key and segment index provide deterministic tie-breakers.
- **Worker spec failure behavior** → reuses the existing `ThreadSpec`/`effective_worker_thread` contract and `Required`/`BestEffort` behavior already tested for `Iceoryx2LoggerConfig`; empty/default configs remain syscall-free.

## Migration Plan

1. Extend `FileLoggerConfig`/`ConsoleLoggerConfig` and JSON/diagnostics; add `FileSink::Settings` retention fields.
2. Implement `FileSink::prune_retention()` and wire it into `start()`, `rotate_segment()` and period rotation; add matching/scanning helpers and tests.
3. Wire `effective_worker_thread` into `FileLogger::initialize()`/`ConsoleLogger::initialize()` and tests for fallback/Required/BestEffort/serialization.
4. Run logging tests, sanitizer/latency gates, full matrix and static gates; update Doxygen and specs; `graphify update .`.

Rollback: reverting this prerequisite returns both configs to affinity-only behavior and disables retention when fields are absent (all defaults are `0`/empty), leaving existing `FileLogger`/`ConsoleLogger` behavior unchanged. `nexigen-observe` must land after this change.
