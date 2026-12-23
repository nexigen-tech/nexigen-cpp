# Design

## Context

See `proposal.md`. Baseline is the current working tree after
`ratchet-traceability-floors`: 19 modules, 608 headers (553 public + 55
detail), 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 565 requirements,
4 507 scenarios, 92 ADRs, 377 archived changes. Coverage floors live only in
`quality/ratchet.tsv`; no exclusions or production changes are involved.

## Goals / Non-Goals

**Goals:**

- Recover both canonical coverage tiers to green with behavior tests in
  existing suites.
- Raise each measured module (and core branch) floor to the truncated measured
  value, never lowering a row.
- Record the measurement, test additions, final floors and verification in
  ADR 0094 and active documentation.

**Non-Goals:**

- No production code, public API, header, `src/`, `tools/`, CMake target,
  exclusion or threshold-lowering change.
- No new test binary or unrelated coverage/mutation work.

## Decisions

### D1. Existing-suite tests for uncovered error and JSON edges

- Add tests only in existing C++ suites; keep CCN low and deterministic (no
  sleeps/retries). Cover the uncovered production branches measured by gcov:
  - `core`: `include/nexigen/core/settings_io.hpp` empty `parse_u64`,
    non-string `read_sink_string` diagnostic, missing `find_sink`, `sink_field`.
  - `logging`: `src/logging/settings.cpp` malformed nested sinks/throttle/
    legacy aliases and diagnostics separator; `include/nexigen/logging/settings.hpp`
    `check_capacity` `max_producer_threads` overflow path.
  - `metrics`: `src/metrics/iceoryx2_metric_sink_settings.cpp` all JSON paths;
    `src/metrics/metrics_settings.cpp` malformed nested/legacy sink branches
    and diagnostics separator.
  - `tracing`: `src/tracing/iceoryx2_trace_sink_settings.cpp` all JSON paths;
    `src/tracing/tracing_settings.cpp` malformed document/sinks/sink branches.
  - `sm`: `src/sm/sm_manifest.cpp` start-guard diagnostics/JSON/validation and
    `src/sm/lightweight_state_machine.cpp` malformed `on_state`/transition JSON.

### D2. Truncated measured floors

Floors are set to the truncated tenths of the measured fraction (not rounded),
allowing the report's 0.05 tolerance, with `target = floor`, `target_date = -`
and ADR `0094-coverage-debt-wave4.md`. Only the nine measured rows change;
no row drops (checked by `cmake/check_ratchet.py`).

### D3. Records and verification

Record the before/after table, test additions, final floor rows and rejected
alternatives (exclusions, denominator tricks, lowering floors, production
test hooks) in ADR 0094. Update `quality/traceability.tsv`, coverage docs,
overviews, CHANGELOG, generated facts and archive amendments. Verify both
canonical coverage tiers sequentially with `-j 64`, targeted suites, static
gates, full test matrix and archive facts. No spec delta
(`skip_specs: true`).
