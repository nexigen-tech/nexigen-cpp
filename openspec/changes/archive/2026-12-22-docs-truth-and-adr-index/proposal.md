# Proposal

## Why

The mechanical documentation gates are green (`architecture-docs`, `docs-links`,
`vocabulary`, generated facts regions), but the human-readable active docs have
drifted from the current tree and from the OpenSpec validator's own quality
bar:

- **Stale current-state numbers.** `docs/project-overview-rus.md` still says
  `1 042 / 4 356 = 23.92 %` and old compile-surface closures (`98/36/87/76/85`)
  in its current-quality/weakness sections, plus 24 `check_*.py` instead of 25;
  `docs/project-brief.md` still says `1 042 / 4 356`, `10 / 567`,
  `iceoryx2_logger.hpp` 64, old closures and `~57` CTest entries;
  `docs/project-overview.md` also carries the stale CTest count and pre-change
  scenario/wave notes; `docs/architecture.md` mixes wave-by-wave historical
  numbers with current architecture prose (e.g. old `98/36/87/76/85`,
  pre-wave-6 closure counts and 24 `check_*.py`); `docs/agents/quality-gates.md`
  (1 783 lines) duplicates ADR wave history in current gate sections. These are
  not just cosmetic: a reader can take old closure/header/scenario values as
  current architecture facts.
- **No ADR navigation.** 79 ADRs exist, all marked `Accepted`, but there is no
  index; later ADRs (0075, 0077, 0078, 0079, 0080) amend earlier decisions
  (0023, 0051, 0065, etc.) and a reader has no map from topic to the current
  decision.
- **Spec style debt.** `openspec validate --specs --strict` fails **59 specs**
  with **93 long requirement texts (>500 characters)** across 49 spec files
  (482 associated scenarios) and **12 placeholder `## Purpose` sections**:
  `exec/{deterministic-execution,manifest-accessor,process-lifecycle-events,
  resource-groups,root-function-group,state-client-access-control,
  state-request-ids,trusted-executable,update-state}` and
  `sm/{lightweight-state-machine,lsm-runtime,ucm-coordination}`. The CI
  OpenSpec job currently runs `openspec validate --specs` without `--strict`,
  so the debt is hidden; the validator already knows the fix rules (shorten
  requirement prose, move examples into scenarios, write a real Purpose).

Baseline facts: 19 modules, 608 headers (556 public + 52 detail), 249 `src/`
`.cpp`, 20 CLI tools, 198 capabilities, 1 531 requirements, 4 371 scenarios,
79 ADRs, 363 archived changes; scenario map 1 057 / 4 371 = 24.18 % (floor
23.92); `openspec validate --specs --strict` is 139 passed / 59 failed;
`scripts/run-quality-gates.sh` is green in ~3 s.

## What Changes

- **Make active docs truthful about current state.**
  - Fix stale current-state values in `docs/project-overview-rus.md`,
    `docs/project-brief.md`, `docs/project-overview.md`,
    `docs/architecture.md` and `docs/agents/quality-gates.md`: current-state
    tables/paragraphs must match the generated facts and current
    `quality/`/`cmake/` artifacts (556 public headers / 608 total,
    `header_closure_over_50` 2, sample 49, post-change scenario
    `1 060 / 4 374 = 24.23 %`, closures 99/53/76/74/86/75/84, 25 `check_*.py`
    / 28 checks, 142 Debug non-COM CTest entries, etc.).
  - Separate current contract from history: historical wave transitions remain
    in ADRs (and append-only refinement logs) or explicitly marked history
    sections; active architecture/gate docs link to the ADR instead of
    duplicating wave-by-wave numbers. Remove duplicate historical prose from
    `docs/architecture.md` and `docs/agents/quality-gates.md` without deleting
    current contracts or valid links.
  - Record the convention in ADR 0081 and in `docs/agents/quality-gates.md`:
    volatile current-state numbers come from generated facts or a single
    current-state table backed by a gate/artifact; historical numbers belong in
    ADRs/dated history; no duplicate wave changelog in active docs.
- **Add a checked ADR index** `docs/adr/README.md` (all 80 ADRs after ADR 0081,
  including a "current decisions by area" map for layering, public surface,
  compile surface, measurement, test cycle, observability, etc.). Extend
  `cmake/check_architecture_docs.py` to verify the index names every
  `docs/adr/NNNN-*.md` exactly once with no stale link, and exclude
  `docs/adr/README.md` from the `adrs` fact count.
