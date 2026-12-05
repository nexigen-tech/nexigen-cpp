# Tasks

## 1. Shared run scaffolding

- [x] 1.1 Add `benchmarks/recorder/run_common.hpp` with `init_result`, the `Measurement` bracket, `throughput_mb_s`, `finalize_result`, `open_sink` and `remove_artifact`.
- [x] 1.2 Move the `steady_ns`/`heap_in_use` helpers and the sink-name logic into the header so `main.cpp` keeps only the run phases.

## 2. Decompose the three runner paths

- [x] 2.1 Extract `mcap_config_for(options)` and rebuild `run_mcap` as header → config → sink → writer → loop → finalise → verify → cleanup.
- [x] 2.2 Rebuild `run_custom` on the same scaffolding (two sinks, custom writer) with `CustomSinks`/`open_custom_sinks`.
- [x] 2.3 Rebuild `run_nxvid` on the same scaffolding; extract `all_aligned` and `nxvid_verified`.
- [x] 2.4 Verify the three runners and the scan path are `CCN <= 12` and every benchmark function is within the `CCN <= 15` gate.

## 3. Decompose the MCAP scan loop

- [x] 3.1 Add `action_for(opcode)` returning a `ScanAction` (stop / count message / count channel / scan chunk / skip).
- [x] 3.2 Extract `scan_chunk_record` and its `ChunkHeader`/`read_chunk_header`/`read_chunk_records` helpers; keep the early-stop semantics identical.

## 4. Decompose the custom-writer verification

- [x] 4.1 Extract `scan_records` and `header_ok`; verify and recovery paths share the loop with their original short-payload difference preserved.

## 5. Bring benchmarks into the gate contract

- [x] 5.1 Add `benchmarks` to `DEFAULT_DIRS` in `cmake/check_complexity.py`.
- [x] 5.2 Add the `benchmarks` path to `cmake/RunComplexityCheck.cmake`, the `complexity-check` comment in `cmake/Complexity.cmake` and the CTest gate in `tests/CMakeLists.txt`.
- [x] 5.3 Update the CI step label in `.github/workflows/ci.yml`.

## 6. Verification

- [x] 6.1 Build the benchmark tree with `-j 64` and run `nexigen_storage_bench_tests`.
- [x] 6.2 Run `python3 cmake/check_complexity.py` with `benchmarks` in scope; expect zero violations.
