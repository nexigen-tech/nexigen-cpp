# Proposal

## Why

The last two quality changes closed the visible coverage and compile-surface
targets, but their timing evidence exposed a measurement problem. In ADR 0059
the sampled header-cost run showed unchanged headers drifting by **+5.8 % to
+38.3 %** under shared-host load, while the converted headers moved by
−28 % to −43 %; the largest sampled header
(`app/detail/application_impl_definitions.hpp`) showed 2 052.3 ms median
(+19.7 %) despite becoming parser-free. The release bar only enforces the
5 000 ms hard bound and does not compare recorded medians; the committed
`quality/header-cost.tsv` stores median/p95/max from three consecutive runs
per header, with no warmup, interleaving or spread information. The report-only
`incremental_p95_ms` row is stale at 1 523.9 ms, and `measure_build_budget.py`
also compiles each sample translation unit repeatedly without a warmup or
interleaving.

This makes timing weak evidence for the next compile-surface wave: a noisy
measurement can either hide a real regression or justify a budget change that
did not happen. The deterministic include-graph metrics (`json_reach_share`,
`json_direct_carriers`, closures and JSON-free membership) remain stable.

Baseline on clean `HEAD` `3a304cf` (2026-12-20):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 523 requirements, 4 342 scenarios, 58 ADRs,
  337 archived changes.
- Build budget: `public_headers` 567, `header_ratio` 1.422, `json_reach_share`
  1.8 % (10/567), `json_direct_carriers` 8, `header_closure_over_50` 3,
  `incremental_p95_ms` 1 523.9 (report-only).
- Header-cost sample: 41 headers; recorded max median 2 052.3 ms, max p95
  2 095.9 ms; hard bound 5 000 ms.
- No dedicated self-test exists for `measure_header_cost.py` or
  `measure_build_budget.py`; `release_bar.py --self-test` only covers header
  rows with the old seven-column schema.

## What Changes

- **Harden `cmake/measure_header_cost.py`.** Keep the semantic standalone
  front-end flags and 5 000 ms hard-bound behavior, but:
  - discard one warmup compile per sampled header;
  - measure a configurable number of rounds in interleaved/rotated header order
    instead of compiling all runs of one header consecutively;
  - record `runs` and `spread_pct` columns after the existing seven fields,
    plus a protocol metadata comment;
  - report per-header median/p95/max/spread and the worst spread;
  - add a compiler-free `--self-test` covering protocol order, formulas,
    schema and failure paths.
- **Harden `cmake/measure_build_budget.py`.** Add a discarded warmup per sample
  TU, interleave sample TUs across rounds, report per-TU median/spread, keep the
  existing `quality/build-budget.tsv` five-column shape and report-only
  `incremental_p95_ms` row, add `--warmup` and a compiler-free `--self-test`.
- **Update `cmake/release_bar.py`.** Parse/report the new header-cost columns
  and include the worst spread in the `header-cost` detail while keeping the
  same hard bound and no recorded-median comparison. Extend its self-test for
  the new row shape and malformed rows.
- **Re-measure the committed artifacts.** Regenerate the 41-header
  `quality/header-cost.tsv` with the hardened protocol on a quiet host and
  remeasure `incremental_p95_ms` on a Clang compile database, updating only
  that report-only row. No enforced budget ceiling/target changes.
- **Add decision record and governance.**
  - Add ADR 0060 documenting the measurable protocol, why deterministic graph
    metrics are the acceptance authority and sampled timing is corroborating
    evidence, the 15 % unchanged-control drift bound beyond which timing is
    inconclusive, and the remeasured values.
  - Add a `quality/header-cost` spec delta requiring the protocol and decision
    separation.
  - Update `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`
    refinement log, `docs/architecture.md`, project overviews/brief,
    `quality/traceability.tsv`, `CHANGELOG.md`, and Russian paired `.doc`
    exports if touched.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/header-cost`: adds a requirement that compile-surface budget
  decisions use deterministic include-graph metrics as authority, while sampled
  timing is corroborating evidence collected with warmup, interleaved rounds,
  recorded spread and a documented control-drift bound; noisy timing is
  explicitly inconclusive and cannot justify a budget change.

## Impact

- **Files:** `cmake/{measure_header_cost.py,measure_build_budget.py,
  release_bar.py}`, `tests/CMakeLists.txt` (self-test registrations only),
  `quality/{header-cost.tsv,build-budget.tsv,traceability.tsv}`,
  `docs/adr/0060-measurement-protocol.md`,
  `docs/agents/{quality-gates,architecture-rules}.md`,
  `docs/{architecture,project-brief,project-overview*.md}` and paired
  `docs/project-overview-rus.doc` if the Russian article changes,
  `CHANGELOG.md`, and
  `openspec/changes/measurement-hardening/specs/quality/header-cost/spec.md`.
- **No runtime/API/build-surface change:** no files under `include/`, `src/`,
  `tools/` or installed support sets; no module, target, edge, header count,
  `source_cpp`, floor, exclusion or budget ceiling changes. Only measurement
  tooling, artifacts and tests.
- **Expected facts after archive:** capabilities 198, headers 620 (567 public
  + 53 detail), `source_cpp` 249, modules 19, CLI tools 20 unchanged;
  requirements 1 523 → 1 524, scenarios 4 342 → 4 345, ADRs 58 → 59, archived
  changes 337 → 338.
