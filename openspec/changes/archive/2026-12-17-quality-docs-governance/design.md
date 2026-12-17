# Design

## Context

See `proposal.md` — Why. Facts at the start of this change (2026-12-17, clean tree at
`91cc6c9`):

- Current facts from `check_architecture_docs.py --root . --show-facts`: 19 modules, 616
  headers (`567` public + `49` detail), 247 `src/` `.cpp`, capabilities `196`, requirements
  `1502`, scenarios `4282`, ADRs `47`, archived_changes `315`.
- `quality/build-budget.tsv` currently has header `# metric\tvalue\ttarget\ttarget_date` and
  rows `public_headers 567 - -`, `header_ratio 1.485 - -`,
  `json_reach_share 9.3 10.9 -`, `json_direct_carriers 16 16 -`,
  `header_closure_over_50 6 6 2027-03-31`, `incremental_p95_ms 1523.9 - -`.
  `check_build_budget.py` enforces the five rows via `enforce_shrink_only` and report-only
  `incremental_p95_ms`; the self-test currently uses four-column fixtures and no baseline.
  `measure_build_budget.py` has `HEADER = "# metric\tvalue\ttarget\ttarget_date"` and writes
  `incremental_p95_ms\t{p95:.1f}\t-\t-`.
- `cmake/check_ratchet.py` is the precedent for governance: baseline loaded from
  `git show <ref>:<relative file>` with `--baseline PATH`/`--git-ref REF` (default `HEAD`);
  strict row `adr` validation (file under `docs/adr/`, text mentions the gate); violations
  name gate/scope and both values; itself tested via embedded `--self-test`.
- `quality/build-budget.tsv` was changed by `formalize-com-rtti` (`91cc6c9`): `header_ratio`
  ceiling moved `1.481 -> 1.485` after deleting `tools/nexigen-canview/model/rtti_anchor.cpp`
  (`567 / 382 = 1.4843`); rationale appears only in the archived change design and
  `CHANGELOG.md`, and ADR 0048's text does not mention the ratio change. The current gate
  passes because it compares measured `1.484` with current ceiling `1.485`, but would also
  accept any raised ceiling.
- Stale documentation targets:
  - `docs/agents/quality-gates.md` lines 612-645: "Five numbers ... Four are shrink-only",
    `Today 10.2 % (58 / 567)`, `Today 17`, `Today 11`; current values are `9.3 % (53/567)`,
    `16`, `6`, five enforced rows + report-only `incremental_p95_ms`.
  - `openspec/specs/packaging/spec.md` lines 13-31: only two support headers
    (`application_impl.hpp`, `application_impl_definitions.hpp`) are allowed, with no COM-mode
    split; ADR 0047 and `openspec/specs/app/compile-surface/spec.md` require the eight
    documented headers from ADR 0042/0046/0047 (COM-free both modes:
    `telemetry_core_impl.hpp`, `policies_impl.hpp`; COM-only:
    `application_impl.hpp`, `application_impl_definitions.hpp`, `application_impl_state.hpp`,
    `application_instruments_definitions.hpp`, `application_supervision.hpp`,
    `iceoryx2_policy_impl.hpp`).
  - Active RTTI drift: `docs/tracing-guide.md` (`exceptions and RTTI disabled`),
    `docs/tracing-guide-rus.md` (`сборка ... с отключёнными исключениями и RTTI`),
    `docs/metrics-deep-dive.md` / `-rus.md` (`built with exceptions and RTTI disabled`;
    `-fno-exceptions, -fno-rtti`), `docs/articles/platform.md` and `docs/articles/core.md`
    (global `-fno-exceptions -fno-rtti`; "cold-path RTTI only in `com`"), and
    `docs/articles/com.md` ("locally enables RTTI while rest uses `-fno-rtti`"). They
    contradict ADR 0048's COM-wide `-frtti` rule, though module design remains RTTI-free.
- `benchmarks/recorder/CMakeLists.txt` currently has `mcap_bench_exceptions` interface target
  with `-fexceptions`, linked after `nexigen_options` on `nexigen_mcap_bench_impl`; MCAP's
  writer contains explicit `throw`, so the compile itself fails if `-fno-exceptions` ends up
  last. It is an opt-in storage-benchmark escape only; production targets do not link it.
- No concurrent/atomic code, memory-layout or runtime behavior is involved.

