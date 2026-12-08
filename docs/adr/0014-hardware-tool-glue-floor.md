# ADR 0014 — The `tools-hw` bucket, its measured floor and dated target

- **Status:** Accepted
- **Date:** 2026-12-08
- **Scope:** `quality/ratchet.tsv` (`coverage.module` scopes `tools`, `tools-hw`)
- **Change:** `openspec/changes/raise-tools-coverage`

## Context

One `tools` bucket scored every tool entry point together. It mixed two
populations: daemon/CLI glue that CI can execute, and the hardware-dependent
CAN entry points that only link the vendor-driver scaffold
(`VendorCanDriver`) and cannot run without vendor hardware. The bucket sat at
16.9 %, so the coverable glue was measured against a floor that the hardware
paths made unreachable.

Membership was confirmed at implementation (task 3.3):

| entry point | driver | bucket |
|---|---|---|
| `nexigen-canrx-hw` | `VendorCanDriver` scaffold | `tools-hw` |
| `nexigen-cantx-hw` | `VendorCanDriver` scaffold | `tools-hw` |
| `nexigen-canrx`, `nexigen-cantx` | `VirtualCanDriver` | `tools` |
| `nexigen-canvbus` | virtual bus generator | `tools` |
| `nexigen-canmon` | com monitor loop | `tools` |

The coverage target now also runs the deterministic daemon/CLI glue tests
(`--help`, `hostile_config`, `required_spec`, `safety_sections`, `usage`,
`identity`, `safety_loop`, `nexigen_export_cli`), with a declared denylist for
the `*-hw_help` tests and the serialized live-daemon smoke tests.

Measured on the clean COM coverage build (`build/coverage-com`, Debug, GCC
15.2, 2026-12-08):

| module | before | after |
|---|---:|---:|
| tools | 16.9 | 47.5 |
| tools-hw | — | 0.0 |

## Decision

- Raise the `coverage.module tools` floor from 16.9 to the measured 47.5. A rise
  needs no ADR; the 88.0 target by 2027-03-31 recorded in ADR 0010 stands.
- Add `coverage.module tools-hw` with floor 0.0 and target 88.0 by 2027-03-31.
  The floor is the honest measured baseline: no test executes the two
  vendor-driver entry points, because the harness has no vendor hardware and
  the `*-hw_help` tests are excluded by design from the coverage run.
- Score the bucket in `cmake/coverage_report.py` (`HARDWARE_TOOLS`) and add
  `tools-hw` to the COM-scoped module list in `CMakeLists.txt`, so the report
  and the ratchet name the same bucket.

The 0.0 floor is a floor, not a target: it makes the bucket visible and
prevents its lines from silently re-entering `tools`. Raising it requires a
deterministic driver double or a hardware-in-the-loop job, which is the dated
target's exit criterion.

## Consequences

- `tools` is measured against coverable glue only; its 47.5 floor can rise with
  tests instead of being pinned by hardware paths.
- `tools-hw` has no regression protection until a driver double exists; the
  dated target tracks that debt explicitly.
- A module can no longer be added to the report without a ratchet row: the
  coverage gate fails when the bucket has no floor.
- The build budget records the honest ratio after the five public recorder
  headers moved from `tools/` into `include/nexigen/recorder/`
  (`quality/build-budget.tsv`: 1.559 → 1.560). The 1.4 ratio target and its date
  are unchanged; the move raises the numerator, not the code volume.
