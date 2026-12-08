# Proposal

## Why

The `tools` coverage module is the largest honest gap in the ratchet: floor
16.9 % against a dated target of 88.0 % by 2027-03-31 (ADR 0010). The gap is
almost entirely thin `main.cpp` glue across ~15 daemons and CLI tools — but
~25 glue tests for those tools already exist in `tools/CMakeLists.txt` and are
simply not run by the coverage target, whose test filter only selects
`nexigen_*_tests`, `nexigen_phmd_*`, and the viewer tests. The one daemon whose
glue tests *do* run under coverage (`phmd`) proves the pattern works: its
`main.cpp` is covered at 85 % (`coverage.file tools/nexigen-phmd/main.cpp`).
So most of the lift is wiring existing tests in, not writing new ones, plus
relocating the few pieces of real tool-local logic into library modules and
honestly separating the hardware-dependent tool glue.

## What Changes

- Extend the coverage target's test-selection filter so the deterministic
  daemon/CLI glue tests (`--help`, `hostile_config`, `required_spec`,
  `safety_sections`) run under coverage, with a denylist for hardware-only and
  heavy smoke tests. This is the single highest-leverage move: it drives every
  daemon's `main.cpp` argument-parsing and config-validation paths with no new
  test code.
- Split the `tools` coverage bucket: introduce a separate bucket for the
  hardware-dependent CAN tool entry points (the `*-hw` tools, `canvbus`,
  `canmon`), scored with its own honest dated floor instead of dragging the
  coverable daemons toward an 88 % target they cannot reach in CI.
- Extract real tool-local logic that already lives in library namespaces but
  physically under `tools/` — `recd`'s video-drain and daemon config,
  `export`'s MCAP adapter, `logd`'s session counters — into their library
  modules (`recorder`, `logging`, `export`) with unit tests, leaving thin
  `main.cpp` shells. This is cold-path relocation, not a behavior change.
- Add the missing glue tests for any daemon that still lacks them, reusing the
  established subprocess test pattern (`--help`, `hostile_config`, exit codes).
- Re-measure and raise the `tools` and `tools-hw` ratchet floors to the honest
  measured values; keep the 88.0 % dated target for the coverable bucket.
- No breaking changes.

## Capabilities

### New Capabilities

None — coverage measurement is an existing capability; this change only refines
its scoping rules and the test set it executes.

### Modified Capabilities

- `quality/coverage`: the `tools` coverage bucket is split to isolate
  hardware-dependent tool glue, and the coverage target's test selection is
  extended so daemon/CLI glue tests contribute to coverage.

## Impact

- **Code**: relocation of `tools/nexigen-recd/{video_drain*, recorder_daemon_config*}`,
  `tools/nexigen-export/mcap_output.{hpp,cpp}`, and `tools/nexigen-logd/session_counters.{hpp,cpp}`
  into `include/nexigen/<module>/` and `src/<module>/`; test additions; and
  build changes in `CMakeLists.txt` (coverage target test filter),
  `cmake/coverage_report.py` (module bucketing), `quality/ratchet.tsv`
  (new/raised floor rows), and possibly `cmake/coverage-exclusions.tsv`.
- **Performance / latency / allocation**: no impact on any hot path. The change
  touches build and test infrastructure plus cold-path code (daemon startup and
  config, file-write adapters). Relocated code is behavior-neutral, and the
  coverage target only runs a few more deterministic subprocess tests (seconds,
  not minutes) in CI.
- **Dependencies**: none added.
