# Design

## Context

The coverage denominator is the compiled source set under `include/`, `src/`
and `tools/` (spec `quality/coverage`; change `quality-9-5` is still in flight
and adds the denominator/parity/viewer-tooling requirements). `cmake/coverage_report.py`
assigns each scored file to a module bucket: `include/nexigen/<m>` and `src/<m>`
map to `<m>`, and `tools/nexigen-<tool>` maps to the viewer bucket (`canview`,
`logview`, `videoview`) for the three viewers or to `tools` for everything else.

The `tools` bucket is the ratchet's largest gap (floor 16.9 %, target 88.0 %
by 2027-03-31, ADR 0010). Two facts shape the approach:

1. The coverage target runs tests through a name filter that only selects
   `nexigen_*_tests`, `nexigen_phmd_*`, and the viewer tests
   (`CMakeLists.txt`, the `coverage` custom target's `-R`/`-E` flags). ~25
   daemon/CLI glue tests already exist in `tools/CMakeLists.txt` but are
   skipped by that filter. `phmd` is the proof point: its tests run and its
   `main.cpp` is at 85 %.
2. The few pieces of real tool-local logic already live in library namespaces
   (`nexigen::recorder` for `video_drain` and `recorder_daemon_config`) but
   physically under `tools/nexigen-recd/`, so they score in `tools` instead of
   the well-covered `recorder` bucket.

## Goals / Non-Goals

**Goals:**

- Make the existing deterministic daemon/CLI glue tests count toward coverage.
- Isolate hardware-dependent CAN tool entry points so they stop dragging the
  coverable `tools` target toward an unreachable 88 %.
- Move the recorder-namespaced tool logic into the `recorder` module where its
  coverage is already measured at 95 %.
- Raise the `tools` floor to an honest measured value.

**Non-Goals:**

- Do not chase 88 % for hardware-dependent glue this cycle; it gets a dated
  lower floor like `hw` (ADR 0013).
- Do not restructure the three viewers (already 85–89 %, separately scored).
- Do not change any hot path or the coverage denominator rule itself.

## Decisions

### D1 — Split the `tools` bucket minimally: add `tools-hw`

Introduce a `tools-hw` bucket for the hardware-dependent CAN tool entry points
(`nexigen-canrx-hw`, `nexigen-cantx-hw`). Everything else stays in `tools`.
Membership was confirmed at implementation (task 3.3): those two entry points
link the `VendorCanDriver` scaffold, while `nexigen-canrx`, `nexigen-cantx`,
`nexigen-canvbus` and `nexigen-canmon` use the virtual driver or a com-only
monitor loop and stay coverable in `tools`.

- *How*: in `coverage_report.py::module_of`, check a hardware set before the
  viewer check and return `tools-hw`; add `tools-hw` to the report's preferred
  module order and to the `_nexigen_coverage_scopes` list in `CMakeLists.txt`
  (COM-scoped, like `tools`), plus a `coverage.module tools-hw` ratchet row.
- *Alternatives considered*: (a) a finer `tools-daemon`/`tools-cli` split — more
  buckets, no benefit yet; (b) folding the hardware tools into the existing
  `hw` module — mixes a library module with tool glue and would regress `hw`'s
  measurement semantics. Rejected in favor of the minimal, honest split.

### D2 — Extend the coverage `-R` filter to run the glue tests

Replace the fixed alternation with a group that also selects the non-viewer
tool tests, and add an explicit denylist:

```cmake
-R "^(nexigen_.*_tests|nexigen_(exec|hub|chronod|sm|em|logd|metricsd|traced|recd|export|canrx|cantx|canmon|canvbus)_.*|nexigen_(canview|logview|videoview)_.*)$"
-E "(^nexigen_.*_hw_help$|^nexigen_(chronod|em|logd|metricsd|traced)_smoke$|_cli_tests$)"
```

- *Include* the deterministic `--help`, `hostile_config`, `required_spec`,
  `safety_sections`, `usage`, `identity`, and `safety_loop` tests, plus
  `nexigen_export_cli` (the export CLI test binary is `nexigen_export_cli_tests`;
  its ctest name is `nexigen_export_cli`, currently unselected).
- *Exclude* hardware help (`*-hw_help`), the live-daemon smoke tests (serialized,
  heavier), and keep `_cli_tests$` (today it matches `nexigen_run_cli_tests` in
  `tests/CMakeLists.txt`; retain until its exclusion reason is confirmed).
- *Alternatives considered*: (a) include the smoke tests too — more `main()`
  coverage but risks CI flakiness/serialization; deferred to a follow-up after
  timing is measured. (b) Per-test `LABELS` filtering — ctest `-R` is already
  the mechanism; a denylist is simpler than introducing label discipline for
  every tool.

### D3 — Extract recorder-namespaced logic into the `recorder` module

Move `tools/nexigen-recd/video_drain.hpp`, `video_drain_stats.hpp`,
`video_subscription.hpp`, `event_gap_tracker.hpp`, and
`recorder_daemon_config.hpp` into `include/nexigen/recorder/` (they are already
`namespace nexigen::recorder` and include only library headers). Ship unit tests
for them in the same change so the `recorder` bucket (95.1 %) does not regress.

- `mcap_output` (`nexigen::exportc`, 127 lines) and `session_counters`
  (`nexigen::logd`, 13 lines) stay in place: they are already covered by
  `nexigen_export_cli` and `nexigen_logd_session_counters`, both of which D2
  wires into the coverage run.
- *Alternatives considered*: (a) create a new `export` library module for
  `mcap_output` — a whole new scored bucket + ratchet row for 127 lines;
  rejected. (b) leave `video_drain` in `tools` and cover it via a subprocess
  test — harder to exercise the frame-parsing paths deterministically than a
  unit test on the moved component; rejected.

### D4 — Re-measure, raise `tools`, add `tools-hw` with an ADR

After D2 + D3, run the COM coverage build, record the honest `tools` and
`tools-hw` percentages, then:

- raise the `tools` floor in `quality/ratchet.tsv` to the measured value (a
  rise needs no ADR; keep 88.0 % as the dated target);
- add `coverage.module tools-hw` with the measured value as floor and a dated
  88.0 % target, backed by a new ADR that names the gate and records the
  measured baseline (mirroring ADR 0013 for `hw`).

### D5 — Ordering

1. Measure the current COM coverage (baseline).
2. D2 (wire existing tests) — highest leverage, no new test code.
3. D3 (extract recorder logic) with unit tests.
4. Re-measure and D4 (ratchet + ADR).

Each step is independently verifiable by the coverage target.

## Risks / Trade-offs

- [Wired tests are slow or flaky] → Start with only the deterministic
  `help`/`hostile_config`/`required_spec`/`safety_sections` tests; keep the
  live-daemon smoke tests out; measure the coverage job's wall time in CI.
- [Extraction regresses the `recorder` floor] → Move and test in the same
  change; the moved lines are already recorder-namespaced and unit-testable.
- [`tools-hw` membership is uncertain (`canvbus`, `canmon` may be software-only)]
  → Resolved at implementation: both are software-only (virtual driver / com
  monitor) and stay in `tools`; only the two `VendorCanDriver` entry points are
  scored as `tools-hw`.
- [Coordination with in-flight `quality-9-5`] → This delta only ADDs
  requirements to `quality/coverage`, so it composes with `quality-9-5`'s
  denominator/viewer-tooling requirements without conflict.

## Migration Plan

Single-repo change; no data migration. Rollback is reverting the ratchet floor,
the `-R`/`-E` filter, and the `module_of` split (all versioned). The extracted
files are moved in one commit with their includes updated and tests added, so
`git` history stays attributable.

## Open Questions

- Exact post-wiring `tools` and `tools-hw` percentages (determined by running
  the COM coverage build).
- Whether the live-daemon smoke tests can join the coverage run later.
- Final `tools-hw` membership once `canvbus`/`canmon` hardware dependence is
  confirmed. Resolved: `tools-hw` = `nexigen-canrx-hw` + `nexigen-cantx-hw`.
- Whether `mcap_output` should eventually graduate to a library module.
