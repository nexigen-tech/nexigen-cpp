# Design

## Context

See proposal.md. `FileLoggerConfig::apply_to` (src/logging/file_logger_config.cpp)
copies `options.worker_thread` verbatim, so legacy affinity inputs
(`core_mask` / `flush_cpu_affinity` / `NEXIGEN_LOG_CPU_AFFINITY`) that were
parsed into `options.worker_thread.cpus` reach the file writer's spec. Console
and iceoryx2 already use `detail::apply_canonical_worker_thread`, which copies
only the canonical `worker_thread` and clears CPUs when none were explicitly
pinned.

## Goals / Non-Goals

**Goals:**

- Make the library `FileLogger` ignore legacy affinity, matching console/iceoryx2.
- Keep the execution_manager's legacy-affinity resolution intact.

**Non-Goals:**

- No removal of the legacy parsing (`core_mask`, `flush_cpu_affinity`,
  `NEXIGEN_LOG_CPU_AFFINITY`) — those remain consumed by the execution_manager.
- No change to `ThreadSpec`, the settings loader, or the canonical rule itself.

## Decisions

### D1 — Route `FileLoggerConfig::apply_to` through the canonical helper

Replace `out.worker_thread = options.worker_thread;` with
`detail::apply_canonical_worker_thread(settings, out.worker_thread);`. Because
`apply_to` already resets `out = FileLoggerConfig{}`, the canonical helper's
"inherit only when `worker_thread_set`, clear CPUs when `!worker_cpus_set`" now
applies to the file writer exactly as it does to console/iceoryx2. The include
for the helper already exists (`logger_cold_path.hpp`).

Alternatives considered:

- Deleting the legacy parsing entirely — rejected: `exec/logging` spec requires
  "Legacy affinity remains readable", and the execution_manager consumes it via
  `resolve_logger_thread`.
- A dedicated file-logger rule — rejected: it would duplicate the canonical
  helper instead of unifying.

### D2 — Execution_manager is unaffected

`make_execution_manager_logger_config` calls `apply_to`, then overrides
`out.worker_thread = logger_thread` (execution_manager_logging.cpp:157), where
`logger_thread` is produced by `resolve_logger_thread` from
`settings.options.worker_thread`. So the execution_manager's legacy fallback
(`flush_cpu_affinity`, `NEXIGEN_LOG_CPU_AFFINITY`) is independent of `apply_to`
and keeps working.

### D3 — Spec delta documents the contract

Add `logging/file-logger` requirement "Legacy affinity does not implicitly pin
the file writer", mirroring the console-logger spec's equivalent statement, with
two scenarios (legacy ignored; canonical still pins).

## Risks / Trade-offs

- **Observable change for direct `FileLogger::initialize(settings)` users** →
  anyone pinning the file writer via the legacy inputs loses pinning. This is the
  intended change and is spec-compliant; no library test or example uses the
  legacy inputs (verified).
- **Spec/exec wording** → the exec layer's legacy behavior is unchanged, so no
  `exec/logging` delta is required.

## Migration Plan

None — cold-path mapping change plus a spec delta. Rollback is a revert.