## Goals / Non-Goals

**Goals:**

- Correct all active documentation/spec drift listed above (quality-gates Build budget values
  and governance text, packaging spec support-header set/mode split, active RTTI guides/articles
  to ADR 0048 wording); leave dated historical analyses untouched.
- Enforce build-budget shrink-only governance mechanically: five-column budget schema with
  `adr` cell, baseline comparison from `HEAD`/`--baseline`/`--git-ref`, validated ADR-backed
  relaxation of ceilings/targets/target dates, legacy four-column baseline compatibility,
  unchanged current thresholds/measurements and existing stale/dated-target checks.
- Document the opt-in MCAP exception contract explicitly (quality-gates note) and keep the
  build-enforced behavior unchanged.
- Keep the change docs/spec/tooling-only, update changelog/spec deltas/facts, and verify all
  affected gates/selftests and strict OpenSpec validation.

**Non-Goals:**

- No change to `include/`, `src/`, CMake build flags/targets (including benchmarks), test C++
  sources, public surface, modules, ranks, edges or runtime behavior; no new test identifiers
  or full product rebuild/matrix requirement (no compiled inputs change).
- Do not alter any current `quality/build-budget.tsv` value/ceiling/target/measurement (only add
  the `adr` column with `-`); do not retroactively rewrite ADR 0048 or the frozen
  `formalize-com-rtti` archive.
- Do not rewrite dated historical reports (`docs/code-analysis-2026-11-03.md`,
  `docs/project-analysis.md`) or module prose meaning "this module's design uses no RTTI"
  (e.g. metrics/chrono type erasure) beyond clarifying global build-mode sentences.
- Do not split `nexigen_options` into new language-mode targets or redesign the MCAP benchmark
  in this change; documenting the existing build-enforced contract is sufficient here.

## Decisions

### D1. Build-budget governance schema and baseline comparison

- `quality/build-budget.tsv` becomes a strict five-column TSV with header
  `# metric\tvalue\ttarget\ttarget_date\tadr`. All existing rows keep their exact values and add
  `-` in the `adr` column; `incremental_p95_ms` is report-only and keeps `-`.
- `cmake/check_build_budget.py`:
  - Current-file parser requires the five-column header/rows (`metric`, numeric-or-`-` `value`,
    numeric-or-`-` `target`, `-`/ISO `target_date`, `adr` = `-` or `docs/adr/` filename matching
    `[0-9]{4}-[a-z0-9][a-z0-9-]*\.md`). A non-`-` `adr` must exist under `docs/adr/` and its
    text must mention the metric (same `_mention(metric, text)` check as `check_ratchet.py`);
    invalid/missing/non-mentioning ADR is a budget violation naming the metric and file.
  - Baseline loading mirrors `check_ratchet.py`: `--baseline PATH` (relative to root if not
    absolute) or `--git-ref REF` (default `HEAD`) reading `git -C <root> show
    <ref>:<relative-budget-path>`; an absent/unreadable/missing baseline yields an empty
    baseline (so shallow/fresh repos do not break), while current-file errors still fail. The
    baseline parser additionally accepts legacy four-column rows by treating the missing fifth
    cell as `adr="-"`, so comparing against the pre-change `HEAD` works during this transition.
  - New `compare_baseline(current, baseline, root)` checks each enforced metric present in both
    files (`public_headers`, `header_ratio`, `json_reach_share`, `json_direct_carriers`,
    `header_closure_over_50`; skip report-only `incremental_p95_ms`):
    * `value` (ceiling) increased beyond the metric's rounding tolerance (`1e-9`, or `1e-3`
      for `header_ratio` as in `enforce_shrink_only`), or
    * numeric `target` increased beyond tolerance, or
    * baseline `target_date` is a date and current is `-` or a later date,
    requires current row `adr != "-"`; otherwise error:
    `budget: <metric>: <field> relaxed from <old> to <new> without an ADR` (naming both values;
    for date field include both dates, with `removed` when current is `-`).
    New metrics absent from baseline are allowed; a metric removed from current still fails the
    existing missing-row checks. ADR presence is validated by the parser rule; a row with a
    valid ADR that mentions the metric allows relaxation.
  - Existing `enforce_shrink_only` behavior is unchanged: current measured value above recorded
    ceiling fails; below ceiling by more than tolerance fails until ceiling lowered in same
    change; target date expiry + missed target fails. In other words shrink/stale checks stay
    against the current file, while the new baseline check prevents relaxing the file itself
    without a decision record.
  - `--self-test` expands to cover: five-column clean fixture; legacy four-column baseline
    compatibility; ceiling increase without ADR rejected (metric and both values named); valid
    ADR-backed ceiling increase accepted; missing ADR file / ADR not mentioning metric rejected;
    target increase and target-date removal/extension rejected without ADR and accepted with
    ADR; report-only `incremental_p95_ms` change not treated as a relaxation; explicit
    `--baseline` loading and absent baseline path; all existing fan-in/shrink/stale/dated-target
    fixtures still pass.
