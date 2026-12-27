# Proposal

## Why

Several active documents still carry hand-written, volatile numeric summaries
that no longer match the repository authorities, even though the generated
architecture facts region is green. On clean `HEAD c64bf57e`:

- `docs/agents/quality-gates.md` reports the old traceability state
  `2 898 / 5 736 = 50.52 %`, residual `2 838`, `239` risk floors and old
  module/tier floors, while `quality/ratchet.tsv`, `quality/scenario-map.tsv`
  and `quality/traceability-risk.tsv` record `2 976 / 5 796 = 51.35 %`
  (floor `51.34`, residual `2 820`), `70` ratchet rows and `242` risk rows
  (`critical` 103, `standard` 88, `low` 51). The same page also says `225`
  risk rows / `standard (71)` and `42` header-closure rows instead of `40`.
- `TODO.md`'s parser summary still asks to remove `17` direct carriers and
  quotes a `10.9 %` floor, while `quality/build-budget.tsv` records `6` direct
  carriers and `1.4 %` reach (`7 / 500`).
- The same obsolete traceability narrative (`1 897 / 4 769 = 39.78 %`,
  `206/206` capabilities, residual `2 872`) is duplicated in
  `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md` and `docs/project-overview-rus.md`; editable
  static-depth and coverage snapshots in those overviews are also stale.
- `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` are listed
  as historical in `cmake/docs-drift-allowlist.txt` but have no visible
  historical banner; `initial_spec/` still holds 38 tracked pre-OpenSpec draft
  files (792 KB) with stale references from active docs.

Existing gates cover links, paths, legacy tokens, architecture facts and
generated-region parity, but not hand-maintained numeric prose summaries.
ADR 0122, ADR 0123 and ADR 0124 each updated parts of the same pages and left
other numbers stale, proving the problem recurs. One authoritative generated
summary block plus a fail-closed parity gate is a durable fix.

## What Changes

- **Generated numeric quality summary region.** Add one delimited region
  (`<!-- quality-gates-summary:begin -->` .. `<!-- quality-gates-summary:end -->`)
  to `docs/agents/quality-gates.md` carrying values derived from
  `quality/ratchet.tsv`, `quality/scenario-map.tsv`,
  `quality/traceability-risk.tsv`, `openspec/specs/**/spec.md`,
  `cmake/header-closure-budget.tsv` and `cmake/test-size-budget.tsv`: ratchet
  row count, risk rows/tier counts, global/module/tier traceability floors,
  measured shares, residual, scenario-map rows/unique annotations/headings and
  header-closure/test-size registry row counts. Replace the stale hand-written
  traceability paragraph with this region; correct the risk-registry counts
  (`225 -> 242`, `standard 71 -> 88`) and closure count (`42 -> 40`) and point
  duplicated prose at the region instead of repeating mutable numbers.
- **Numeric summary parity gate and tests.** Add
  `cmake/check_quality_gates_docs.py` (offline, Python stdlib only, read-only
  check mode, deterministic `--write` that rewrites only the region,
  fail-closed diagnostics naming `docs/agents/quality-gates.md:<line>` and
  expected/computed values) and `tests/quality/quality_gates_docs_gate_test.py`
  (fixture trees plus 20 `@scenario` bindings). Wire the gate into
  `cmake/quality_gate_runner.py` (therefore `scripts/run-quality-gates.sh`),
  CI static checks, and `tests/CMakeLists.txt` as
  `nexigen_quality_gates_docs_gate` + `nexigen_quality_gates_docs_gate_selftest`
  in both Python branches with the existing skip-77 fallback; document the gate
  in `docs/agents/quality-gates.md`.
- **Synchronize stale active prose summaries.** Update `TODO.md`'s parser
  block to the current `6` direct carriers / `1.4 %` reach (`7 / 500`) with the
  six current carrier paths and current ceilings while keeping historical wave
  entries frozen. Synchronize the duplicated traceability/static-depth/coverage
  summaries in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md` and `docs/project-overview-rus.md` with current
  authorities or replace repeated detailed numbers with a pointer to the
  canonical generated region; regenerate paired Russian `.doc` artifacts if
  their Markdown source changes.
- **Historical artifacts.** Prepend explicit historical-status banners to
  `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` pointing to
  current authorities (bodies stay frozen as dated audit records); remove
  `initial_spec/` (38 tracked files) from the working tree and update active
  references in `docs/em-deferred.md` and
  `docs/platform-ideas/suite-platform-orchestration/` to record that provenance
  remains in git history. Archival records and `CHANGELOG.md` history are not
  rewritten.
- **Records/traceability.** Add capability `quality/quality-gates-doc-parity`
  (5 requirements, 20 scenarios) and ADR 0125; add the
  `quality/traceability.tsv`/risk row (`standard`, floor `100.0`), scenario-map
  annotations/floors, `expected-facts.tsv` (`capabilities 242 -> 243`,
  `requirements 1901 -> 1906`, `scenarios 5796 -> 5816`, `adrs 123 -> 124`,
  `archived_changes 415 -> 416`), CHANGELOG entry and docs index updates.
- No production C++/headers/API/schema/platform-contract change; no new module,
  target, CLI, public header or source unit; no coverage/ratchet floor lowered.

## Capabilities

### New Capabilities

- `quality/quality-gates-doc-parity`: generated numeric quality summary region,
  fail-closed parity gate and fixture coverage, synchronized active prose
  summaries, historical audit banners and `initial_spec/` retirement, and final
  traceability/verification.

### Modified Capabilities

- None.

## Impact

- **Performance/latency/memory:** no production/hot-path change; the new gate
  is a compiler-free Python script that parses small tracked TSVs/spec headings
  and one Markdown region (linear, offline, no build/network), adding a short
  static-gate step only.
- **Code/APIs/contracts:** no `include/`, `src/`, `tools/`, schema, platform
  contract, public header or config API change; `source_cpp` stays 275, headers
  553 (500 public + 53 detail), modules 19, CLI 23.
- **Documentation/tooling:** edits to `docs/agents/quality-gates.md`,
  `TODO.md`, `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md`, historical
  banners in two analysis docs, removal of `initial_spec/`, ADR 0125/README,
  CHANGELOG; new gate script, new Python fixture test, CTest registration,
  quality-gate runner manifest and CI static-check step.
- **Gates/tests:** `openspec validate sync-stale-docs --strict`; new gate and
  its fixture test (20 scenarios/floor `100.0`); full static quality gates,
  docs links/spec consistency/architecture facts; sequential Debug/Release/
  TSan/ASan (COM/COM-free) build/test matrix and both coverage tiers remain
  green with no floor/ceiling lowered.
