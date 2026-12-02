# Proposal

## Why

The library `FileLogger` is the only async logger that still honors the legacy
file-logger affinity inputs. `ConsoleLogger` and `Iceoryx2Logger` map their
worker thread through `apply_canonical_worker_thread`, which reads only the
canonical `worker_thread` spec and clears any affinity that arrived from the
legacy `core_mask` / `flush_cpu_affinity` / `NEXIGEN_LOG_CPU_AFFINITY` inputs.
`FileLoggerConfig::apply_to` instead copies `options.worker_thread` verbatim, so
the file writer is implicitly pinned by inputs the file-logger spec already
describes as superseded ("a `ThreadSpec` ... instead of a uint64 core mask").

## What Changes

- `FileLoggerConfig::apply_to` maps the worker thread through the shared
  `apply_canonical_worker_thread` helper instead of copying `options.worker_thread`
  directly, making the file writer ignore legacy affinity exactly like the console
  and iceoryx2 writers.
- Add a `logging/file-logger` requirement stating that legacy file-logger affinity
  inputs SHALL NOT implicitly pin the file writer (mirroring the existing
  console-logger contract).
- The execution_manager layer is unaffected: it resolves affinity through its own
  `resolve_logger_thread` (which falls back to the merged worker CPU set) and
  overrides `FileLoggerConfig::worker_thread` after `apply_to`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `logging/file-logger`: new requirement — legacy affinity does not implicitly pin
  the file writer.

## Impact

- **Code:** `src/logging/file_logger_config.cpp` (one line).
- **Performance/latency/memory:** none (cold-path settings mapping).
- **APIs:** none.
- **Behavior:** the library `FileLogger` no longer honors `core_mask`,
  `flush_cpu_affinity`, or `NEXIGEN_LOG_CPU_AFFINITY`; the execution_manager keeps
  honoring them via its own resolution.
