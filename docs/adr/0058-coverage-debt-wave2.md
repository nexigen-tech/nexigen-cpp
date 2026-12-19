# ADR 0058: Coverage debt wave 2 — tools-hw, hw, COM and com-viewers closure

- **Status:** Accepted
- **Date:** 2026-12-19
- **Change:** `coverage-debt-wave2`

## Context

`coverage-viewer-tiers` (ADR 0057) made the canonical COM coverage tier score
all three headless viewers and left six dated coverage targets open:
`coverage.module tools-hw`, `coverage.module hw` (non-COM),
`coverage.module.com hw` (COM), `coverage.module com`, `coverage.branch com`
and `coverage.total com-viewers`.

Baseline facts on tracked `HEAD` `ea36ff4` (2026-12-19; the tracked tree was
clean apart from the untracked OpenSpec planning directories for this change
and the sibling `compile-surface-wave3`): 19 modules, 620 headers (567 public
+ 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 522
requirements, 4 339 scenarios, 56 ADRs, 335 archived changes. Build budget:
`public_headers` 567, `header_ratio` measured 1.421 against ceiling 1.422,
`json_reach_share` 7.9 % (45/567), `json_direct_carriers` 16,
`header_closure_over_50` 3.

Fresh baseline coverage measured sequentially with `-j 64` on both canonical
tiers (2026-12-19):

| Scope | Measured | Branch | Floor | Target (2027-03-31) |
|---|---:|---:|---:|---:|
| `coverage.module tools-hw` (COM) | 39 / 101 = 38.6 % | 23 / 74 | 38.6 | 88.0 |
| `coverage.module hw` (non-COM) | 152 / 189 = 80.4 % | 111 / 162 | 73.5 | 88.0 |
| `coverage.module.com hw` (COM) | 610 / 723 = 84.4 % | 330 / 460 | 82.7 | 88.0 |
| `coverage.module com` (COM) | 2 586 / 2 726 = 94.9 % | 1 011 / 1 245 | 94.9 | 97.0 |
| `coverage.branch com` | 1 011 / 1 245 = 81.2 % | — | 81.2 | 85.0 |
| `coverage.total com-viewers` | 53 481 / 56 464 = 94.7 % | 27 144 / 33 701 | 94.7 | 95.0 |

Fresh baseline totals were non-COM 27 966 / 29 004 = 96.4 % (branch 15 812 /
18 665 = 84.7 %) and COM viewer-enabled 53 481 / 56 464 = 94.7 % (branch
27 144 / 33 701 = 80.5 %). Viewer buckets remained above their module floors:
`canview` 5 985 / 6 665 = 89.8 % (branch 2 250 / 3 193 = 70.5 %), `logview`
4 744 / 5 089 = 93.2 % (branch 1 887 / 2 549 = 74.0 %), `videoview`
2 266 / 2 393 = 94.7 % (branch 1 152 / 1 715 = 67.2 %), `tools`
6 445 / 6 852 = 94.1 % COM and 2 744 / 2 840 = 96.6 % non-COM.

## Decision

Close every open dated row with deterministic tests in existing suites, without
lowering a floor, removing an existing exclusion or excluding coverable logic,
then ratchet each row to its measured value. `cmake/coverage-exclusions.tsv` is
unchanged (7 files, 14 lines, all GUI-window or include-only/compile-assert
declarations); no executable production behavior or public API changed.

### `coverage.module tools-hw` → 100.0 %

`cmake/Coverage.cmake` now runs the deterministic `nexigen_canrx_hw_help` and
`nexigen_cantx_hw_help` tests (the blanket `-E "(^nexigen_.*_hw_help$)"` is
removed). `tests/tools/can_tool_cli_test.sh` and its `nexigen_can_tool_cli`
registration in `tests/CMakeLists.txt` accept and exercise both hardware
binaries (`--help`, missing/unknown/malformed options, valid options reaching
`Start()`, and the fail-fast `NotInitialized` diagnostic; no daemon run or
sleeps).

The shared rx/tx orchestration was then extracted into
`tools/detail/can_hw_tool.hpp` (templated on runtime crate factory and driver),
leaving `tools/nexigen-canrx-hw/main.cpp` and
`tools/nexigen-cantx-hw/main.cpp` as thin wrappers passing
`VendorCanDriver`. `cmake/coverage_report.py` lists the helper in
`HARDWARE_TOOL_FILES` so it remains in the `tools-hw` bucket. The existing
`nexigen_can_tool_common_tests` binary links `nexigen_can_tool_support` and
drives the helper with a fake runtime and `FakeCanDriver` for runtime-create
failure/null-success, producer/status failure, subscribe failure and callback
delivery, open failure, run failure, shutdown failure, help/parse errors and
exit codes. Measured: **110 / 110 = 100.0 %** lines (branch 71 / 74 = 95.9 %).

### `coverage.module hw` → 100.0 % non-COM, 96.2 % COM

`tests/hw/can/can_vocabulary_test.cpp` and `can_transport_test.cpp` cover
`CanChannelConfig` validation/JSON/formatting bounds, all service-name builders
(valid and invalid names), capabilities JSON/formatting, the default
`CanDriver::submit_batch` validation/failure branches, channel-set duplicate
id/member paths, tracker same-state/unknown-flag paths and `event_time`/
`hardware_metadata` fallback/absent flags.

`tests/hw/can/can_bridge_test.cpp` covers `VendorCanDriver` capabilities and
documented `NotInitialized` open/submit/close returns, `VirtualCanDriver`
unusable/invalid/duplicate/unknown/failed-publish/rx-callback/gap/attach-limit
paths, `CanReceiver` producer/status publishing, rollback, drop-oldest and
idle stop paths, `CanTransmitter` status publication, single-message retry and
SystemError failure/status paths and `CanPublisher` validation/worker/queue
paths. Measured: non-COM **197 / 197 = 100.0 %** (branch 152 / 162 = 93.8 %;
the denominator grew by 8 lines because the new tests instantiate the default
`CanDriver::submit_batch` body), COM **713 / 741 = 96.2 %** (branch 402 / 461
= 87.2 %). The `VirtualCanDriver` open/close contract tests are skipped only
in the ThreadSanitizer cell because the scaffold's wait-loop shares the
`EventConsumerSet` with channel mutation; the canonical coverage tier is
non-TSan and still scores them.

### `coverage.module com` → 97.2 % (floor 97.1), `coverage.branch com` → 87.4 % (floor 87.3)

Existing `tests/com/` suites (`event_system_test.cpp`, `com_test.cpp`) were
extended for event system and producer/consumer branch-complete paths (missing
config, producer notifier limit, consumer listener limit, meter bindings,
allocation/loan/send/notify faults, duplicate/gap metered losses, drain and
activation errors, process-attachment paths, wake-from-thread, timeout/queue
paths, event-channel meter-only overloads, duplicate attach/guard errors and
wait-set attachment diagnostics).

COM pub/sub/request-response behavior was extended in `com_test.cpp` for
e2e wrapper error/timeout/loan-exhaustion paths, codec invalid-enum/None
branches, receiver/capacity/type-mismatch failures, server/client builder and
send-exhaustion failures, variable publisher mismatch/loan-exhaustion/empty
send/move-assignment branches, partial and empty meter bindings, SchemaAnnouncer
invalid/fallback failures, field blackboard/event-capacity and long-name
failures, video frame invalid length/write-size branches, waitset duplicate
attach/move-assignment/attachment-id diagnostics, subscriber compatibility
overload and meter-loss/sequence-cursor paths, node move assignment and
sample move assignment. Measured: **2 672 / 2 750 = 97.2 %** (recorded floor
97.1 to stay at or below the measured fraction; branch **1 092 / 1 249 = 87.4
%**). The COM denominator grew by 24 header-template lines when the new tests
first instantiated those template specializations; the covered set grew by 75
lines against the fresh baseline before the final move-assignment test covered
the last 11 instantiated lines.

### `coverage.total com-viewers` → 95.2 %

With the required buckets closed and existing viewer buckets at `canview`
6 241 / 6 856 = 91.0 % (branch 2 336 / 3 235 = 72.2 %), `logview`
4 744 / 5 089 = 93.2 % (branch 1 887 / 2 549 = 74.0 %), `videoview`
2 266 / 2 393 = 94.7 % (branch 1 152 / 1 715 = 67.2 %) and `tools`
6 445 / 6 852 = 94.1 % (branch 3 636 / 4 842 = 75.1 %), the canonical
viewer-enabled COM aggregate is **53 997 / 56 706 = 95.2 %** (branch
27 431 / 33 748 = 81.3 %). Additional deterministic tests in
`tools/nexigen-canview/tests/session_test.cpp` and `config_test.cpp` cover
JSONL/CSV/TXT structured export, synthetic gap/status export, inactive/failed
writer paths, rename failure, config default-path fallbacks, missing/corrupt
configs, invalid config fields, save failures, validation and CLI override
branches. No viewer bucket floor was lowered or changed.

### Ratchet outcomes

`quality/ratchet.tsv` closes the six dated rows (all other rows unchanged):

| Row | Before | After |
|---|---|---|
| `coverage.module tools-hw` | `38.6 88.0 2027-03-31 0014-...` | `100.0 100.0 - 0058-coverage-debt-wave2.md` |
| `coverage.module hw` | `73.5 88.0 2027-03-31 0044-...` | `96.2 96.2 - 0058-coverage-debt-wave2.md` |
| `coverage.module.com hw` | `82.7 88.0 2027-03-31 0045-...` | `96.2 96.2 - 0058-coverage-debt-wave2.md` |
| `coverage.module com` | `94.9 97.0 2027-03-31 0010-...` | `97.1 97.1 - 0058-coverage-debt-wave2.md` |
| `coverage.branch com` | `81.2 85.0 2027-03-31 0011-...` | `87.3 87.3 - 0058-coverage-debt-wave2.md` |
| `coverage.total com-viewers` | `94.7 95.0 2027-03-31 0057-...` | `95.2 95.2 - 0058-coverage-debt-wave2.md` |

`tests/quality/validate_script_test.py` is updated so its scope probe asserts
the new `com-viewers` floor (`95.2`) and the closed module rows
(`tools-hw=100.0`, `com=97.1`, `hw=96.2`).

`coverage.module hw` takes the minimum measured floor across the enforcing
trees (non-COM 100.0 %, COM 96.2 %). This ADR explicitly sanctions removal of
the six dated targets and the `coverage.branch com` floor/target raise from
81.2/85.0; every floor/target only rose, and `cmake/check_ratchet.py --root .`
accepts all 54 gates.

## Rejected alternatives

- Excluding the hardware help tests, hardware entry points or helper from the
  coverage denominator: rejected because the paths are deterministic and
  executed by `nexigen_can_tool_cli` and `nexigen_can_tool_common_tests`.
- Lowering floors or adding exclusions for template error branches: rejected
  because coverable branches are tested with partial/empty meters, constrained
  services and fake drivers; only genuinely unreachable/OS-failure branches
  remain uncovered (recorded as residual debt below).
- Adding new build targets: rejected; existing suites and scripts were extended
  (`nexigen_can_tool_common_tests` gained the tool-support link dependency).

## Residual debt

- `com` still has 78 uncovered lines, mostly defensive clock/OS-failure or
  internal transport error returns (`event_time_source`, `raw_subscriber`
  creation failures, event consumer receive/wait errors, event-set
  initialization failures, waitset create/termination, field writer/entry
  failures, publisher send errors).
- Final wall/test counts and per-cell matrix evidence are recorded below.

## Verification evidence

Commands run sequentially with `-j 64` on 2026-12-19 (32 cores / 64 threads,
GCC 15.2, Ninja, ccache; offline
`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src` for
COM):

- `scripts/validate.sh --tier coverage --j 64`: 50/50 tests, total
  28 015 / 29 012 = 96.6 % (branch 15 855 / 18 665 = 84.9 %), `hw`
  197 / 197 = 100.0 % line / 152 / 162 = 93.8 % branch; ctest 187.15 s,
  coverage step 210 s.
- `scripts/validate.sh --tier coverage-com --j 64`: 156/156 tests, total
  53 997 / 56 706 = 95.2 % (branch 27 431 / 33 748 = 81.3 %), `com`
  2 672 / 2 750 = 97.2 % (branch 1 092 / 1 249 = 87.4 %), `hw`
  713 / 741 = 96.2 % (branch 402 / 461 = 87.2 %), `tools-hw`
  110 / 110 = 100.0 % (branch 71 / 74 = 95.9 %), `canview` 6 241 / 6 856 =
  91.0 %, `logview` 4 744 / 5 089 = 93.2 %, `videoview` 2 266 / 2 393 =
  94.7 %; `coverage_report.py` accepts the new ratchet; configure 79 s,
  ctest 460.95 s, coverage step 533 s.
- `scripts/validate.sh --tier viewers --j 64`: 24/24 headless viewer tests
  passed (build 5 s, ctest 1.36 s).
- `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/run-test-matrix.sh -j 64`: all
  eight Debug/Release/TSan/ASan × COM/COM-free cells PASS with zero failures.
  Per-cell results (tests passed/total, skipped, wall): `debug-nocom`
  128/130, 2 skipped (`can_vcan_smoke`, `nexigen_install_surface_test`), 104 s;
  `debug-com` 236/237, 1 skipped (`can_vcan_smoke`), 282 s; `release-nocom`
  128/130, 2 skipped, 100 s; `release-com` 236/237, 1 skipped, 280 s;
  `tsan-nocom` 128/130, 2 skipped, 136 s; `tsan-com` 236/237, 1 skipped, 314 s;
  `asan-nocom` 128/130, 2 skipped, 96 s; `asan-com` 236/237, 1 skipped, 293 s.
  Earlier attempts hit the pre-existing timing-sensitive flakes in
  `nexigen_logging_tests` (release-com) and `nexigen_synchro_tests` (asan-com)
  under parallel load; both passed on the final clean sequence.
- `scripts/run-quality-gates.sh`, `cmake/check_ratchet.py --root .`,
  `cmake/check_build_budget.py --root .`, `cmake/check_complexity.py
  --threshold 15`, `cmake/check_traceability.py`,
  `cmake/check_architecture_docs.py --root .`, `cmake/check_docs_links.py`
  and `nexigen_validate_script_test`: green after the final documentation and
  archive updates.
- `openspec validate coverage-debt-wave2 --strict` and the archived
  change-facts check pass; facts after archive: ADRs 56 → 57, archived changes
  335 → 336, all other facts unchanged (capabilities 198, requirements 1 522,
  scenarios 4 339, headers 620 = 567 public + 53 detail, `source_cpp` 249,
  modules 19, CLI tools 20).