- **Normalize specifications to pass strict OpenSpec validation:**
  - rewrite the 93 requirement bodies longer than 500 characters to ≤500
    characters **in place**, preserving every `### Requirement:` heading,
    every `#### Scenario:` heading and all normative SHALL/SHALL NOT
    obligations; move examples/edge cases into existing scenarios instead of
    splitting requirements (requirement and scenario counts stay unchanged);
  - write real 1–2 sentence `## Purpose` sections for the 12 placeholder
    capabilities;
  - make `cmake/check_architecture_docs.py` enforce requirement length ≤500
    and non-placeholder Purpose, with self-tests and scenario tests in
    `tests/quality/architecture_docs_gate_test.py` (three new
    `quality/architecture-facts` scenarios, annotated beside real assertions);
  - switch the CI OpenSpec job from `openspec validate --specs` to
    `openspec validate --specs --strict` and document the command. No new
    runtime/behavior requirement is introduced; this is an editorial
    normalization of existing requirement prose plus a style gate.
- **Spec delta for `quality/architecture-facts`:** add requirement
  `Documentation and specification hygiene are checked` with three scenarios
  (long requirement fails, placeholder Purpose fails, ADR index mismatch
  fails) — requirements 1 531 → 1 532, scenarios 4 371 → 4 374 on archive;
  existing requirements/scenarios stay unchanged. After archive scenario map
  grows 1 057 → 1 060 bindings: 1 060 / 4 374 = 24.23 % (floor 23.92
  unchanged, residual 3 314).
- **Records/docs:** add
  `docs/adr/0081-docs-truth-adr-index-and-concise-requirements.md`; update
  `docs/agents/domain.md` to point to the ADR index;
  `docs/agents/quality-gates.md` (architecture-docs gate scope, strict
  OpenSpec validation, scenario numbers); `docs/agents/architecture-rules.md`
  Refinement log; `quality/traceability.tsv` notes; `CHANGELOG.md`; generated
  facts regions after archive. No production `include/`/`src/`/`tools/` code,
  CMake target, gate threshold, ratchet/coverage/budget change.

## Capabilities

### Modified Capabilities

- **`quality/architecture-facts`** — adds one requirement and three scenarios
  for ADR index completeness and specification hygiene; existing
  requirements/scenarios stay unchanged.

## Impact

- **Docs/specs:** active narrative docs listed above; 49 spec files carry the
  93 shortened requirement bodies and 12 Purpose sections (2 files overlap, 59
  affected specs in total); new `docs/adr/README.md`; new ADR 0081;
  `CHANGELOG.md`.
- **Tooling/tests:** `cmake/check_architecture_docs.py` (ADR index, spec
  hygiene, ADR count excluding README, self-tests),
  `tests/quality/architecture_docs_gate_test.py` (fixtures + 3 annotated
  scenario tests), `.github/workflows/ci.yml` (`--strict`).
- **Quality records:** `quality/scenario-map.tsv` (+3 bindings after archive),
  `quality/traceability.tsv`; generated facts regions.
- **No production changes:** no `include/`, `src/`, `tools/`, module/target,
  public-surface, definitions-support, closure-budget, coverage or ratchet
  edits; no threshold or hard-bound change.
- **Gates:** `openspec validate docs-truth-and-adr-index --strict`;
  `openspec validate --specs --strict` (expect 198 passed / 0 failed);
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `python3 tests/quality/architecture_docs_gate_test.py`;
  `python3 cmake/check_docs_links.py --root .`;
  `python3 cmake/check_vocabulary.py --root .`;
  `python3 cmake/gen_scenario_map.py --check`;
  `scripts/run-quality-gates.sh`; targeted Python quality tests;
  `openspec validate --archived --strict`. No C++/CMake changes are expected,
  so heavy matrix/coverage tiers are not required; if any C++/CMake file
  changes unexpectedly, run `scripts/validate.sh --tier ci --j 64`, the
  canonical coverage tiers and the full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` (never in parallel).
- **Expected facts after archive:** modules 19; headers 608 (556 public + 52
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  **1 531 → 1 532**; scenarios **4 371 → 4 374**; ADRs **79 → 80**;
  archived changes **363 → 364**.
