# ADR 0049 — Baseline-backed build-budget governance

- **Status:** Accepted
- **Date:** 2026-12-17
- **Scope:** `quality/build-budget.tsv`, `cmake/check_build_budget.py`,
  `cmake/measure_build_budget.py`, `docs/agents/quality-gates.md`,
  `docs/agents/architecture-rules.md`, `quality/traceability.tsv`,
  `openspec/specs/quality/definition-of-done/spec.md`
- **Change:** `openspec/changes/quality-docs-governance`
- **Specs:** `quality/definition-of-done`
- **Gates:** `nexigen_build_budget_gate`, `nexigen_build_budget_gate_selftest`,
  `scripts/run-quality-gates.sh`
- **Follows:** ADR 0030, ADR 0048

## Context

`quality/build-budget.tsv` has documented shrink-only semantics: a measured
value above the recorded ceiling fails now, and a value below it fails until the
ceiling is lowered in the same change. `cmake/check_build_budget.py` enforced
only that comparison between the measured tree and the current file. It never
compared the current file with the previous revision and had no per-row
decision-record field, so a ceiling, target or target date could be raised or
deleted silently as long as the current row matched the tree.

That was not hypothetical. `formalize-com-rtti` (ADR 0048) raised the reference
metric `header_ratio` from `1.481` to `1.485` after deleting the obsolete
`tools/nexigen-canview/model/rtti_anchor.cpp` (`567 / 382 = 1.4843`). The
rationale existed only in the archived change design and `CHANGELOG.md`; ADR
0048 did not mention the ratio and the gate would not have stopped the change.

`cmake/check_ratchet.py` already implements the pattern for
`quality/ratchet.tsv`: a strict TSV with an `adr` column validated against
`docs/adr/`, comparison against the baseline loaded from `HEAD` (or
`--baseline`/`--git-ref`) via `git show <ref>:<relative path>`, an absent
baseline treated as empty, and a violation for any relaxation without a named
decision record.

## Decision

Build-budget governance mirrors the ratchet contract:

- `quality/build-budget.tsv` becomes a strict five-column TSV with header
  `# metric<TAB>value<TAB>target<TAB>target_date<TAB>adr`. Every existing row
  keeps its exact value, ceiling, target and date and adds `-` in the `adr`
  column; `incremental_p95_ms` remains report-only with `-`.
- `cmake/check_build_budget.py` parses the current file as five columns. A
  non-`-` `adr` must match `[0-9]{4}-[a-z0-9][a-z0-9-]*\.md`, name an existing
  file under `docs/adr/`, and that file's text must mention the metric. Invalid,
  missing or non-mentioning ADRs are violations naming the metric and file.
- The gate loads the committed baseline unchanged: the file at
  `<git-ref>:quality/build-budget.tsv` (`--git-ref`, default `HEAD`) or the
  path passed to `--baseline` (relative to `--root` when not absolute). An
  absent, unreadable or malformed baseline is treated as an empty baseline, as
  in `check_ratchet.py`, so shallow or fresh repositories do not break while
  current-file errors still fail.
- The baseline parser also accepts legacy four-column rows by treating the
  missing `adr` cell as `-`, so this transition compares cleanly against the
  pre-change `HEAD`.
- For each enforced metric present in both files (`public_headers`,
  `header_ratio`, `json_reach_share`, `json_direct_carriers`,
  `header_closure_over_50`; report-only `incremental_p95_ms` is excluded), a
  ceiling (`value`) or numeric `target` increase beyond the metric's tolerance
  (`1e-3` for `header_ratio`, `1e-9` otherwise), or a target-date removal or
  later date relative to a dated baseline row, fails unless the current row
  names a valid ADR (`adr != "-"`). The violation names the metric and both old
  and new values.
- Existing `enforce_shrink_only` behavior is unchanged: measured values above
  the ceiling fail, stale ceilings above the measured value by more than the
  tolerance fail until lowered in the same change, and expired dated targets
  fail when missed. New metrics absent from the baseline are allowed; removed
  metrics keep failing the existing missing-row checks, and ADR presence is
  validated by the parser.
- `cmake/measure_build_budget.py` writes and reads the five-column schema and
  preserves existing rows, including their `adr` cell, byte-identically.
- `--self-test` covers the five-column schema, legacy four-column baseline
  compatibility, ceiling/target/date relaxation rejection and ADR-backed
  acceptance, missing or non-mentioning ADR rejection, report-only changes,
  explicit/absent baseline loading, malformed rows and the existing fan-in,
  shrink, stale and dated-target cases.

## Rejected alternatives

- **Manual review only.** The practice already failed silently for `header_ratio`:
  a review note in a changelog is not a mechanical guard and the gate accepted
  any raised ceiling.
- **Freeze thresholds in prose or duplicate them in documentation.** A second
  copy drifts; `quality/build-budget.tsv` stays the single authority for current
  values and ceilings.
- **Move build-budget rows into `quality/ratchet.tsv`.** The ratchet grammar is
  percentage floors/targets with per-gate semantics; build-budget metrics are
  mixed counts, ratios and shares with per-metric shrink-only rules and a
  report-only row. Reusing the baseline/ADR pattern without merging the files
  keeps both contracts explicit.

## Consequences

- Every relaxation of a build-budget ceiling, target or target date now needs an
  existing ADR naming the metric, recorded in the row. A shrink-only lowering is
  still simply lowering the row; no ADR is required to tighten.
- The pre-change four-column `HEAD` is accepted as a legacy baseline during the
  transition; the current file must be five columns.
- No threshold or measured value changes: `public_headers 567`,
  `header_ratio 1.485` (measured `1.484`), `json_reach_share 9.3 %` (53 / 567),
  `json_direct_carriers 16`, `header_closure_over_50 6`.
- No C++ source, CMake target/flag, runtime behavior, public API or test
  expectation changes; no new test identifiers are added.

### Verification references

- `python3 cmake/check_build_budget.py --root .` and `--self-test`; CTest
  `nexigen_build_budget_gate` and `nexigen_build_budget_gate_selftest` in an
  existing configured tree.
- `scripts/run-quality-gates.sh`, `python3 cmake/check_architecture_docs.py
  --root .`, `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_ratchet.py --root .` and
  `openspec validate quality-docs-governance --strict`.
