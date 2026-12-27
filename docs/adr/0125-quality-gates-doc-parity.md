# ADR 0125: Quality-gates numeric summary parity — generated region, fail-closed gate and stale-doc cleanup

- **Status:** Accepted
- **Date:** 2026-12-28
- **Change:** `sync-stale-docs`
- **Decision:** Keep the volatile numeric traceability and registry summary of
  `docs/agents/quality-gates.md` in one genuinely generated region between
  exactly one pair of `<!-- quality-gates-summary:begin -->` /
  `<!-- quality-gates-summary:end -->` markers. Derive every field from
  `quality/ratchet.tsv`, `quality/scenario-map.tsv`,
  `quality/traceability-risk.tsv`, `openspec/specs/**/spec.md`,
  `cmake/header-closure-budget.tsv` and `cmake/test-size-budget.tsv`, enforce it
  with the compiler-free, offline, stdlib-only
  `cmake/check_quality_gates_docs.py` gate, synchronize the stale active prose
  summaries and historical banners, retire tracked `initial_spec/`, and record
  the result as capability `quality/quality-gates-doc-parity` (5 requirements,
  20 scenarios, standard/100.0) without changing production code, headers,
  contracts, schemas or thresholds.
- **Gates:** `python3 cmake/check_quality_gates_docs.py --root .`,
  `python3 tests/quality/quality_gates_docs_gate_test.py`,
  `python3 tests/quality/quality_gate_runner_test.py`,
  `scripts/run-quality-gates.sh`, `python3 cmake/check_docs_links.py --root .`,
  `python3 tests/quality/spec_consistency_test.py`,
  `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`,
  `python3 tests/quality/docs_drift_gate_test.py`,
  `cmake/check_traceability.py`, `cmake/gen_scenario_map.py --check`,
  `cmake/check_ratchet.py`, strict OpenSpec validations, and the sequential
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers and the canonical
  eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Active docs still carried hand-written volatile numbers that had drifted from
the authorities even while the generated architecture-facts region was green.
`docs/agents/quality-gates.md` repeated an obsolete traceability block
(`2 898 / 5 736 = 50.52 %`, `239` risk floors, `225` risk rows / `standard
71`, `42` budgeted headers); `TODO.md`'s open parser item still asked to remove
`17` direct carriers at a `10.9 %` floor although `quality/build-budget.tsv`
records `6` direct carriers and `1.4 %` reach (`7 / 500`); the same old
traceability narrative (`1 897 / 4 769 = 39.78 %`, `206/206`, residual
`2 872`) was duplicated in `docs/architecture.md`, `docs/project-brief.md`,
`docs/project-overview.md` and `docs/project-overview-rus.md`, together with
stale static-depth and coverage snapshots. `docs/project-analysis.md` and
`docs/code-analysis-2026-11-03.md` were already historical in the docs-drift
allowlist but lacked visible banners, and `initial_spec/` still held 38 tracked
pre-OpenSpec draft files referenced by active docs.

## Decision

### Generated summary region and fields

`docs/agents/quality-gates.md` contains one fixed Markdown table between the
`quality-gates-summary` begin/end markers, with these rows in order:
`ratchet_rows`, `risk_rows`, `risk_tiers`,
`traceability_bound_total`, `traceability_share_pct`,
`traceability_floor_pct`, `traceability_residual`,
`module_floor_measured`, `tier_floor_target_measured`, `scenario_map_rows`,
`scenario_map_unique_annotations`, `scenario_headings_unique`,
`header_closure_rows` and `test_size_rows`. Counts use space thousands
grouping; two-decimal percentages and truncated-share math match
`cmake/gen_scenario_map.py`. The region replaces the hand-written current-state
paragraph; duplicated active summaries point to the region or its authorities
instead of copying mutable numbers. The risk-registry prose no longer repeats
the mutable row/tier counts, and the header-closure count is corrected to `40`.

### Gate semantics and pipeline integration

