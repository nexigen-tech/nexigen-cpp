# Design

## Context

See `proposal.md`. The tree is clean: `scripts/run-quality-gates.sh` is green,
`cmake/check_ratchet.py` accepts all 50 gates, and both coverage trees build and report.
The remaining red number is the aggregate `coverage.total` target, and four bookkeeping
artifacts no longer describe the tree. This change closes them without touching run-time
code.

## Goals / Non-Goals

**Goals:**

- `openspec list` shows only real work in flight (two completed changes archived).
- Both coverage trees measure at or above 95.0 %, with the floors raised to match.
- `raise-aggregate-coverage` and `quality-9-5` reach 100 % of their tasks and are archived.
- The recorded header cost and the release-bar row describe the same 30-header sample.
- One baseline horizon (2027-03-31), with every exception carrying a written reason.
- `diagnostics` has a recorded decision instead of a standing question.

**Non-Goals:**

- No production, API or package change.
- No new coverage exclusions and no move of hardware glue out of `hw`/`tools-hw`
  (ADR 0013, ADR 0014 keep their dated floors).
- No median ceiling for header cost: the gate stays at the 5 000 ms hard bound (ADR 0030).
- No reopening of the JSON parser program (10.4 % against 10.9 % is a recorded deferral).
- No retargeting of the 13 wide headers.
- Verification added one diagnostics-only fix in `src/recorder/session_reader.cpp`
  (the record scan stops before a closed segment's footer); no API, package or
  pass/fail behavior changed.

## Decisions

1. **One change, `skip_specs: true`.** Every item is bookkeeping, measurement or tests; no
   capability changes. Keeping them together makes the archive step atomic: when this change
   is archived, no stale change remains in `openspec/changes/`.

2. **Coverage is closed by shared modules, not by the hardware tail.**
   The deficit is 106 lines in the non-COM tree (27 134 of 28 673; 95 % = 27 240) and 75 in the
   COM tree (39 261 of 41 406; 95 % = 39 336). Both trees build the same `exec`, `logging`,
   `hub`, `metrics`, `chrono` and `tools` sources, so tests added there count twice. Measured
   uncovered lines (deduplicated per line, `gcov -j`):

   | Area | Uncovered | Cheapest targets |
   |---|---:|---|
   | `src/exec` | 296 | `suite/suite_supervisor.cpp` 166, `control/execution_manager.cpp` 51 |
   | `src/hw` | 179 | hardware only — deferred (ADR 0013/0014) |
   | `tools` | 171 | `nexigen-export` main/cli 143 |
   | `src/recorder` | 100 | `session_reader.cpp` 49, `session_writer.cpp` 41 |
   | `src/canopen` | 88 | `canopen_decoder.cpp` 15, `pdo_decode.cpp` 10 |
   | `src/chrono` | 85 | `time_base_publisher.cpp` 16, `time_base_client.cpp` 11 |
   | `src/hub` | 63 | `http_server.cpp` 42 |
   | `src/logging` | 49 | `log_frame.cpp` 32 of 32 (fully uncovered) |
   | `src/metrics` | 37 | `provider.cpp` 25, `exponential_histogram.hpp` 21 |

   The plan is ~150 lines from `exec`, `logging`, `hub`, `metrics` and `chrono`, which clears
   both trees with margin (worst case 95.1 % non-COM, 95.2 % COM) and leaves the hardware
   bucket untouched. `tools`/`recorder`/`canopen` are the fallback if a chosen path turns out
   to be unreachable in-process.

3. **No exclusion is added to reach 95 %.** `cmake/coverage-exclusions.tsv` requires a reason
   and only shrinks; a test that cannot run is a finding, not a rounding tool.

4. **Floors rise only after the measurement.** The `coverage.total` rows move 94.1 → 95.0 and
   `coverage.total com` 94.5 → 95.0 after both targets are re-run and reported green, and
   `cmake/check_ratchet.py` is run again to confirm it accepts the rise. The ADR column stays
   `0010-honest-coverage-baseline.md`.

5. **Header cost: refresh the sample, not the bound.** `quality/header-cost.tsv` has 30 rows,
   all headers present, median 465.4 ms, p95 4 237.5 ms. `quality/release-bar.tsv` records a
   24-header run (median 948 ms, p95 4 172 ms) from before the wave-2/3/4 headers were added to
   `cmake/header-cost-sample.txt`. Re-running `cmake/release_bar.py` against the current sample
   makes the row and the TSV agree. Six heavy headers (`app/detail/*` ≈ 4.2–4.5 s,
   `app/policies/iceoryx2_policy.hpp` ≈ 4.4 s, `app/telemetry_core.hpp` ≈ 3.7 s,
   `metrics/meter.hpp` ≈ 3.0 s, `exec/instance/detail/instance_stop.hpp` ≈ 3.8 s) dominate p95;
   the median stays near 465 ms. The gate remains informational: it fails only above 5 000 ms.

6. **One baseline horizon.** 2027-03-31 is the horizon every ratchet baseline already uses;
   `cmake/public-surface.tsv` (28 rows) and `header_closure_over_50` join it. Exceptions are
   written down, not silently kept: `json_reach_share` keeps 2028-06-30 because the program is
   closed at 10.4 % against 10.9 % (pulling the date in would fail the gate), and
   `json_direct_carriers` drops its date because it already meets 17/17. The
   `quality/quarantine.tsv` row dated 2026-12-21 belongs to `exec-team`; it is either re-admitted
   with evidence or extended with a new date and a reason — not left to expire silently.

7. **`diagnostics` stays a leaf module (ADR 0037).** Ca = 0 is the normal state of a leaf public
   library: consumers are the examples, `tests/diagnostics` and
   `tests/packaging/consumer/diagnostics_json.cpp`, which is why it is installed. Merging it into
   `chrono` would rename `nexigen::diagnostics` types, move install entries, rewrite the layering
   rank and the `coverage.module diagnostics` row, and buy no runtime property. The ADR records
   the module's role (stopwatch/lap instrumentation for application code) and the review
   criterion: revisit only if a consuming module needs the types and the split starts costing a
   dependency edge.

## Risks

- **A chosen uncovered path needs hardware or a device.** Mitigation: `exec`, `logging`, `hub`,
  `metrics` and `chrono` paths are software-only; if one file turns out to need a real clock or
  socket, the fallback targets (`recorder/session_reader`, `canopen` decoders) are in-process.
- **Coverage denominators move while tests are added** (new test code is not scored, but header
  attribution can shift). Mitigation: raise the floors only from the final measured report, not
  from arithmetic.
- **Header-cost timing is machine-dependent.** Mitigation: the row is informational; the change
  records the measurement date and does not add a median ceiling. A median far above 465 ms is
  recorded as a finding in the changelog instead of being averaged away.
- **Archiving a change rewrites spec files under `openspec/specs/`.** Mitigation: archive the two
  completed changes first, inspect `git diff` for the spec moves, and only then touch code.

## Verification

- `scripts/run-quality-gates.sh` green; `cmake/check_ratchet.py --root .` accepts 50 gates with
  the raised floors.
- `scripts/validate.sh --tier coverage --j 64` and `--tier coverage-com` both report
  `TOTAL ≥ 95.0 %`.
- `python3 cmake/measure_header_cost.py --build-dir build-release-com` and
  `python3 cmake/release_bar.py` produce matching header-cost numbers; `release-bar.tsv` shows
  the 30-header row.
- `python3 cmake/check_build_budget.py --root .` and `python3 cmake/check_layering.py` accept the
  re-dated baselines.
- `openspec list` shows only `close-hygiene`; `quality-9-5` and `raise-aggregate-coverage` are in
  `openspec/changes/archive/`.
- `graphify update .` after the last code/test edit.
