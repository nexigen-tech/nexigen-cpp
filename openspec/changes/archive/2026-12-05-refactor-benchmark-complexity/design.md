# Design

## Context

The storage-format benchmark is a measurement harness: changing its scaffolding
must not change what it measures. The three writer paths (`run_mcap`,
`run_custom`, `run_nxvid`) had each copied the same invariant sequence — result
header, CPU/heap/wall bracket, throughput/CPU/RSS finalisation, artifact
cleanup — and `scan_mcap` carried a long opcode ladder. The benchmark sits
outside the complexity gate, so these copies were free to grow.

## Decisions

### `run_common.hpp` holds the invariant sequence

`init_result`, `Measurement`/`measure`, `throughput_mb_s`, `finalize_result`,
`open_sink` and `remove_artifact` are written once in
`nexigen::bench::detail`. Each runner keeps only its writer-specific phases.
The header is internal to the benchmark tree and never installed.

`measure()` samples thread CPU, process CPU, heap and wall time at one point.
The bracket still ends *after* `close()`/`finish()` so that
`allocation_free` and the file size describe the finished write, exactly as
before.

### Preserve verification semantics, not just the code shape

- `nxvid_verified` keeps the original `verify ? (aligned && count && crc) : true`.
- `scan_chunk_record` keeps the original `consumed < 0 || consumed > length`
  guard and skips the remainder with the same length.
- `scan_records` parameterises the one real difference between verify and
  recovery: a truncated payload flags `payload_crc_ok` in the verify path,
  while recovery only stops scanning.

### The gate covers benchmarks

`benchmarks` joins the default scan directories, the CMake target, the CTest
gate and the CI step name. Without that, the decomposition could regress the
moment the change is archived.

## Non-goals

- No output, CLI, TSV or file-format change.
- No reuse of monitor-tool UI code: the benchmark shares only decomposition
  discipline (CCN budget 12, hard gate 15), not components.
