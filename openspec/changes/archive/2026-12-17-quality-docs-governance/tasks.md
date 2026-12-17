# Tasks

This change touches documentation, OpenSpec specs, quality metadata and Python/TSV gate tooling;
no `include/`, `src/`, CMake target/flag or compiled C++ test source changes. Build with `-j 64`
is not required; no full product matrix is required unless a compiled input is accidentally
touched (then stop and run `scripts/run-test-matrix.sh -j 64`). No include headers are touched,
so no Doxygen updates or Mermaid path/edge changes are required; generated architecture facts
only refresh after archive.

## 1. Build-budget governance implementation (ADR 0049)

- [x] 1.1 Write `docs/adr/0049-build-budget-governance.md` (Accepted, 2026-12-17): context
  (`quality/build-budget.tsv` documented shrink-only but `check_build_budget.py` compares only
  measured values to current ceilings and has no baseline/ADR check; `formalize-com-rtti` raised
  `header_ratio 1.481 -> 1.485` after deleting `rtti_anchor.cpp` with rationale only in change
  design/changelog; `check_ratchet.py` baseline+ADR precedent), decision (five-column schema
  with per-row `adr`; compare enforced ceilings/targets/target dates against committed baseline
  from `HEAD` or `--baseline`/`--git-ref`; relaxations require an existing `docs/adr/` file
  naming the metric; shrink-only/stale/direct value and dated-target checks unchanged;
  report-only `incremental_p95_ms` excluded; legacy four-column baseline accepted as
  `adr="-"`), rejected alternatives (manual review only; freezing thresholds in prose; moving
  build-budget rows into `quality/ratchet.tsv` and duplicating semantics), consequences and
  verification.
- [x] 1.2 Update `quality/build-budget.tsv` to the strict five-column header
  `# metric\tvalue\ttarget\ttarget_date\tadr`; append `-` to every existing row without changing
  any current value/target/date (`public_headers 567 - - -`,
  `header_ratio 1.485 - - -`, `json_reach_share 9.3 10.9 - -`,
  `json_direct_carriers 16 16 - -`,
  `header_closure_over_50 6 6 2027-03-31 -`,
  `incremental_p95_ms 1523.9 - - -`). Update `cmake/measure_build_budget.py` (`HEADER` five
  columns; write `incremental_p95_ms\t{p95:.1f}\t-\t-\t-`; preserve untouched rows including
  `adr` cells byte-identically).
- [x] 1.3 Extend `cmake/check_build_budget.py`: strict five-column current parser with `adr`
  validation (`-` or `docs/adr/[0-9]{4}-[a-z0-9][a-z0-9-]*\.md` existing file whose text
  mentions the metric); legacy four-column baseline compatibility (`adr="-"`); CLI
  `--baseline PATH` and `--git-ref REF` default `HEAD` loading baseline via
  `git -C <root> show <ref>:<relative budget path>` (absent/unreadable/missing baseline = empty
  baseline like `check_ratchet.py`); compare enforced metrics (`public_headers`, `header_ratio`,
  `json_reach_share`, `json_direct_carriers`, `header_closure_over_50`; skip report-only
  `incremental_p95_ms`) and reject ceiling or target increases and target-date removal/later
  extension without a valid row ADR, naming metric and both old/new values (use existing
  per-metric tolerance: `1e-3` for `header_ratio`, `1e-9` otherwise); keep
  `enforce_shrink_only` stale/dated-target behavior unchanged. Expand `--self-test` with
  fixtures for five-column clean budget, legacy four-column baseline, ceiling/target/date
  relaxation rejected without ADR, valid ADR acceptance, missing/non-mentioning ADR rejection,
  report-only change allowed, explicit/absent baseline loading, malformed header/field-count,
  and all existing fan-in/shrink/stale/dated-target cases. Do not add new test identifiers.
- [x] 1.4 Verify the real tree gate: `python3 cmake/check_build_budget.py --root .` still
  reports exactly `567` public headers, ratio `1.484` against ceiling `1.485`, JSON reach
  `9.3 %`, direct carriers `16`, `6` closures over 50; `--self-test` passes;
  `nexigen_build_budget_gate` and `nexigen_build_budget_gate_selftest` pass in an existing
  configured tree; also verify a temporary fixture that raises a ceiling without ADR fails and
  with a valid ADR passes via CLI/`--baseline`.

## 2. Synchronize active docs and specs

