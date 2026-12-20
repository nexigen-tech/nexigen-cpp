# Tasks

Spec-cleanup and documentation only: no production edits, no test/annotation
changes, no behavior/API changes, no new compiled targets, no generator or
ratchet changes. Keep all 4 350 scenario heading occurrences, 1 525
requirements and 198 capabilities unchanged.

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD be5b3b7` (2026-12-21, after
  `test-cycle-performance` / ADR 0068): 19 modules, 620 headers (567 public +
  53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 525
  requirements, 4 350 scenarios, 67 ADRs, 347 archived changes; this change is
  the only active one. `quality/scenario-map.tsv` has 433 data rows / 433
  unique annotations (9.95 %, residual 3 917); `quality/ratchet.tsv` has 61
  gates accepted (global 9.95, app 40.82, com 37.05, exec 20.26, core 8.63,
  canopen 8.10, hw 7.29, synchro 100.0). Run a duplicate-heading scan over
  `openspec/specs/**/spec.md` and record exactly 12 duplicate names across 7
  capabilities. Stop if the tree has overlapping dirty files or another active
  change.

## 1. Rename the 12 duplicate scenario headings

Apply heading-only edits directly to the seven main spec files (requirement
prose and WHEN/THEN steps stay byte-identical; `.openspec.yaml` is
`skip_specs: true` because OpenSpec 1.14.3 has no scenario-rename delta and
rejects a renamed scenario in MODIFIED as a dropped scenario).

- [x] 1.1 In `openspec/specs/sm/manifest/spec.md`, under `LSM manifest
  validation`, rename the second `Existing manifest remains valid` to
  `Manifest without state machines passes LSM validation`; keep the first
  occurrence under `SM manifest carries lightweight state machines` unchanged.
- [x] 1.2 In `openspec/specs/tracing/examples/spec.md`, under `Perfetto Chrome
  trace example`, rename the second `The example is self-contained` to
  `Perfetto example is self-contained`; keep the first occurrence under
  `Nested and cross-thread spans example` unchanged.
- [x] 1.3 In `openspec/specs/app/compile-surface/spec.md`:
  - under `The TelemetryCore header is a budgeted declaration surface`, rename
    `The header carries no runtime body` to `The TelemetryCore header carries
    no runtime body`;
  - under `Built-in TelemetryCore policies are instantiated by the library`,
    rename `Built-in policies link without consumer instantiation` to
    `Built-in TelemetryCore policies link without consumer instantiation` and
    `All four built-in policies are covered` to `All four TelemetryCore
    built-in policies are covered`.
  Keep the first occurrences in `The application header declares the facade
  and does not define the runtime` and `The library instantiates the built-in
  policies` unchanged.
- [x] 1.4 In `openspec/specs/logging/config-json/spec.md`, under `Log daemon
  configuration JSON is strict`, rename the second `Malformed scalar rejects
  the document` to `Malformed daemon scalar rejects the document`; keep the
  first occurrence under `Logger configuration JSON rejects malformed
  documents` unchanged.
- [x] 1.5 In `openspec/specs/hw/can/viewer-session/spec.md`:
  - under `Export is asynchronous and atomic`, rename `Cancel` to `Export
    cancellation removes the partial file`;
  - under `Session vocabulary is diagnosable and serializable`, rename `Frame
    record` to `Frame record round-trips` and `Gap record` to `Gap record
    round-trips`.
  Keep the first occurrences under `Import is bounded and fault-tolerant` and
  `Records are typed` unchanged.
- [x] 1.6 In `openspec/specs/canopen/core/spec.md`, under `A passive monitor
  advances protocol state in frame order`, rename the second `Interleaved
  nodes` to `Monitor advances interleaved nodes independently`; keep the first
  occurrence under `SDO frames decode and segmented transfers assemble`
  unchanged.
- [x] 1.7 In `openspec/specs/diagnostics/examples/spec.md`, under
  `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test`,
  rename `Example runs to exit zero` to `Histogram example runs to exit zero`
  and `Example seeds its own data and needs no harness` to `Histogram example
  seeds its own data and needs no harness`; keep the first occurrences under
  `ex_stopwatch is buildable, runnable, and a CTest smoke test` unchanged.
- [x] 1.8 Verify the specs and duplicate scan:
  - `openspec validate disambiguate-remaining-scenario-headings --strict`
    passes (`skip_specs` accepted);
  - `openspec/specs/**/spec.md` has **0 duplicate scenario headings** within
    any capability (all 4 350 `(capability, scenario)` keys unique);
  - total capabilities 198, requirements 1 525, scenarios 4 350 unchanged;
  - no `@scenario` annotation in `tests/` references an old renamed heading
    (none did before), and `python3 cmake/gen_scenario_map.py --root . --check`
    still reports 433 bound / 9.95 % with all scopes within floors; no change
    to `quality/scenario-map.tsv` data rows or `quality/ratchet.tsv`.

## 2. Documentation and changelog

- [x] 2.1 Update the scenario-binding section of
  `docs/agents/quality-gates.md`: note that the remaining duplicate headings
  in other capabilities were disambiguated and all 4 350 scenario headings now
  have unique `(capability, scenario)` keys; map remains 433 rows / 9.95 %,
  residual 3 917, floors unchanged. Keep existing wave-2/ADR 0067 wording.
- [x] 2.2 Add `## Unreleased — disambiguate-remaining-scenario-headings` to
  `CHANGELOG.md` recording the 12 renames (7 capabilities), the unique-key
  result, unchanged map/ratchet/facts, and verification. Do not add an ADR
  (no threshold, budget or decision-policy change; ADR 0067 records the
  duplicate-heading policy decision).

## 3. Verification and archive

- [x] 3.1 Run final static gates sequentially: `python3
  cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `scripts/run-quality-gates.sh`, `openspec validate
  disambiguate-remaining-scenario-headings --strict`, and `openspec validate
  --archived --strict` (347 passed / 0 failed before this change is archived).
- [x] 3.2 Confirm `git diff --name-status` contains only the seven spec files,
  `docs/agents/quality-gates.md`, `CHANGELOG.md` and this change's artifacts
  (no C++/test/CMake/ratchet/map changes). Because no C++ changes are expected,
  do not run heavy coverage/matrix; if any C++/test/CMake file appears
  unexpectedly, stop and run the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` (Debug/Release/TSan/ASan COM and
  COM-free) before proceeding.
- [x] 3.3 Run `graphify update .`, archive the change, run `python3
  cmake/check_architecture_docs.py --root . --write` twice (second clean) and
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 525, scenarios 4 350, ADRs 67 unchanged;
  archived changes 347 → 348. Run `--check-change-facts` on the archived
  change. Confirm `openspec list` empty and `git status` clean after commit.

## Workflow follow-up

- All 4 350 scenario headings now have unique `(capability, scenario)` keys.
  Next traceability waves can bind `logging`, `metrics`, `hw/can/viewer`,
  `exec/app-suite`, `chrono`, `tracing`, `recorder`, `sm`, `phm`, `hub` and
  `quality` capabilities without further heading cleanup. If a future spec
  introduces a duplicate heading, the scenario-map gate still counts all
  occurrences and the one-canonical-annotation rule will surface it; consider
  a separate hardening change to reject duplicate headings mechanically if
  desired.

**Post-archive amendment:** later tree totals after `quick-hygiene-closeout-wave2` are `scenarios` 4 351 and `archived_changes` 349; see [amendment.md](amendment.md).
