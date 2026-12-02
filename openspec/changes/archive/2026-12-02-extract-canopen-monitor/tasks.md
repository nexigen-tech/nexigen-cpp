# Tasks

## 1. Vocabulary and stateless decoders in the core

- [x] 1.1 Add `include/nexigen/canopen/nmt_command.hpp` with the `NmtCommand` enum and its `EnumTraits` table, `to_string`/`from_string`, `std::formatter`, and non-throwing JSON; verify with a vocabulary round-trip test in `tests/canopen/`.
- [x] 1.2 Add `nmt_command_event.hpp`, `heartbeat_event.hpp`, and `emcy_event.hpp` structs with `to_string`, a free `to_string`, and non-throwing JSON round-trip; verify fields and hostile-JSON behaviour in `tests/canopen/`.
- [x] 1.3 Add `emcy_code.hpp` and `sdo_abort_code.hpp` naming functions for the CiA 301 EMCY and SDO abort vocabularies; verify known and unknown codes return the canonical name and the documented fallback.
- [x] 1.4 Add `heartbeat_timeout.hpp` deriving the timeout from the `0x1017` default (`default_ms * 3`) with a 3 s fallback; verify the default, custom, and missing-object cases.
- [x] 1.5 Implement `decode_nmt_command`, `decode_heartbeat`, and `decode_emcy` as stateless frame-to-event functions and verify NMT command, heartbeat, boot-up, EMCY, and `0x080`-is-SYNC cases in the core test target.
- [x] 1.6 Rewire the viewer `nmt_decoder`/`emcy_decoder`/`sdo_decoder` presentation onto the core functions, delete `canopen_types.hpp`, `eds_parser.hpp`, `eds_dictionary.hpp`, and the viewer `CobIdRouter` subclass, and update includes; verify `nexigen_canview_tests` stays green and no `#include "canopen_types.hpp"`-style aliases remain (`grep`).
- [x] 1.7 Move the decoder cases from `tools/nexigen-canview/tests/canopen_decode_test.cpp` and `canopen_test.cpp` into the core test target, keep presentation/compatibility cases in the viewer, register any new test file in `tests/CMakeLists.txt`, and verify both `nexigen_canopen_tests` and `nexigen_canview_tests` pass.
- [x] 1.8 Add Doxygen (`/// @brief`, `@param`, `@return`) to every new or touched public header under `include/nexigen/canopen/` and verify the build has no missing-doc or `-Werror` failure.

## 2. PDO configuration tracker

- [x] 2.1 Add `include/nexigen/canopen/pdo_config.hpp` with `PdoConfig` (epoch, validity, TPDO/RPDO mappings, COB-IDs) plus `to_string` and non-throwing JSON round-trip; verify mappings, COB-IDs, and epoch survive JSON.
- [x] 2.2 Add `pdo_config_tracker.hpp`: initialise from an EDS (predefined COB-IDs plus overrides), interpret mapping writes (`0x1600-0x17FF`, `0x1A00-0x1BFF`), communication writes (`0x1400-0x15FF`, `0x1800-0x19FF`), bit-31 disable, and return `PdoConfigWrite`; verify every branch, including rejected writes and epoch advancement.
- [x] 2.3 Reimplement the viewer `CoNodeRuntime` as a 16-snapshot epoch ring over the core tracker, preserving `current`, `snapshot(epoch, stale)`, `retained_epochs`, and `dictionary_hash`; verify the history/eviction half of `test_remap_epochs` still passes.
- [x] 2.4 Move the protocol half of `test_remap_epochs` (mapping write, COB-ID write, disable, rejected write, defaults) into the core test target and keep the history/eviction half in the viewer; verify both targets.
- [x] 2.5 Add the `GLOSSARY.md`/`GLOSSARY_RUS.md` entries for the PDO configuration tracker and the configuration epoch, and add Doxygen to the new headers; verify the glossary entries exist and the build is clean.

## 3. Passive monitor

- [x] 3.1 Add `include/nexigen/canopen/monitor_frame_result.hpp` with the structured frame result and `to_string`; verify the cold-path rendering test.
- [x] 3.2 Add `monitor.hpp`/`monitor.cpp`: `rebuild(std::span<const CobIdBinding>)` builds routes and per-slot trackers, `feed(frame, now_ns)` resolves the route, feeds SDO, applies completed writes, and returns the result with the epoch, and `expire`/`config` behave as specified; verify sequential remap, interleaved nodes, unrouted frame, binding rebuild, and expired assembly.
- [x] 3.3 Replace `SdoAssembler::completed_` with a fixed 16-entry FIFO and overflow counter, keeping `take_completed`/`active_assemblies`/`expire`/`reset` unchanged; verify assembler tests and that no allocation occurs on `feed`.
- [x] 3.4 Add an allocation-trap test around `Monitor::feed` and a compile-time guard that `Monitor` is heap-owned (no stack construction); verify both in the core test target.
- [x] 3.5 Replace the viewer `CanOpenDecoder` dispatch with a presenter over the monitor without changing the live path yet; verify `nexigen_canview_tests` is unchanged-green.
- [x] 3.6 Add the `GLOSSARY.md`/`GLOSSARY_RUS.md` entry for the passive monitor, update the `docs/architecture.md` Mermaid diagram with the core/viewer split, and add Doxygen to the new headers; verify the diagram renders and the build is clean.

## 4. Ingest wiring and behaviour fix

- [x] 4.1 Add `CoSummaryRing` (65 536 × 16 B, `seq`-ordered, evict-oldest, binary search) and raise `fixed_reserve_bytes` by 1 MiB; verify the budget tests still give `384 MiB -> 2 097 152` and `256 MiB -> 1 048 576`, and add a journal unit test.
- [x] 4.2 Wire `ingest_frame`: call `Monitor::feed`, apply NMT/heartbeat events to `CanOpenRegistry`, append the configuration ring on `config_changed`, append the journal on a completed write, and stamp `co_map_epoch` with `result.epoch`; verify that a live remap decodes later TPDOs with the new mapping while earlier records keep their epoch, and that NMT state advances without selection.
- [x] 4.3 Replace the shared lazy decoder with the stateless selection presenter (frame, current route, epoch configuration, journal, dictionary); verify segmented SDO presentation is order-correct and `nexigen_canview_tests` presentation cases pass.
- [x] 4.4 Route export and session replay through a fresh `Monitor` fed in record order, and keep stored `co_decoded` authoritative for imported sessions; verify `session_test`, `canopen_decode_test`, and export tests.
- [x] 4.5 Call `monitor.expire(now)` on each model/UI tick and verify an incomplete transfer is dropped without a completed write.
- [x] 4.6 Add viewer-owned observability for the ingest path (frames monitored, configuration changes, completed writes) following OBS-HOT-MET/OBS-HOT-ERR, and benchmark `Monitor::feed` against the previous lazy path; verify the benchmark gate and the allocation-trap test.

## 5. Full verification

- [x] 5.1 Build and run 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) using `scripts/build.sh <build-dir>` and `ctest`; verify every suite passes.
- [x] 5.2 Run `openspec validate extract-canopen-monitor --strict` and verify the change validates without errors or warnings.
- [x] 5.3 Confirm the viewer spec `hw/can/canopen-viewer` needs no delta (only `canopen/core` does) and that the archived result will keep the documented history capacities.

## Workflow follow-up

- Archive the change after implementation and review are complete.
- Verify the archived `canopen/core` spec contains the five added requirements and their scenarios.
