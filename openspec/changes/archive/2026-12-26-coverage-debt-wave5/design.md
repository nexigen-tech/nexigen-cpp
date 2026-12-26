# Design

## Context

See `proposal.md`. The debt surfaced during closure of
`json-schema-contracts`; the working tree already carried older module floors
whose measured values had dropped below them. The canonical coverage trees
measure the compiled source set, so a new compiled helper changes
`source_cpp` 273 -> 274 and ADR 0108 changes `adrs` 106 -> 107.

## Goals / Non-Goals

**Goals:**

- Close every failing coverage gate on the current tree with behavior tests and
  reachable code, not exclusions or lowered floors.
- Raise every ratchet row whose truncated measured canonical value rose; leave
  all lower-than-floor rows untouched and unchanged.
- Keep header file `supervised_entity.hpp` at 100.0 % by removing unreachable
  branches through a compiled helper.
- Reconcile archived-change claims and generated facts/amendments.

**Non-Goals:**

- No new spec capability or scenario; no runtime API/payload change beyond the
  bounded-reader fix and helper relocation; no test-size budget increase; no
  lowering of any floor or exclusion-table entry.

## Decisions

### D1. Tests target surviving uncovered branches

Use existing small test suites so no budgeted file grows: application phase and
supervision channel edges, exec edge-path helpers, PHM snapshot/observability,
SM status/observability, observe/bridge/tool/recorder/probe suites, and
contract JSON/status paths. Keep tests deterministic and under the 1500-line
threshold.

### D2. Compiled helper for the header file floor

`SupervisedEntity::open_group_listener` lives in `src/phm/supervised_entity.cpp`
and is declared privately in `include/nexigen/phm/supervised_entity.hpp`.
The constructor uses the validated `RunScope::prefix` directly, eliminating the
unreachable derived-channel error branch. Both unopenable/missing SM field
cases continue to yield `std::nullopt`.

### D3. Upward-only floor policy

Use the canonical run measurements parsed from the coverage report as truncated
tenths, with `target = floor` and the new ADR. Do not lower the existing higher
rows for COM `app`/`exec`/`tools` or canopen/diagnostics; do not touch
non-COM-only rows that are not scored. Update ADR 0107/CHANGELOG so the earlier
coverage-pass statement is backed by ADR 0108's closure, then archive with
same-commit appended fact amendments.