`cmake/check_quality_gates_docs.py` supports `--root DIR` (default repository
root), `--write` and `--self-test`, exits `0` clean, `1` violation and `2`
usage/input error. Default check mode is read-only: it strictly parses the
authority files and scenario headings (missing/malformed files, rows,
capabilities or duplicate scenario headings fail naming the authority path),
requires exactly one valid marker pair (missing, duplicate, nested, stray or
unbalanced markers fail naming the document line and marker), and reports every
stale field as `docs/agents/quality-gates.md:<line>: <field>: documented X,
computed Y`. `--write` rewrites only the bytes between existing markers
atomically, preserves every surrounding byte, refuses missing/duplicate markers
and is idempotent (a second run makes no change). The gate is added to
`cmake/quality_gate_runner.py` (hence `scripts/run-quality-gates.sh`), the CI
coverage-job static checks with the same command/root, and both Python branches
of `tests/CMakeLists.txt` as `nexigen_quality_gates_docs_gate` plus
`nexigen_quality_gates_docs_gate_selftest` (label `quality`, timeout `120`,
`SKIP_RETURN_CODE 77` fallback). `tests/quality/quality_gates_docs_gate_test.py`
covers the 20 capability scenarios with temporary fixture trees plus repository
checks, including the `225 -> 242`, `standard 71 -> 88` and `42 -> 40`
regression classes.

### Stale prose, historical banners and initial_spec provenance

`TODO.md`'s open parser paragraph now states the current `6` direct carriers,
`1.4 %` reach (`7 / 500`), the six carrier paths from
`quality/build-budget.tsv`/ADR 0122 and the reachable
`core/integrity/verified_file.hpp`, while historical wave 1–4 entries stay
frozen. The duplicated traceability/static-depth/coverage snapshots in
`docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`
and `docs/project-overview-rus.md` now point to the generated summary region or
the authorities and keep their ADR references (including ADR 0124 and ADR 0125).
`docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` carry
historical-status banners naming their snapshot dates and current authorities
(`README.md`, `docs/architecture.md`, `docs/agents/quality-gates.md`,
`quality/ratchet.tsv`, `quality/scenario-map.tsv`) while their dated bodies and
existing `historical` allowlist rows remain intact. Tracked `initial_spec/`
(38 files) is removed from the working tree; the files remain recoverable from
Git history at baseline commit `c64bf57e` (for example
`git show c64bf57e:initial_spec/exec/execution_manager.md`). Active references
in `docs/em-deferred.md` and `docs/platform-ideas/suite-platform-orchestration/`
state the removal and provenance without broken paths; archived changes, prior
ADRs and CHANGELOG history are not rewritten.

## Rejected Alternatives

- **Keep hand-maintained numbers and rely on review.** ADR 0122, ADR 0123 and
  ADR 0124 each updated parts of the same pages and left other numbers stale;
  the drift is recurring and silent.
- **Parse arbitrary prose sentences in `check_docs_links.py`.** Brittle across
  wording, language and formatting and unable to offer a deterministic
  `--write`; a marked generated table mirrors the proven architecture-facts
  pattern.
- **Extend `gen_scenario_map.py` to rewrite prose directly.** Mixes scenario-map
  generation with documentation layout and would couple a data generator to one
  document's wording.
- **Delete or rewrite the dated analysis bodies.** They are historical audit
  records; an explicit banner and the existing docs-drift historical rows keep
  the distinction visible without falsifying history.
- **Keep `initial_spec/` in the working tree.** Git history retains the
  provenance at `c64bf57e`; keeping a second stale copy causes active-reference
  drift and review noise.

## Verification

- strict OpenSpec validation for the active change and main specs, `/opsx`
  archive closeout, `check_architecture_docs.py --show-facts` facts unchanged
  except capabilities `242 -> 243`, requirements `1901 -> 1906`, scenarios
  `5796 -> 5816`, ADRs `123 -> 124`, archived changes `415 -> 416`.
- `check_quality_gates_docs.py --root .` passes after acceptance; `--write` is
  idempotent; the fixture test passes all 20 scenarios and the gate appears in
  the bounded-parallel manifest, CI static checks and both CTest Python
  branches.
- `scripts/run-quality-gates.sh`, docs links, spec consistency, architecture
  facts/gate tests, quality runner tests, all contract/schema/config gates and
  the sequential `scripts/validate.sh --tier ci --j 64`, both coverage tiers
  and the canonical eight-cell `scripts/run-test-matrix.sh -j 64` pass with zero
  failures and only existing named skips; no production C++/header/contract/
  schema/budget threshold changed.