- `cmake/measure_build_budget.py`: update `HEADER` to five columns; when replacing/adding the
  `incremental_p95_ms` row write `incremental_p95_ms\t{p95:.1f}\t-\t-\t-`; when preserving
  existing rows leave untouched rows byte-identical (including any `adr` cell), preserving the
  current file contract.

### D2. Synchronize active docs/specs and document the MCAP benchmark exception

- `docs/agents/quality-gates.md` Build budget section:
  - replace stale measurement numbers with current values/authority: `public_headers 567`,
    `header_ratio` ceiling `1.485` (measured `1.484` = 567 / 382 cpp; reference metric, reason
    for 1.481 -> 1.485 history now governed by ADR 0049), `json_reach_share` **9.3 %**
    (53 / 567) with `10.9 %` target, `json_direct_carriers` **16** with 16 target,
    `header_closure_over_50` **6** with ceiling 6 and target 13 dated 2027-03-31; explicitly
    state that `quality/build-budget.tsv` is the authority and the gate prints current
    measured values;
  - correct row count wording: five enforced rows (`public_headers`, `header_ratio`,
    `json_reach_share`, `json_direct_carriers`, `header_closure_over_50`) plus report-only
    `incremental_p95_ms`;
  - document the new five-column `adr` schema, `--baseline`/`--git-ref` (`HEAD` default),
    ADR-backed relaxation rule, legacy four-column baseline compatibility, and ADR 0049 link;
  - add a short note that the opt-in MCAP storage-benchmark adapter is the sole exception
    re-enabled after `nexigen_options` and its ordering is compile-enforced by MCAP's explicit
    `throw`; production targets never inherit `-fexceptions`.
- `docs/agents/architecture-rules.md`: extend rule 7.3 (or adjacent row) to state build-budget
  ceiling/target/target-date relaxations require an ADR naming the metric and are checked
  against the committed baseline by `check_build_budget.py` (ADR 0049); add a 2026-12-17
  refinement-log entry recording this change.
- `docs/agents/quality-gates.md` table row for Build budget: scope includes baseline/ADR
  governance (optional wording update; keep script/test references accurate).
- `docs/tracing-guide.md`, `docs/tracing-guide-rus.md`, `docs/metrics-deep-dive.md`,
  `docs/metrics-deep-dive-rus.md`, `docs/articles/platform.md`, `docs/articles/com.md`,
  `docs/articles/core.md`: change only the global build-policy sentences to match ADR 0048:
  `-fno-exceptions` always; COM-free `-fno-rtti`; COM-on `-frtti` for every TU; production
  code is RTTI-construct-free and enforced by `cmake/check_rtti_policy.py` (tests may opt in
  only for ABI pins). Keep module-design statements about type erasure / no RTTI usage (they
  remain true) and leave dated historical analyses untouched.
- `openspec/specs/packaging/spec.md`: via the change delta, update the
  `Installable header and library tree` requirement and its `Detail headers are not installed`
  scenario to name all eight documented support headers with the COM mode split (two COM-free
  in both modes, six COM-only; all eight excluded from public `FILE_SET HEADERS`). Do not
  duplicate the `app/compile-surface` requirement; keep the packaging requirement concise.
- `quality/definition-of-done` delta: add one requirement for baseline/ADR build-budget
  governance with three scenarios (silent ceiling/target/date relaxation rejected; valid
  ADR-backed relaxation accepted; shrink/stale/dated-target checks remain). Update the
  `quality/traceability.tsv` notes for `quality/definition-of-done`/`quality/header-cost`
  naming ADR 0049 baseline governance without adding new test identifiers (the existing
  `nexigen_build_budget_gate` and `nexigen_build_budget_gate_selftest` cover it).

