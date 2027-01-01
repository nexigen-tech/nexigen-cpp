# ADR 0144: Split the phmd supervision translation unit

- **Status:** Accepted
- **Date:** 2027-01-01
- **Deciders:** nexigen-cpp maintainers
- **Change:** `split-phmd-supervision`
- **Related:** ADR 0041, ADR 0049, ADR 0143

## Context

After ADR 0143 (`decompose-tool-monoliths`), the largest remaining split tool
translation unit was `tools/nexigen-phmd/phmd_supervision.cpp` at **931 lines**.
It mixed four independent responsibilities in one unit: status snapshot
publication and health draining; recovery/ack/recorder/lifecycle handling;
identity-claim/security/WaitSet attachment dispatch; and fault-storage polling,
recovery-rule dispatch and watchdog feeding. Its declarations already lived in
the private `tools/nexigen-phmd/phmd_state.hpp`, the private
`nexigen_phmd_runtime` static target was already linked by both
`nexigen-phmd` and `nexigen_phmd_internal_tests`, and no public header or
target graph change was required.

Baseline on clean `HEAD 7fceb77b`: 18 modules, 534 headers (480 public + 54
detail), 276 `source_cpp`, 22 CLI tools, 251 capabilities, 1,928 requirements,
5,931 scenarios, 142 ADRs, 438 archived changes; `header_ratio` ceiling
`0.9006` (480 public headers / 533 `.cpp` under `src/` + `tools/`), ledger
2,704 rows, tidy baseline 79 rows / 237 findings (20 in `include/`/`src/`).

## Decision

### D1 — Four-file seam map under `tools/nexigen-phmd/`

Replace `phmd_supervision.cpp` with four focused private translation units in
the existing `nexigen_phmd_runtime` static target. Every unit includes the
unchanged `phmd_state.hpp`; no new header, target, include directory, link
library, compile definition or install rule is added.

| File | Responsibility | After lines |
|---|---|---:|
| `tools/nexigen-phmd/phmd_status.cpp` | status snapshot configure/initialize/refresh/publish, row fault/recovery/checkpoint marks, `log_status_degraded`, watchdog status refresh, health update/drain helpers | 285 |
| `tools/nexigen-phmd/phmd_recovery.cpp` | recovery/ack/recorder-status open/drain/expiry, lifecycle channel open/drain, `to_phm_lifecycle`, `handle_exhausted_process` | 322 |
| `tools/nexigen-phmd/phmd_claims.cpp` | claim channel open/drain, security-event publication, checkpoint/tick/health/claims/acks/lifecycle/recorder attachment dispatch | 176 |
| `tools/nexigen-phmd/phmd_fault_recovery.cpp` | fault-storage open/poll checks, recovery-rule dispatch/application, unknown-group escalation, expired predicate and watchdog feed | 170 |

Bodies, comments and anonymous helpers moved verbatim from the removed
931-line monolith; anonymous helpers stay with the one unit that uses them
(health helper in `phmd_status.cpp`, lifecycle row helper in
`phmd_recovery.cpp`, recovery-rule helpers in `phmd_fault_recovery.cpp`).
Cross-unit calls use the existing private declarations in `phmd_state.hpp`
(363 lines, unchanged); no new declaration was required.

### D2 — Behavior, layout and concurrency preservation

- Loop/WaitSet/poll ordering, status publication cadence, log/metric bytes,
  recovery and watchdog decisions are unchanged.
- `phmd_state.hpp` structs, fields, order, `alignas(64)`, sizes and
  `static_assert`s are unchanged; no new shard, capacity, per-thread state,
  mutex, lock, allocation or copy is introduced.
- Every `std::atomic` load/store/RMW/wait/notify keeps its exact
  `memory_order` and operand order because the bodies moved verbatim.
- Every moved/new function passes `check_complexity.py --threshold 12` (hard
  gate 15) and `clang-format` is clean.
- One behavior-equivalent guard rewrite in `drain_claims` binds the unwrapped
  `std::optional` sample to a local reference before `has_value()`/`->` so the
  clang-tidy `bugprone-unchecked-optional-access` finding is eliminated; the
  condition order and behavior are identical.

### D3 — Build, fixtures, traceability and build budget

- `tools/CMakeLists.txt` replaces `nexigen-phmd/phmd_supervision.cpp` with
  `phmd_status.cpp`, `phmd_recovery.cpp`, `phmd_claims.cpp` and
  `phmd_fault_recovery.cpp` in the existing `nexigen_phmd_runtime` source list;
  `tests/quality/fixtures/configure-baseline-com.tsv` records the same order.
- `tests/quality/standard_scenario_traceability_test.py` replaces the old
  source in the `DECOMPOSED_TOOL_SOURCES` phmd group with the four new files,
  preserving assertion aggregation and every existing check; no new test
  source or CTest name is added.