- [x] 2.1 Rewrite `docs/agents/quality-gates.md` Build budget section: remove stale
  `Today 10.2 % / 17 / 11` and incorrect "Five numbers ... Four are shrink-only" wording;
  state current measurements/ceilings (`public_headers 567`, `header_ratio` ceiling `1.485` /
  measured `1.484` = 567 / 382 cpp as reference metric with the 1.481 -> 1.485 history now
  governed by ADR 0049, `json_reach_share 9.3 %` (53 / 567) with 10.9 % target,
  `json_direct_carriers 16` with 16 target, `header_closure_over_50 6` with ceiling 6 and
  target 13 dated 2027-03-31, five enforced rows plus report-only `incremental_p95_ms`,
  `quality/build-budget.tsv` as authority); document the five-column `adr` schema,
  `--baseline`/`--git-ref` (`HEAD` default), ADR-backed relaxation rule, legacy four-column
  baseline compatibility, ADR 0049 link, and add a short note on the opt-in MCAP benchmark
  `-fexceptions` contract (isolated object target linked after `nexigen_options`; MCAP's
  explicit `throw` makes a regression fail compilation; production targets never inherit it).
  Update the gate table row scope/wording if needed.
- [x] 2.2 Update `docs/agents/architecture-rules.md` rule 7.3 (or adjacent row) to state
  build-budget ceiling/target/target-date relaxations require an ADR naming the metric and are
  enforced against the committed baseline by `check_build_budget.py` (ADR 0049); add a
  2026-12-17 refinement-log entry. Update `quality/traceability.tsv` notes (no new test IDs)
  for `quality/definition-of-done`/`quality/header-cost` naming ADR 0049 baseline governance.
- [x] 2.3 Update active RTTI wording to ADR 0048 policy in
  `docs/tracing-guide.md`, `docs/tracing-guide-rus.md`, `docs/metrics-deep-dive.md`,
  `docs/metrics-deep-dive-rus.md`, `docs/articles/platform.md`, `docs/articles/com.md` and
  `docs/articles/core.md`: `-fno-exceptions` always; COM-free `-fno-rtti`; COM-on `-frtti` for
  every TU through `nexigen_options`; production code RTTI-construct-free and checked by
  `cmake/check_rtti_policy.py` (tests opt in only for ABI pins). Preserve module-design
  statements about type erasure/no RTTI usage; do not edit dated historical analyses
  (`docs/code-analysis-2026-11-03.md`, `docs/project-analysis.md`).
- [x] 2.4 Keep the packaging and definition-of-done delta specs in
  `openspec/changes/quality-docs-governance/specs/` consistent with the main specs: packaging
  requirement/scenario names the eight support headers with COM-free two vs COM-only six
  split; definition-of-done requirement/scenarios state baseline/ADR relaxation and unchanged
  shrink/stale enforcement. After archiving, ensure `openspec/specs/packaging/spec.md` is
  updated from the delta (no remaining "two documented definitions-support headers" text) and
  `openspec/specs/quality/definition-of-done/spec.md` gains the new requirement (existing
  requirements untouched).

## 3. Changelog, verification and archive

- [x] 3.1 Add a `CHANGELOG.md` `## Unreleased — quality-docs-governance` entry summarizing
  build-budget five-column baseline/ADR governance (ADR 0049), docs/spec drift fixes
  (quality-gates numbers, packaging eight support headers, active RTTI guides/articles) and
  MCAP exception contract documentation; state explicitly no C++/CMake/runtime/public-API
  change.
- [x] 3.2 Run verification: `openspec validate quality-docs-governance --strict`,
  `scripts/run-quality-gates.sh`, `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_traceability.py --root .`, `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_ratchet.py --root .`, `python3 cmake/check_build_budget.py --root .`
  and `--self-test`. Verify doc greps: no `Today 10.2`/`Today 17`/`Today 11` in
  `docs/agents/quality-gates.md`; active RTTI guides/articles no longer claim a globally
  RTTI-disabled build or com-local-only exception and reference ADR 0048 wording; historical
  analyses unchanged. Inspect `git diff --name-status` for only planned docs/spec/tooling/
  evidence files (no `include/`, `src/`, CMake target/flag, test source changes; if any appear,
  stop and run the full `-j 64` matrix per AGENTS.md/OpenSpec).
- [x] 3.3 Run `graphify update .`, archive `quality-docs-governance`, then run
  `python3 cmake/check_architecture_docs.py --root . --write`. Verify only expected fact cells
  change: `requirements 1502 -> 1503`, `scenarios 4282 -> 4285`, `adrs 47 -> 48`,
  `archived_changes 315 -> 316`; headers `616` (`567`/`49`), modules `19`, `source_cpp 247`,
  targets/edges unchanged. Run `--write` again (no changes), run check mode, and verify
  `openspec validate --archived --strict` marks `2026-12-17-quality-docs-governance` valid
  (frozen older incomplete archives remain untouched).

## Workflow follow-up

- Keep this docs/governance change separate from the P0 `metrics-meter-compile-surface` and
  hub/GUI decomposition work. After archive, the next change that wants to relax a build-budget
  ceiling/target/date must add a new ADR naming the metric in the row; existing ceilings remain
  shrink-only and the file is now the single authority for its current values.