### D3. Verification, facts and archive

- Because no C++/CMake/compiled test source changes, no full eight-cell product matrix is
  required; run the affected gates and selftests (`check_build_budget.py --root .` and
  `--self-test`, CTest `nexigen_build_budget_gate`/selftest in an existing tree if available,
  `scripts/run-quality-gates.sh`, architecture-docs, traceability, vocabulary, ratchet,
  OpenSpec strict) and doc greps verifying stale strings are gone and active RTTI wording
  matches ADR 0048. If any CMake/test source is accidentally touched, stop and run the
  required matrix instead.
- Facts after archive: add 1 requirement + 3 scenarios for build-budget governance in
  `quality/definition-of-done` (the packaging requirement/scenario texts are modified without
  changing counts), add ADR 0049, add the archive directory: expect `requirements 1502 -> 1503`,
  `scenarios 4282 -> 4285`, `adrs 47 -> 48`, `archived_changes 315 -> 316`; headers
  (`616`/`567`/`49`), modules `19`, source_cpp `247`, targets/edges unchanged. Run
  `check_architecture_docs.py --root . --write`, verify only facts cells diff, second `--write`
  clean, check mode green; `openspec validate --archived` shows `quality-docs-governance` valid
  (frozen older incomplete archives untouched).

## Risks / Trade-offs

- **Baseline compatibility:** The pre-change `HEAD` has a four-column `quality/build-budget.tsv`;
  strict five-column baseline parsing would make the gate see an invalid baseline. → Accept
  legacy four-column baseline rows as `adr="-"` (current file must be five columns), test it in
  `--self-test`, and keep absent baseline treated as empty like `check_ratchet.py`.
- **Gate accidentally relaxes current checks or changes thresholds:** Adding baseline compare
  could hide stale/ceiling violations or modify values. → Keep `enforce_shrink_only` unchanged,
  compare baseline only for relaxations, keep current row values/measurements identical and
  assert the exact current gate output (`567`, `1.485`, `9.3 %`, `16`, `6`) in verification.
- **ADR validation edge cases:** `adr` cells with wrong pattern/missing file/text not mentioning
  metric must fail; valid ADR-backed relaxations must pass. → Mirror `check_ratchet.py` filename
  grammar and mention check; test all four cases.
- **Docs wording regressions:** Broad replacing "no RTTI" could corrupt module-design statements
  or historical analyses. → Surgical edits only to listed active global-policy sentences; leave
  historical docs explicitly out of scope and grep both stale strings and ADR 0048 wording.
- **Archive facts drift:** Counts depend on requirement/scenario/ADR/archive state. → Use
  `--write` after archive, verify only expected cells changed, and validate `--write`/check
  idempotence.

## Verification

- `python3 cmake/check_build_budget.py --root .` passes with existing values `567` /
  `1.484` (ceiling `1.485`) / `9.3 %` / `16` / `6`; `--self-test` passes all existing and new
  governance fixtures; `nexigen_build_budget_gate` and `nexigen_build_budget_gate_selftest`
  pass in an existing configured tree.
- `python3 cmake/measure_build_budget.py` schema check: header/writer five-column constants
  match `quality/build-budget.tsv` and would preserve `adr` cells; no measurement value is
  edited by this change.
- `openspec validate quality-docs-governance --strict`; `scripts/run-quality-gates.sh`,
  `check_architecture_docs.py --root .`, `check_traceability.py --root .`,
  `check_vocabulary.py --root .`, `check_ratchet.py --root .` are green.
- Doc greps: `docs/agents/quality-gates.md` no longer contains `Today 10.2`, `Today 17`,
  `Today 11`; packaging spec main file after archive names all eight support headers and the
  COM-free/COM-only split; active RTTI guides/articles no longer claim a globally RTTI-disabled
  build or com-local-only exception; historical analyses unchanged.
- After archive: `check_architecture_docs.py --root . --write` changes only expected facts
  (`requirements 1502 -> 1503`, `scenarios 4282 -> 4285`, `adrs 47 -> 48`,
  `archived_changes 315 -> 316`), second `--write` clean, check mode green; `git diff
  --name-status` contains only planned docs/spec/tooling/evidence files, no `include/`, `src/`,
  CMake target or test source changes.
