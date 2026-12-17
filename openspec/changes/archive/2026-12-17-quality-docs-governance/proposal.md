# Proposal

## Why

Two kinds of trust debt remain after the recent architecture/quality changes (`91cc6c9`):

1. **Documentation and specification drift in active sources.**
   - `docs/agents/quality-gates.md` (Build budget) still says `json_reach_share` is
     `10.2 % (58 / 567)`, `json_direct_carriers` is `17`, `header_closure_over_50` is `11`, and
     describes "Five numbers ... Four are shrink-only". The current `quality/build-budget.tsv`
     and gate output are `567` public headers, ratio `1.485` ceiling (`1.484` measured,
     567 / 382 cpp), JSON reach **9.3 % (53 / 567)**, direct carriers **16**, closure **6**
     (five enforced rows plus the report-only `incremental_p95_ms` row).
   - `openspec/specs/packaging/spec.md` still states that only two `app/detail/`
     definitions-support headers (`application_impl.hpp`, `application_impl_definitions.hpp`)
     are installed, while ADR 0047 and `openspec/specs/app/compile-surface/spec.md` define the
     eight documented support headers (two COM-free installed in both COM modes; six COM-only).
   - Several active guides/articles (`docs/tracing-guide*.md`,
     `docs/metrics-deep-dive*.md`, `docs/articles/{platform,com,core}.md`) still describe a
     globally RTTI-disabled build or "only `com` locally enables RTTI", contradicting ADR 0048's
     build-mode-wide COM `-frtti` policy. Dated historical analyses are explicitly not touched.

2. **A documented governance gap in the build budget.**
   `cmake/check_build_budget.py` says every enforced budget row is shrink-only, but it only
   compares the measured value with the ceiling in the current file; it does not compare the
   file with the previous revision and has no per-row ADR field. A ceiling can therefore be
   raised silently. `formalize-com-rtti` did exactly that for the reference metric
   `header_ratio` (`1.481 -> 1.485`, after deleting the obsolete `rtti_anchor.cpp`); the
   rationale is recorded in the archived change design and `CHANGELOG.md`, but the gate itself
   would not have stopped it and ADR 0048 does not mention it. `cmake/check_ratchet.py` already
   implements the desired pattern for `quality/ratchet.tsv`: baseline from `HEAD` (or
   `--baseline`/`--git-ref`), an `adr` column validated against `docs/adr/`, and a failure for
   any relaxation without a named decision record. `quality/build-budget.tsv` and
   `cmake/measure_build_budget.py` still use the old four-column schema.

