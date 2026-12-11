# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The existing core tests
(`ctest -R core`) are the behavior oracle for the umbrella header and must stay
unchanged and green throughout.

## 1. Baseline and go/no-go

- [x] 1.1 Re-run the closure analysis over `include/` and record in `design.md` the number of headers whose only JSON path is through `result.hpp`, `enum_traits.hpp`, `serialization_mandate.hpp` (expected 42) and their per-module split; verify the recorded list is reproducible from a committed script `cmake/json_free_candidates.py --list`.
- [x] 1.2 Record the baseline compile numbers in `design.md`: `-fsyntax-only` wall time and peak memory of `result.hpp`, `spsc_ring_buffer.hpp`, `thread_management.hpp`, `chrono/timestamp.hpp` standalone, and of `src/logging/dropped_stats.cpp` and `src/chrono/kalman2.cpp` with their PCH; verify the numbers carry the date, compiler version and flags.
- [x] 1.3 Decide go/no-go for group 4 using the rule in `design.md` D5 (at least 30 migratable headers and a measurable change in the hot-path units) and record the decision; verify the decision is written before group 4 starts.

## 2. Break the cycle and add the light headers

- [x] 2.1 Delete `#include <nexigen/core/result.hpp>` from `core/serialization_mandate.hpp` and add explicit includes wherever the full build shows a unit relied on it; verify `serialization_mandate.hpp` compiles standalone under `-Wall -Wextra` and all trees build.
- [x] 2.2 Add `core/enum_engine.hpp` (engine only, no JSON) and make `core/enum_traits.hpp` include it and keep the JSON glue; verify a unit including only `enum_engine.hpp` compiles with no `nlohmann` on the include path and the existing enum tests still pass.
- [x] 2.3 Add `core/error_code.hpp` (`ErrorCode`, `EnumTraits<ErrorCode>`, `to_string`, `from_string`, `Result`, `Status`) and make `core/result.hpp` the umbrella over it with the JSON pair and mandate include unchanged in behavior; verify the `core/result` tests pass unchanged and `Result<int>` is `std::expected<int, ErrorCode>` by `std::is_same_v`.
- [x] 2.4 Add `tests/core/json_free_vocabulary_test.cpp` covering the scenarios of `core/json-free-vocabulary` (round trip of every `ErrorCode` through `to_string`/`from_string`, alias identity, umbrella JSON and formatter output equal to pre-change goldens captured before 2.3) and register it as a CTest entry; verify `ctest -R json_free` passes in all trees.
- [x] 2.5 Verify there is no file-level include cycle by running the SCC scan from `cmake/json_free_candidates.py --cycles` and require zero cycles; verify the scan reports none.

## 3. The gate

- [x] 3.1 Implement `cmake/check_json_free.py` (closure over `#include <nexigen/...>`, include chain output, stale-entry detection) and `cmake/json-free-headers.txt` seeded with `core/error_code.hpp`, `core/enum_engine.hpp`, `core/spsc_ring_buffer.hpp`, `core/shard_pool.hpp`, `core/thread_management.hpp`, `core/affinity.hpp`; verify it passes on the tree.
- [x] 3.2 Add `tests/quality/json_free_gate_test.py` with one case per scenario (reaches JSON, clean, stale entry, runner integration) and register it in CTest; verify the self-test passes and a deliberately added `#include <nlohmann/json.hpp>` to a listed header makes the gate fail with the chain.
- [x] 3.3 Wire the gate into `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml` (next to the layering step) and a CTest entry `nexigen_json_free_gate`; verify the runner prints the gate line and CI configuration parses.
- [x] 3.4 Document the gate in `docs/agents/quality-gates.md` (table row, list semantics, how to add a header) and add rule 5.4 to `docs/agents/architecture-rules.md` ("hot-path and vocabulary headers include `error_code.hpp`/`enum_engine.hpp`, not the umbrella; on the list = JSON-free [now]"); verify both pages name the script and the list file.

## 4. Migrate the headers (only if group 1 decided "go")

- [x] 4.1 Migrate `core` headers (spsc ring buffer, shard pool, thread management, affinity, sink concepts, `null_meter`, `sink_binding`, `sink_io`, `sink_pack`, integrity) to the light includes and add them to the list; verify all trees build, `ctest -R "core|logging|metrics|tracing"` passes and the gate is green.
- [x] 4.2 Migrate `chrono` headers (`timestamp`, `stamp_source`, `tai_deadline`, `time_base_clock`, `utc_offset`, concepts, `detail/affinity`) and add them to the list; verify chrono suites and the TSC latency gate pass in `build-release-com`.
- [x] 4.3 Migrate `com`, `exec`, `phm`, `hw`, `canopen` headers from the script output and add them to the list; verify the COM and non-COM trees build and `ctest -R "com|exec|phm|can"` passes.
- [x] 4.4 Migrate `logging`, `metrics`, `tracing`, `diagnostics` headers from the script output and add them to the list; verify all trees build and the producer allocation-trap and latency tests pass unchanged.
- [x] 4.5 Add the packaging-consumer unit that includes only `error_code.hpp` with the nlohmann include directory removed from its flags; verify `tests/packaging/smoke_test.sh` passes.

## 5. Re-measure, record, close

- [x] 5.1 Re-run the group 1 measurements and record before/after in `design.md` and `docs/adr/0016-json-free-vocabulary.md` (decision, the PCH bound, the deferred out-of-line option D6, the rename follow-up); verify the ADR names the gate so the traceability check accepts it.
- [x] 5.2 Update `GLOSSARY.md` and `GLOSSARY_RUS.md` (JSON-free vocabulary, umbrella header, light header) and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 5.3 Check `check_build_budget.py` (fan-in ≤ 150, header ratio) with the two new headers and update `quality/build-budget.tsv` only if the gate requires it; verify the gate passes.
- [x] 5.4 Run `openspec validate slim-result-header --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green and the coverage floors in `quality/ratchet.tsv` hold.

## Workflow follow-up

- Archive the change after review (`openspec archive slim-result-header`); archiving syncs `core/json-free-vocabulary` into `openspec/specs/`.
- Revisit the `enum_traits.hpp` / `enum_json.hpp` rename and the out-of-line enum JSON option only with new measurements.
