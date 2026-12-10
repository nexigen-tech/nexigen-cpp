# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees"
means `build-verify` (Debug), `build-release-com`, `build-asan-com`,
`build-tsan-com`, `build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree.

## 1. Layering gate and baseline

- [x] 1.1 Add `cmake/layering.tsv` (`module<TAB>rank<TAB>note`) with the rank table from `design.md` D1; verify every directory under `include/nexigen/` has a row (the gate's unranked-module scenario fails otherwise).
- [x] 1.2 Implement `cmake/check_layering.py` (rank rule, foreign-`detail/` rule with the tools-own-module exemption, shim marker rule, `file:line: from -> to (include)` output) and verify with its own unit test `tests/quality/layering_gate_test.py` covering each scenario of `quality/module-layering` (upward, same-rank, downward, unranked module, foreign detail, daemon-own detail, core-detail count, shim forward, shim internal use, shim extra content).
- [x] 1.3 Generate `cmake/layering-baseline.tsv` from the current tree (19 rank violations, 6 foreign-`detail` includes, per-module `core-detail` counts), deadline `2027-03-31`, one reason per row; verify the gate passes on the unmodified tree and fails when one baseline row is deleted.
- [x] 1.4 Implement stale-row and expired-row detection and verify with test cases for each in the gate's unit test.
- [x] 1.5 Wire the gate into `scripts/run-quality-gates.sh` (add to the gate list), `scripts/validate.sh`, `.github/workflows/ci.yml` (next to the other static gates) and register a CTest entry using the same inputs; verify `scripts/run-quality-gates.sh` prints the layering line, a pre-push dry run fails on a deliberately added upward include, and CTest and the runner agree.
- [x] 1.6 Document the gate in `docs/agents/quality-gates.md` (table row, baseline semantics, how to add a module to the rank table) and verify the page lists the new script path and baseline file.

## 2. Small relocations that clear the foreign-`detail` and `metrics` → `hub` edges

- [x] 2.1 Move `hub/detail/http_parse.hpp` to `core/http_parse.hpp` (namespace `nexigen::core::http_parse`), leave a marked shim in `hub/detail/`, repoint `metrics/detail/metric_http_server.hpp`, `src/hub/*`, the fuzz harness and `tests/fuzz`; verify the HTTP parse fuzz target still compiles standalone, `ctest -R "hub|metrics|fuzz"` passes, and the baseline rows for `metrics` → `hub` are removed.
- [x] 2.2 Add `chrono/time_base_access.hpp` exposing only what `app` and the `chronod`/`traced` daemons use from `time_base_segment`/`time_base_seqlock`; repoint those users; verify chrono and app suites pass and the `app` → `chrono/detail` baseline rows are removed.
- [x] 2.3 Promote `chrono/detail/domain_map.hpp` to `chrono/domain_map.hpp` for `recorder`; verify recorder and chrono suites pass and the `recorder` → `chrono/detail` row is removed.
- [x] 2.4 Read the two `hub` call sites of `exec/detail/sys_helpers.hpp` and move the used helpers to `core/sys_helpers.hpp` or an `exec` public header (record the choice in the ADR); verify hub suites pass and the `hub` → `exec/detail` rows are removed.
- [x] 2.5 Move `tracing/detail/trace_daemon_session.hpp` to `tools/nexigen-traced/trace_daemon_session.hpp`, update `tools/nexigen-traced/main.cpp` and `tests/tracing/trace_daemon_test.cpp` (relative include, as `tests/tools/can_tool_common_test.cpp` does), leave no shim (the header was `detail`); verify `ctest -R "trace_daemon|traced"` passes and the three `tracing` → `exec`/`sm` baseline rows are removed.
- [x] 2.6 Run all trees for group 2 and verify `check_layering.py` reports only `sm`/`phm`/`app` → `exec`/`sm`/`phm` baseline rows remaining.

## 3. Pre-move safety net for payloads

- [x] 3.1 Inspect how `com` derives payload type identity for the moved payloads (`src/com`, `include/nexigen/com/*schema*`, iceoryx2 type-name use) and record the finding in `design.md` Risks; if the name comes from the C++ type, add a golden assertion on the name string.
- [x] 3.2 Add `tests/contracts/payload_golden_test.cpp` recording, **against the pre-move types in `exec`/`phm`/`sm`**, `sizeof`, `alignof`, member offsets, `to_string()`, `std::format`, and `to_json` output for every payload and enum in the move list (design D3); verify it passes on the current tree before any move.
- [x] 3.3 Add `tests/contracts/CMakeLists` wiring and a CTest entry `nexigen_contracts_tests`; verify it runs under `ctest -R contracts` in all trees.

## 4. `contracts` module — batch 1: exec payloads

- [x] 4.1 Create `include/nexigen/contracts/` and a header-only `nexigen_contracts` target (links `nexigen_core`; links `nexigen_com` for `application_state`), add `contracts` to `NEXIGEN_EXPORT_TARGETS` and the install/package config; verify `NEXIGEN_ENABLE_COM` ON and OFF both configure, and the packaging smoke test (`tests/packaging/smoke_test.sh`) passes.
- [x] 4.2 Move `app_state`, `state_result`, `state_ack`, `state_command`, `root_state_query`, `application_state` into `nexigen::contracts`, leave marked shims with `using` aliases in `exec/`, migrate every repository include to the new path (`include/`, `src/`, `tools/`, `tests/`, `examples/`); verify the golden test from 3.2 passes against the new types and `rg 'exec/(app_state|state_ack|state_command|state_result|root_state_query|application_state)\.hpp'` finds only the shims and the compatibility test.
- [x] 4.3 Remove the baseline rows for `sm` → `exec` and `app` → `exec`; verify `check_layering.py` passes and all trees build and pass `ctest`.
- [x] 4.4 Add `tests/contracts/shim_compat_test.cpp` asserting `std::is_same_v` for each `exec::X` alias vs `contracts::X`; verify it passes and the packaging consumer still compiles using an old include path.

## 5. `contracts` module — batch 2: phm recovery payloads

- [x] 5.1 Move `recovery_reason`, `recovery_action`, `recovery_outcome`, `recovery_request`, `recovery_response`, `recovery_ack` into `nexigen::contracts` with shims in `phm/`; migrate all repository includes (`exec/recovery_handler`, `exec/control_host`, `sm/recovery_handler`, `phm/*`, tools, tests); verify the golden test still passes and the `sm` → `phm` baseline row is removed.
- [x] 5.2 Extend `shim_compat_test.cpp` with the `phm::X` aliases; verify it passes.
- [x] 5.3 Run the recovery end-to-end tests (`ctest -R "recovery|phm|em_deferred"`) in all trees and verify the recovery request/response round trip scenario of `contracts/shared-contracts` is covered by an existing or new test (add one if no test exercises both ends).

## 6. `contracts` module — batch 3: sm payloads

- [x] 6.1 Move `group_state_payload`, `recovery_notification`, `trigger_request`, `trigger_response`, `transition_result` into `nexigen::contracts` with shims in `sm/`; migrate all repository includes (`app/application.hpp`, `phm/*`, `tracing`/`tools`, tests); verify the golden test passes and the `phm` → `sm` baseline rows are removed.
- [x] 6.2 Extend `shim_compat_test.cpp` with the `sm::X` aliases and verify the full state-command round trip scenario (`SetState` → acknowledgement) is covered by an existing end-to-end test; add one if absent.
- [x] 6.3 Run all trees including `NEXIGEN_ENABLE_COM=OFF`, `examples/` and the packaging consumer; verify `ctest` is green and `check_layering.py` reports an empty baseline for the rank rule.

## 7. Close the gate and record the decision

- [x] 7.1 Delete remaining rank-rule rows (none should remain) and verify `cmake/layering-baseline.tsv` contains only `core-detail` count rows; verify a deliberate upward include added in a scratch commit fails the pre-commit hook.
- [x] 7.2 Confirm `check_build_budget.py` passes (fan-in ≤ 150) with the new `contracts` headers and add `contracts` entries to `quality/foundational-headers.txt` only if the gate demands it.
- [x] 7.3 Write `docs/adr/0015-module-layering.md` (rank criteria: downward only, no siblings; why a contracts module; shim deprecation window; transport type-identity finding from 3.1; relation to ADR 0010 baseline style) and verify the ADR names the layering gate (the traceability check requires gate mention).
- [x] 7.4 Update `docs/architecture.md`: module count, rank diagram replacing the old graph, rules in the "Правила" list rewritten as the mechanically checked rank rules, `contracts` section; verify every module in `include/nexigen/` appears in the diagram.
- [x] 7.5 Update `GLOSSARY.md` and `GLOSSARY_RUS.md` (contracts module, rank, shim header, layering baseline) and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 7.6 Add the follow-up changes named in `design.md` Non-Goals as entries in `TODO.md` (`split-core-runtime`, `decompose-exec`, `per-module-cmake`, `promote-core-shared-utilities`, shim removal); verify each links back to `docs/adr/0015-module-layering.md`.
- [x] 7.7 Run `openspec validate layering-contracts --strict` and `scripts/run-quality-gates.sh`, then `scripts/validate.sh --tier coverage` and verify coverage floors in `quality/ratchet.tsv` still hold.

## Workflow follow-up

- Archive the change after review (`openspec archive layering-contracts`); archiving syncs `quality/module-layering` and `contracts/shared-contracts` into `openspec/specs/`.
- Open the follow-up changes listed in task 7.6.
- After the deprecation window, open the shim-removal change.