The opt-in MCAP storage-benchmark adapter (`benchmarks/recorder/CMakeLists.txt`) keeps a
documented `-fexceptions` escape after `nexigen_options`; its ordering is already build-enforced
(the MCAP writer's explicit `throw` fails to compile if `-fno-exceptions` ends up last), but the
contract is not documented in the quality-gates page. This change records that contract as an
explicit exception instead of quietly relying on link order.

## What Changes

- **Synchronize active documentation and specs.**
  - Rewrite the Build budget section of `docs/agents/quality-gates.md` to state the actual
    current measurements/ceilings, the real row count (five enforced rows + report-only
    `incremental_p95_ms`), the reference nature of `header_ratio`, the new per-row `adr`
    governance, baseline CLI flags, and the `header_ratio` history; remove the stale
    `10.2 % / 17 / 11` claims. Add a short note documenting the opt-in MCAP benchmark exception
    contract (isolated object target with `-fexceptions` re-enabled after `nexigen_options`; a
    regression fails the MCAP compile) and that production targets never see it.
  - Update active RTTI wording in `docs/tracing-guide.md`, `docs/tracing-guide-rus.md`,
    `docs/metrics-deep-dive.md`, `docs/metrics-deep-dive-rus.md`,
    `docs/articles/platform.md`, `docs/articles/com.md` and `docs/articles/core.md` to match
    ADR 0048: `-fno-exceptions` always; COM-free `-fno-rtti`; COM-on `-frtti` for every TU;
    production code is RTTI-construct-free and gate-checked; tests may opt in only for ABI
    pins. Leave dated historical analyses (`docs/code-analysis-2026-11-03.md`,
    `docs/project-analysis.md`, ADR context snapshots) untouched.
  - Update the `packaging` spec requirement and detail-install scenario via a delta to name the
    eight documented definitions-support headers and the COM-free/COM-only split (matching ADR
    0047 and `app/compile-surface`).
- **Add baseline-backed build-budget governance.**
  - New ADR `docs/adr/0049-build-budget-governance.md` records the decision: add a per-row
    `adr` column to `quality/build-budget.tsv`, compare every enforced row against the
    committed baseline (`HEAD` by default, or `--baseline`/`--git-ref`, using
    `git show <ref>:<relative budget path>`), and reject any ceiling increase, target increase,
    target-date removal or target-date extension unless the row names an existing
    `docs/adr/` record that mentions the metric. Shrink-only/stale-ceiling and dated-target
    checks remain unchanged; the report-only `incremental_p95_ms` row is excluded from
    relaxation checks. Legacy four-column baselines are accepted as `adr="-"` during the
    transition.
  - Change `quality/build-budget.tsv` to the five-column header
    `# metric\tvalue\ttarget\ttarget_date\tadr`; add `-` to all current rows without changing
    any threshold/measurement. Update `cmake/measure_build_budget.py` to read/write five-column
    rows and preserve the existing `adr` cell of `incremental_p95_ms`.
  - Extend `cmake/check_build_budget.py` with `--baseline PATH` and `--git-ref REF` (default
    `HEAD`), legacy four-column baseline compatibility, ADR file/mention validation for
    non-`-` rows, baseline relaxation checks, and expanded `--self-test` fixtures covering
    silent ceiling/target/date relaxation rejection, valid ADR acceptance, missing/wrong ADR
    rejection, legacy baseline compatibility, report-only exception, and existing
    shrink/stale/dated-target behavior. Keep the existing CLI default behavior and exit codes.
  - Update `docs/agents/architecture-rules.md` rule 7.3/refinement log and the
    `quality/definition-of-done` spec delta with the build-budget baseline/ADR contract;
    update `quality/traceability.tsv` notes to name the build-budget governance without adding
    new test identifiers.
- **Verify and refresh facts.** Because this is a documentation, spec and Python/TSV gate
  change with no C++/CMake/runtime product edits, run the affected gates and selftests locally
  (including the real `nexigen_build_budget_gate` and its selftest), run the static ladder,
  validate OpenSpec strict, update `CHANGELOG.md`, and archive. After archive refresh generated
  facts: new requirement +1 (`1502 -> 1503`), scenarios +3 (`4282 -> 4285`), ADR 0049
  (`adrs 47 -> 48`), archived change `+1` (`315 -> 316`); headers/modules/edges/targets and
  `source_cpp` unchanged. The `packaging` delta modifies existing requirement/scenario text, so
  its counts do not change.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: `quality/build-budget.tsv` carries a per-row ADR field and is
  compared with the committed baseline; relaxing a ceiling/target or removing/extending a
  target date requires an existing ADR naming the metric, while shrink-only/stale and dated
  target enforcement continues.
- `packaging`: the installable detail-header exception is the eight documented definitions-
  support headers (two COM-free in both modes, six COM-only), matching ADR 0047 and
  `app/compile-surface`.

## Impact

- **Files:** new `docs/adr/0049-build-budget-governance.md`; modified
  `quality/build-budget.tsv`, `cmake/check_build_budget.py`, `cmake/measure_build_budget.py`,
  `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`, `docs/tracing-guide.md`,
  `docs/tracing-guide-rus.md`, `docs/metrics-deep-dive.md`, `docs/metrics-deep-dive-rus.md`,
  `docs/articles/platform.md`, `docs/articles/com.md`, `docs/articles/core.md`,
  `quality/traceability.tsv`, `openspec/specs/packaging/spec.md` (via archive),
  `openspec/specs/quality/definition-of-done/spec.md` (via archive), `CHANGELOG.md` and the
  generated facts regions. No `include/`, `src/`, CMake target, test source, public surface or
  module/rank/edge changes.
- **Gates:** `cmake/check_build_budget.py --root .` (now baseline-aware),
  `check_build_budget.py --self-test`, CTest `nexigen_build_budget_gate` /
  `nexigen_build_budget_gate_selftest`, `scripts/run-quality-gates.sh`,
  `check_architecture_docs.py --root .`, `check_traceability.py`, `check_vocabulary.py`,
  `check_ratchet.py`, `openspec validate quality-docs-governance --strict`, plus doc greps for
  stale build-budget numbers/RTTI wording.
- **Performance / latency / memory / APIs:** none. No compiled code, CMake build flags,
  runtime behavior, serialization, installed header/archive or allocation path changes; the
  change alters only documentation/spec text, quality metadata and Python gate/measurement
  tooling.
- **Risk:** baseline loading must not break on the old four-column file at `HEAD` during this
  very transition or in shallow/absent-git fixtures (legacy parsing + absent baseline treated
  as empty, matching `check_ratchet.py`); all existing budget validation tests and the real
  tree gate (`567`, ratio `1.485`, `9.3 %`, `16`, `6`) must stay green; avoid editing dated
  historical analyses and avoid changing any current threshold/measurement value.
