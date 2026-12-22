# Tasks

Documentation, specifications, quality-tooling and tests only: no production
`include/`/`src/`/`tools/`/`examples/*.cpp`/`benchmarks/` changes, no CMake
target or build-option changes, no threshold/floor/ratchet/coverage/budget
changes, no requirement or scenario removal/renaming/splitting (only three new
scenarios in the `quality/architecture-facts` delta), and no semantic rewrite
of requirement obligations. Heavy builds/tests/coverage/matrix, if any C++
change unexpectedly appears, must run sequentially with `-j 64`; never run two
heavy jobs concurrently (AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm the clean baseline: 19 modules, 608 headers (556 public + 52
  detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 531
  requirements, 4 371 scenarios, 79 ADRs, 363 archived changes; scenario map
  1 057 / 4 371 = 24.18 % (floor 23.92, residual 3 314); 64 ratchet gates;
  `openspec list` empty; `git status` clean. Confirm
  `openspec validate --specs --strict` reports 139 passed / 59 failed with 93
  long-requirement warnings across 49 files and 12 placeholder-Purpose
  warnings. Stop if another active change or overlapping dirty files exist.
- [x] 0.2 Record the docs audit before editing:
  - `docs/project-overview-rus.md`: traceability `1 042 / 4 356 = 23.92 %`,
    stale closures `98/36/87/76/85`, `iceoryx2_logger.hpp` 64, static-depth 24
    `check_*.py`, duplicated wave history in §7/§9;
  - `docs/project-brief.md`: traceability `1 042 / 4 356`, `10 / 567`,
    `header_closure_over_50` 3, closures `98/36/87/76/85`, `iceoryx2_logger.hpp`
    64, CTest `~57`;
  - `docs/project-overview.md`: CTest 57, pre-change traceability/compile-wave
    notes;
  - `docs/architecture.md`: wave ladders and stale closures in app/synchro/exec/
    hw sections, static-depth 24 `check_*.py`, coverage/compile wave history in
    §11;
  - `docs/agents/quality-gates.md`: duplicated wave ladders in Scenario binding,
    Header closure, Build budget, Sampled header cost, Coverage, Mutation and
    Accepted residual floors;
  - `docs/adr/` has 79 `Accepted` ADRs and no `README.md`.
- [x] 0.3 Capture the current generated-facts baseline with
  `python3 cmake/check_architecture_docs.py --root . --show-facts` and confirm
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts
  openspec/changes/docs-truth-and-adr-index` reports `before` matching and
  expected `after` values (requirements 1 532, scenarios 4 374, ADRs 80,
  archived changes 364). Do not edit `quality/scenario-map.tsv` yet.

## 1. Specification normalization (editorial only)

Apply body tightening and Purpose edits to the main specs first (early-sync),
then record identical MODIFIED delta blocks under this change so both
`openspec validate --specs --strict` and the local hygiene gate stay green
before archive. Keep every `### Requirement:` and `#### Scenario:` heading
byte-identical; preserve all `SHALL`/`SHALL NOT`/`MUST` obligations and
normative identifiers; no requirement/scenario count changes in this section.

- [x] 1.1 Use the OpenSpec-equivalent extractor (non-fenced requirement body
  lines before the first header, skipping blank lines; skip `**Metadata**:`
  lines when other body text exists; join with `\n`) to list all **93
  requirements >500 characters in 49 files** and record the per-file counts
  from design D3. Verify the list matches the design inventory before editing.
- [x] 1.2 Shorten the 93 requirement bodies to ≤500 characters, one capability
  at a time, keeping the title, scenario headings and scenario WHEN/THEN/AND
  bodies unchanged. Tighten prose/remove duplicated rationale; if a
  non-normative example must be retained, attach it to an existing scenario
  only when its outcome is unchanged. Never drop or weaken a normative
  obligation. Review the diff of each capability against the original
  obligation list.
- [x] 1.3 Add `## MODIFIED Requirements` delta files under
  `openspec/changes/docs-truth-and-adr-index/specs/<capability>/spec.md` for
  all 49 capabilities. Each `### Requirement:` block must contain the final
  body plus every existing `#### Scenario:` block copied verbatim from the
  current spec. The delta block and the edited main spec must be identical
  (OpenSpec 1.14.3 treats identical MODIFIED content as already synced).
- [x] 1.4 Write authored 1–2 sentence `## Purpose` sections (≥50 characters, no
  `TBD`/`TODO`/archive placeholder sentence) directly in the 12 main specs:
  `exec/deterministic-execution`, `exec/manifest-accessor`,
  `exec/process-lifecycle-events`, `exec/resource-groups`,
  `exec/root-function-group`, `exec/state-client-access-control`,
  `exec/state-request-ids`, `exec/trusted-executable`, `exec/update-state`,
  `sm/lightweight-state-machine`, `sm/lsm-runtime`, `sm/ucm-coordination`.
  Purpose edits have no delta form for existing capabilities and stay direct.
- [x] 1.5 Verify normalization before touching tooling:
  - `openspec validate --specs --strict` reports 198 passed / 0 failed and no
    warnings (93 long + 12 placeholder warnings gone);
  - `openspec validate docs-truth-and-adr-index --strict` passes the new
    `quality/architecture-facts` delta and all 49 MODIFIED delta files;
  - counts stay 198 capabilities / 1 531 requirements / 4 371 scenarios before
    archive; no scenario heading changed or disappeared;
  - `openspec validate --archived --strict` remains green.

## 2. ADR index and ADR 0081 policy record

- [x] 2.1 Create `docs/adr/README.md` with:
  - intro/status/convention note (ADR files are historical records, current
    records are `Accepted`, later ADRs may amend earlier ones);
  - `## Current decisions by area` mapping current topics to ADR links (time
    base, observability, modules/layering, public/install surface, compile
    surface/header cost, JSON/serialization, transport/COM, quality
    gates/coverage/test cycle, tools/viewers, packaging/safety);
  - `## ADR index` table with one row per ADR in ascending order
    `| [NNNN](NNNN-slug.md) | Title | Accepted | Area |` for all 79 current
    ADRs (and ADR 0081 at closeout). Every relative link must resolve.
- [x] 2.2 Update `cmake/check_architecture_docs.py`:
  - count `adrs` only for `docs/adr/NNNN-*.md` (`^\d{4}-.+\.md$`), excluding
    `README.md`;
  - add `check_adr_index(root)` parsing `## ADR index` table rows, requiring
    every ADR file exactly once with no missing/duplicate/stale/unknown link,
    and checking all relative markdown links in the README resolve; integrate
    into check mode with deterministic `docs/adr/README.md` diagnostics;
  - update `--self-test` fixtures/cases for the ADR count exclusion, passing
    index, missing ADR, duplicate row, stale link, unknown ADR and broken
    area-map link.
- [x] 2.3 Add `check_spec_hygiene(root)` to
  `cmake/check_architecture_docs.py`: scan `openspec/specs/**/spec.md` with
  fence-aware Purpose/requirement parsing mirroring OpenSpec 1.14.3; reject
  missing/empty/placeholder Purpose and requirement body >500 characters,
  naming `path:line` and requirement/purpose; integrate errors with normal
  check mode, keep `--write` facts-region-only. Add self-test cases for long
  body, placeholder Purpose, missing Purpose and passing specs.
- [x] 2.4 Update `tests/quality/architecture_docs_gate_test.py` (already
  registered as CTest `nexigen_architecture_docs_gate_selftest`; no
  `tests/CMakeLists.txt` change):
  - add authored `## Purpose` to fixture specs and fixture
    `docs/adr/README.md` for `0001-test.md`; keep fixture `adrs` fact = 1;
  - add three scenario tests annotated exactly with the delta headings:
    `# @scenario quality/architecture-facts#Long requirement fails the specification hygiene gate`,
    `# @scenario quality/architecture-facts#Placeholder Purpose fails the specification hygiene gate`,
    `# @scenario quality/architecture-facts#ADR index mismatch fails the architecture-docs gate`;
  - assert failure diagnostics name the file/requirement/purpose/ADR and that
    corrected fixtures pass; keep all existing rank/facts/diagram/change-fact
    tests passing.
- [x] 2.5 Add `docs/adr/0081-docs-truth-adr-index-and-concise-requirements.md`
  (Accepted, 2026-12-22, Change `docs-truth-and-adr-index`) recording D1–D5:
  authority hierarchy, ADR index/gate, strict spec hygiene/gate, rejected
  alternatives (leave drift hidden, rewrite history, split requirements,
  CI-only strictness, lower thresholds, auto-generated curated map) and gates.
  Add its row to `docs/adr/README.md`. Note the active-change timing: if added
  before the archive closeout, immediately update `expected-facts.tsv` `before`
  `adrs` from 79 to 80 (after stays 80); otherwise add it in the closeout step
  after the pre-archive static gates.

## 3. Active documentation truth pass and history trimming

Keep current contracts, commands, thresholds, accepted floors and valid links;
only remove duplicate historical ladders and correct current-state values. Do
not edit dated historical snapshots (`docs/project-overview.md` §6,
`docs/project-overview-rus.md` §5/§8) or historical ADRs/refinement-log entries.

- [x] 3.1 Update `docs/project-overview-rus.md`: refresh current-quality date
  to 2026-12-22; set traceability to **1 060 / 4 374 = 24.23 %** (floor 23.92,
  residual 3 314); set static-depth to **25** `check_*.py` (28 checks total);
  replace stale closure values in the weaknesses paragraph with current
  `application_impl_definitions` 99, `application_impl_state` 53,
  `telemetry_core_impl` 74, `application_instruments_definitions` 76, synchro
  supports 86/75/84, exec 17/20, `iceoryx2_logger.hpp` 63, CAN bridges 43/43;
  remove the appended wave-3/4/5/coverage history from the current weaknesses
  paragraph; replace closed-wave ladders in §9 with current open goals and ADR
  links. Keep §5/§8 dated history.
- [x] 3.2 Update `docs/project-brief.md`: traceability to 1 060 / 4 374 =
  24.23 %; replace compile-surface wave 3–6 history with current values
  (10/556, direct carriers 8, closure >50 2, JSON-free 242, sample 49,
  closures 99/53/76/74/86/75/84, `iceoryx2_logger.hpp` 63) and ADR links;
  replace CTest `~57` with 142 Debug non-COM (more with COM/coverage) or the
  command; update OpenSpec validation commands to `--specs --strict` and
  `--changes --strict`; link `docs/adr/README.md`.
- [x] 3.3 Update `docs/project-overview.md`: current traceability/compile
  surface values and concise ADR links; CTest 57 → 142 Debug non-COM (or
  command); strict OpenSpec commands; ADR index link in §4.5/§7. Keep §6
  historical snapshot.
- [x] 3.4 Update `docs/architecture.md`: trim wave-by-wave historical ladders
  from current module/quality prose while preserving architecture contracts;
  fix stale closures to 99/53/76/74/86/75/84 and `iceoryx2_logger.hpp` 63;
  fix static-depth 24 → 25 `check_*.py`; trim coverage/compile wave history in
  §11 to current values + ADR links; add ADR index to §12 sources. Keep the
  Mermaid diagram and generated facts region unchanged.
- [x] 3.5 Update `docs/agents/quality-gates.md`: keep every current gate
  contract, command, threshold, authority file, accepted residual floor and
  failure rule; collapse duplicated wave ladders in Scenario binding, Header
  closure, Build budget, Sampled header cost, Coverage, Mutation and Accepted
  residual floors into current values plus ADR links; update scenario binding
  to 1 060 / 4 374 = 24.23 % (residual 3 314, 1 060 map rows, 64 gates
  unchanged); update Architecture documentation parity for ADR index, spec
  hygiene, ADR count excluding README and strict OpenSpec validation; update
  CI/word-export notes as needed.
- [x] 3.6 Update `docs/agents/domain.md` to point to `docs/adr/README.md`;
  update rule 1.9 of `docs/agents/architecture-rules.md` for ADR index/spec
  hygiene and append a dated Refinement-log entry (keep old entries intact);
  add a `CHANGELOG.md` Unreleased entry summarizing docs truth, ADR index,
  spec normalization and strict gate.

## 4. CI, tests, traceability and records

- [x] 4.1 Change `.github/workflows/ci.yml` OpenSpec job from
  `openspec validate --specs` to `openspec validate --specs --strict`; keep
  `openspec validate --changes --strict`.
- [x] 4.2 Update `quality/traceability.tsv` `quality/architecture-facts` note
  for ADR index completeness, spec hygiene and the gate tests; no capability
  or test rows removed. Confirm `python3 cmake/check_traceability.py --root .`
  reports 198 capabilities bound.
- [x] 4.3 Add the three scenario annotations in
  `tests/quality/architecture_docs_gate_test.py` and verify they are accepted
  provisionally against the active delta. Update
  `quality/scenario-map.tsv` after archive (task 5.4) to 1 060 / 4 374 =
  24.23 % (floor 23.92 unchanged, residual 3 314); do not change
  `quality/ratchet.tsv`.
- [x] 4.4 Add the new ADR index/README/spec hygiene checks to the
  `docs/agents/quality-gates.md` Architecture documentation parity section and
  record `docs/adr/README.md` as excluded from the `adrs` fact count; update
  `docs/agents/domain.md`/`architecture-rules.md` references as needed.

## 5. Verification, archive and closeout

- [x] 5.1 Run targeted checks sequentially before archive:
  `python3 cmake/check_architecture_docs.py --root . --self-test`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 tests/quality/architecture_docs_gate_test.py`;
  `python3 tests/quality/architecture_facts_integration_test.py`;
  `python3 cmake/check_docs_links.py --root .` and `--self-test`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/gen_scenario_map.py --self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check`;
  `openspec validate docs-truth-and-adr-index --strict`;
  `openspec validate --specs --strict`;
  `openspec validate --archived --strict`;
  `scripts/run-quality-gates.sh`. Record any expected pre-archive map
  difference (new scenarios not counted until merge); do not bypass failures.
- [x] 5.2 No C++/CMake files are expected: do not run the heavy matrix or
  coverage tiers for a docs/spec/tooling-only diff. If any production/test C++
  or CMake file unexpectedly changes, stop and run the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage tiers with
  `-j 64` (never in parallel), then record results.
- [x] 5.3 Regenerate `docs/project-overview-rus.doc` with
  `python3 scripts/regenerate-rus-docs.py` (manual release-checklist step); if
  LibreOffice is unavailable, report the blocker without modifying the target.
- [x] 5.4 Archive closeout:
  - If ADR 0081 was not added earlier, add it now with its
    `docs/adr/README.md` index row and active-doc links (after pre-archive
    static gates; otherwise rebase `expected-facts.tsv` `before` `adrs` to 80
    as noted in task 2.5).
  - Run `graphify update .`; archive the change, merging the
    `quality/architecture-facts` delta and the 49 MODIFIED blocks.
  - Run `python3 cmake/gen_scenario_map.py --root .` and `--check`; expect
    **1 060 bound / 4 374 scenarios = 24.23 %** (floor 23.92 unchanged,
    residual 3 314, 64 ratchet gates unchanged).
  - Run `python3 cmake/check_architecture_docs.py --root . --write` twice
    (second clean). Verify facts: modules 19, headers 608 (556 public + 52
    detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
    **1 532**, scenarios **4 374**, ADRs **80**, archived changes **364**.
  - Run `--check-change-facts` on the new archive and every predecessor archive
    carrying `expected-facts.tsv`; append same-commit `amendment.md` lines for
    the changed actual values (`requirements: 1532`, `scenarios: 4374`,
    `adrs: 80`, `archived_changes: 364`) with exact `amendment.md` references
    where missing, and re-verify.
  - Confirm `docs/adr/README.md` lists all 80 ADRs exactly once with resolving
    links; confirm the generated facts regions and `.doc` reflect final values.
- [x] 5.5 Run final static checks after archive:
  `openspec validate --specs --strict` (expect 198 passed / 0 failed),
  `openspec validate --archived --strict`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `scripts/run-quality-gates.sh`; verify `openspec list` is empty and
  `git status` is clean after commit (or report uncommitted if no commit was
  requested). Confirm no production/CMake/threshold/ratchet/coverage changes
  appear in `git diff --name-status`.
