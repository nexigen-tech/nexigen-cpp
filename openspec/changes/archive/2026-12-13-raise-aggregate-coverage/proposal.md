# Proposal

## Why

The aggregate line-coverage gate is the last open target of the ten-gate
release bar: the COM build measures 84.9 % against a 95 % dated target (the
floor is the honest 79.7 % baseline). The gap is ~3,900 lines, dominated by the
`tools` module (47.5 %, ~2,840 uncovered — 71 % of the gap), then `exec`,
`canopen`, `sm`, `com`, `app`, and the already-high "tail" modules. Closing it
takes the project to a fully green release bar.

## What Changes

- Add unit and subprocess tests that raise coverage across the modules below
  target, ordered by uncovered-line mass:
  - `tools` (47.5 % → 88 %+): the remaining daemon logic beyond the wired glue
    tests — `recd` video-drain and config, `export` MCAP edge paths, and the
    `sm`/`exec`/`logd`/`phmd`/`hub`/`chronod`/`metricsd` main paths.
  - `exec` (88.3 % → 95 %): admission control, suite supervisor, state
    transitions.
  - `canopen` (85.4 %), `sm` (84.2 %), `com` (91.5 %), `app` (~89 %) toward 95 %.
  - "Tail" modules already near 95 % (`metrics`, `recorder`, `chrono`,
    `tracing`, `phm`, `logging`, `hub`) up to 96–98 %.
- Accept the hardware modules (`hw` 58 %, `tools-hw` 0 %) as the uncoverable
  tail within the 5 % uncovered budget; they are deferred, not excluded.
- Extract cold child-setup, suite-planning, stop-path and state-client helpers
  into `detail` headers so their branches are covered in-process (no behavior
  change).
- Raise the `coverage.total` floors from 82.0/79.7 to 95.0 once the aggregate
  is measured at 95 %.
- No production behavior changes; no breaking changes.

## Capabilities

None. This is a test-coverage change with no spec-level behavior change;
`.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Code**: tests (`tests/**`, `tools/**/tests`, subprocess tests), the extracted
  cold-path `detail` helpers, plus the `coverage.total` ratchet rows.
- **Quality**: closes `quality-9-5` task 5.2, the last open task.
- **Performance / latency / allocation**: none — tests and measurement only.
- **Dependencies**: none added.
