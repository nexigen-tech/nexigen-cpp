# Proposal

## Why

The complexity gate (`cmake/check_complexity.py`) scans `include/ src/ tests/ tools/`
and deliberately omits `benchmarks/`, yet the storage-format benchmark carries the
only remaining high-complexity functions in the whole tree:

| Function | File | CCN |
|---|---|---:|
| `nexigen::bench::run_mcap` | `benchmarks/recorder/main.cpp` | 26 |
| `nexigen::bench::scan_mcap` | `benchmarks/recorder/mcap_adapter.cpp` | 26 |
| `nexigen::bench::run_custom` | `benchmarks/recorder/main.cpp` | 17 |
| `nexigen::bench::run_nxvid` | `benchmarks/recorder/main.cpp` | 17 |

Because the benchmark is outside the gate contract, these tails can grow without
any signal. They are also three near-copies of the same run scaffolding (result
header, measurement bracket, throughput/CPU/RSS finalisation), so the complexity
is duplicated rather than inherent.

## What Changes

- Extract the shared run scaffolding into `benchmarks/recorder/run_common.hpp`:
  result-header init, the CPU/heap/wall measurement bracket, throughput and
  result finalisation, sink selection/cleanup.
- Decompose `run_mcap`, `run_custom`, `run_nxvid` onto that scaffolding; each
  returns to a linear phase sequence.
- Decompose `scan_mcap` into an opcode action table plus a `scan_chunk_record`
  helper, preserving the byte-for-byte scan behaviour.
- Share the verify/recovery record loop in `custom_writer.cpp` via `scan_records`,
  keeping the original short-payload difference between the two paths.
- Add `benchmarks/` to the complexity gate's default directories, the
  `complexity-check` CMake target payload, the CTest gate and CI step name, so
  the benchmark tail can never regress outside the contract again.

## Capabilities

None. This is a pure internal refactor of a measurement tool with no behaviour
change; the change opts out of specs (`skip_specs: true`). The complexity
discipline itself is already specified by `quality/code-structure`.

## Impact

- `benchmarks/recorder/main.cpp`, `benchmarks/recorder/mcap_adapter.cpp`,
  new `benchmarks/recorder/run_common.hpp`.
- `cmake/check_complexity.py`, `cmake/RunComplexityCheck.cmake`,
  `cmake/Complexity.cmake`, `tests/CMakeLists.txt`, CI step label.
- No output, CLI, TSV or file-format changes: identical results for identical
  arguments.