- The `.cpp` denominator grows 533 → 536 (4 new units minus 1 removed) while
  public headers stay 480, lowering the shrink-only `header_ratio` ceiling in
  `quality/build-budget.tsv` from `0.9006` to the exact measured ratio
  **0.8955223880597015** (480 headers / 536 cpp, reported as `0.8955`); the
  ceiling is stored at full precision because a 4-decimal round-down would sit
  below the measured ratio. No other budget row is changed or raised.
- `cmake/tidy-baseline.tsv` remaps the old
  `tools/nexigen-phmd/phmd_supervision.cpp`
  `bugprone-unchecked-optional-access` 4-finding row after a pinned
  clang-tidy run: the four findings split as `phmd_recovery.cpp` 3 and
  `phmd_claims.cpp` 1; the claims finding is eliminated by the equivalent
  optional binding in D2. The baseline stays **79 rows / 236 findings**
  (production `include/`/`src/` findings stay 20), with
  `bugprone-unchecked-optional-access` 170 → 169 and no added check row.
  `cmake/check_tidy.py --self-test` and `tests/quality/tidy_gate_test.py`
  pass.

### D4 — Verification evidence

- The COM behavioral oracle passes: `nexigen_phmd_internal_tests` plus
  `nexigen_phmd_help`, `nexigen_phmd_usage`, `nexigen_phmd_hostile_config`,
  `nexigen_phmd_required_spec`, `nexigen_phmd_cli`, `nexigen_phmd_checkpoints`,
  `nexigen_phmd_safety_sections`, `nexigen_phmd_identity`,
  `nexigen_phmd_safety_loop`; CTest names, assertions, timeouts, labels and
  mutual-exclusion properties are unchanged and `phmd_internal_test.cpp`
  needs no include/link change.
- `nexigen_configure_equivalence` passes with the updated configure fixture;
  no new configured target/module/header/schema/contract appears.
- Both coverage tiers pass sequentially and keep every floor, including
  `coverage.file tools/nexigen-phmd/main.cpp` 85.0. Measured non-COM tools
  94.2 % lines / 81.2 % branches (2 596/2 755, 1 537/1 894), total 96.8 %
  lines / 86.2 % branches (33 795/34 897, 18 994/22 028); COM tools 94.0 %
  lines / 79.5 % branches (18 924/20 137, 11 825/14 883), `phm` module 97.3 %
  lines / 88.0 % branches (1 562/1 605, 859/976), total 95.6 % lines / 83.3 %
  branches (71 184/74 485, 39 859/47 862). No coverage or ratchet floor is
  lowered and no ratchet row is removed; `check_ratchet.py --root .` passes
  (68 gates, 251 risk floors).
- `scripts/run-quality-gates.sh`, docs/architecture/quality-gates gates,
  traceability/ratchet gates and the canonical eight-cell Debug/Release/TSan/
  ASan × COM/COM-free matrix pass with only existing named skips; no
  `include/nexigen/` or `src/` production file changes and public headers stay
  480 public / 534 total.

## Rejected alternatives

- **Keep `phmd_supervision.cpp` with more comments** — rejected: it would stay
  above the ~900-line guideline and keep four unrelated responsibilities in
  one translation unit.
- **`#include` fragments in one translation unit** — rejected: no real
  translation-unit boundary or targeted-analysis/compile benefit.
- **Create a new library or header for the split** — rejected: it would alter
  the tool-private target graph or public surface unnecessarily; the existing
  `nexigen_phmd_runtime` target and `phmd_state.hpp` already carry the seams.
- **Split unrelated phmd units** — rejected as scope creep; `phmd_runtime.cpp`
  (556), `phmd_telemetry.cpp` (446), `phmd_options.cpp` (185) and
  `phmd_state.hpp` (363) remain unchanged.

## Consequences

- The former 931-line `phmd_supervision.cpp` is removed; the four private phmd
  units are 285/322/176/170 lines with unchanged behavior, layout, atomics and
  public/installed surface (480 public / 534 total, `source_cpp` 276).
- `header_ratio` ceiling is lowered to `0.8955223880597015` (480/536,
  reported as `0.8955`), governed by this ADR; the tidy baseline is 79 rows / 236 findings, and both coverage tiers stay
  above their unchanged floors.
- `expected-facts.tsv` records computed `before` facts with ADR 0144 present
  (`adrs` 143) and expects only `archived_changes 438 -> 439` at archive.
- This is the follow-up to ADR 0143's deferred largest-unit note; ADR 0143
  remains frozen as the historical decomposition record.
- Records: archived 2027-01-01 as `2027-01-01-split-phmd-supervision`;
  `quality/archive-fact-corrections.tsv` gained 107 implementation-closeout and
  107 archive-closeout successor-snapshot rows with successor
  `split-phmd-supervision` (2 704 → 2 811 → 2 918 rows, zero preflight); active
  docs/tests were refreshed (adrs 143, archived_changes 439) and the paired
  Russian overview export regenerated.
