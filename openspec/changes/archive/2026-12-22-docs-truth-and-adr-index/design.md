# Design

## Context

Baseline on 2026-12-22 (clean `HEAD 8abdecfa`, no active changes):

- Facts: 19 modules, 608 headers (556 public + 52 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 531 requirements, 4 371 scenarios, 79 ADRs,
  363 archived changes.
- Scenario map: 1 057 / 4 371 = 24.18 % bound (floor 23.92 unchanged,
  residual 3 314); 64 ratchet gates; `scripts/run-quality-gates.sh` is green
  in ~3 s.
- `openspec validate --specs --strict` fails **59 specs** (139 passed /
  59 failed) with **93 requirement bodies > 500 characters** across **49 spec
  files** (482 associated scenarios) and **12 placeholder `## Purpose`**
  sections (2 files overlap both lists):
  `exec/{deterministic-execution,manifest-accessor,process-lifecycle-events,resource-groups,root-function-group,state-client-access-control,state-request-ids,trusted-executable,update-state}`,
  `sm/{lightweight-state-machine,lsm-runtime,ucm-coordination}`. The CI
  OpenSpec job runs `openspec validate --specs` without `--strict`, so these
  warnings do not fail CI.
- Active docs contain stale current-state numbers and duplicated history:
  - `docs/project-overview-rus.md`: traceability row still says
    `1 042 / 4 356 = 23.92 %`; weaknesses paragraph says
    `application_impl_definitions` 98, `application_impl_state` 36,
    `iceoryx2_logger.hpp` 64, synchro supports 87/76/85, and appends a long
    wave-3/4/5/coverage history; static-depth row says 24 `check_*.py`;
  - `docs/project-brief.md`: traceability says `1 042 / 4 356 = 23.92 %`,
    compile surface says `10 / 567`, `header_closure_over_50` 3, closures
    98/36/87/76/85, `iceoryx2_logger.hpp` 64, CTest ~57 entries;
  - `docs/project-overview.md`: CTest 57 entries; traceability and compile
    surface rows carry the pre-change scenario numbers and wave notes;
  - `docs/architecture.md`: 2 181 lines; module sections carry wave-by-wave
    closure ladders and stale values (`98/36/87/76/85`), static-depth says 24
    `check_*.py`, quality gates repeat coverage/compile wave history;
  - `docs/agents/quality-gates.md`: 1 783 lines; current gate contracts are
    mixed with wave-by-wave historical ladders in Scenario binding, Header
    closure, Build budget, Sampled header cost, Coverage, Mutation and
    Accepted residual floors sections.
- 79 ADRs exist under `docs/adr/` (all `- **Status:** Accepted`), but there is
  no index or current-decisions map; later ADRs amend earlier ones
  (e.g. 0075/0077/0078/0079/0080 amending 0023/0051/0065 etc.).
- Current generated facts are the only mechanical count authority; `adrs`
  currently counts every `docs/adr/*.md`, so adding `README.md` would inflate
  the count unless the extractor is narrowed to `NNNN-*.md`.

## Goals / Non-Goals

**Goals:**

- Make active documentation truthful: current-state values match generated
  facts and `quality/`/`cmake/` authority artifacts; historical wave ladders
  live in ADRs or explicitly dated historical sections, with active prose
  linking to them instead of duplicating them.
- Add a complete, checked ADR navigation map (`docs/adr/README.md`) and record
  the documentation-truth/ADR-index/concise-requirement policy in ADR 0081.
- Make `openspec validate --specs --strict` green (198/198) by editorial
  normalization only: shorten the 93 overlong requirement bodies to ≤500
  characters with unchanged semantics, preserve every requirement and scenario
  heading and count, and write real `## Purpose` sections for the 12
  placeholder capabilities.
- Extend `cmake/check_architecture_docs.py` (and its tests/self-tests) to
  enforce ADR-index completeness, ADR count excluding `README.md`, requirement
  length ≤500 and non-placeholder Purpose; switch the CI OpenSpec job to
  `--specs --strict`.
- Add one `quality/architecture-facts` requirement with three scenarios for
  the new gate behavior (requirements 1 531 → 1 532, scenarios 4 371 → 4 374);
  bind all three scenarios in tests and regenerate the map to
  1 060 / 4 374 = 24.23 % (floor 23.92 unchanged, residual 3 314).

**Non-Goals:**

- No production `include/`, `src/`, `tools/`, `examples/*.cpp`,
  `benchmarks/`, CMake target, install-surface, definitions-support,
  public-surface, closure-budget, build-budget, coverage, latency, ratchet or
  threshold change.
- No new runtime behavior, public type, Doxygen/Mermaid change or
  observability event; the Mermaid diagram edges are unchanged.
- No requirement splitting, merging, renaming or removal; no scenario heading
  rename/removal; no semantic rewrite of obligations. Only the 3 new gate
  scenarios are added.
- No rewriting historical ADRs or dated historical snapshots (project-overview
  section 6, overview-rus sections 5/8, architecture-rules refinement log);
  ADR 0081 is appended as a new record, not an amendment of old ADRs.
- No lowering/relaxing gates, no hiding warnings, no automatic generation of
  the curated "current decisions by area" map, no CI parallelism changes, and
  no heavy matrix/coverage run when the diff stays docs/spec/tooling-only
  (heavy tiers remain sequential with `-j 64` if any C++/CMake file changes).

## Decisions

### D1. Documentation truth and history boundary

The authority hierarchy is fixed for active docs:

1. **Repository counts** (modules, headers, source units, CLI tools,
   capabilities, requirements, scenarios, ADRs, archived changes) come only
   from the generated `architecture-facts` region in the five covered docs.
   Narrative prose may name a count only when it links to the generated region
   or to the authority artifact; it must not carry a second stale copy of
   transition ladders.
2. **Gate current values** come from `quality/*.tsv`, `cmake/*.tsv`,
   `cmake/header-closure-budget.tsv`, `cmake/header-cost-sample.txt` and the
   commands that print them. Active docs may state current values in a
   current-state table/paragraph when the authority file or command is named
   next to them.
3. **Historical transitions** (wave ladders, before/after numbers, old
   closure/header/scenario values) live only in ADRs, the dated historical
   sections (`docs/project-overview.md` §6, `docs/project-overview-rus.md`
   §5/§8) or append-only refinement logs; active prose links to the ADR/index
   instead of repeating the ladder.

Concrete edits:

- `docs/project-overview-rus.md`
  - Refresh the current-quality table date to 2026-12-22; update traceability
    to the post-change values **1 060 / 4 374 = 24.23 %** (residual 3 314,
    floor 23.92) and static-depth to **25** `check_*.py` (28 checks including
    the three extras).
  - Replace the stale wave-3/4/5/coverage history appended to the weaknesses
    paragraph with current residual floors only (`application_impl_definitions`
    99, `application_impl_state` 53, `telemetry_core_impl` 74,
    `application_instruments_definitions` 76, synchro supports 86/75/84, exec
    17/20; 2 public headers closure >50: `application_events.hpp` 70,
    `iceoryx2_logger.hpp` 63; CAN bridges 43/43; 8 JSON keepers / 10 reachable
    = 1.8 %; 7 files / 14 lines exclusions; 70 `com` / 48 `app` classified
    defensive lines) and product backlog, with links to
    `docs/agents/quality-gates.md#accepted-residual-floors` and the ADR index.
  - In §9 replace closed-wave ladders with current open goals and short ADR
    links; keep §5 snapshot and §8 dynamics as dated history.
- `docs/project-brief.md`
  - Update traceability to 1 060 / 4 374 = 24.23 % (residual 3 314).
  - Replace the compile-surface wave-3/4/5/6 history with current values
    (`json_reach_share` 1.8 % = 10/556, `json_direct_carriers` 8,
    `header_closure_over_50` 2, JSON-free 242, header-cost sample 49,
    closures 99/53/76/74/86/75/84, `iceoryx2_logger.hpp` 63) and ADR links
    (ADR 0059/0060/0065/0077/0078/0079); keep the current architecture
    contract text.
  - Replace the stale CTest `~57 записей` claim with the current Debug
    non-COM count 142 (and "more with COM/coverage") or point to
    `ctest --test-dir build-verify -N`; update OpenSpec validation commands to
    `openspec validate --specs --strict` and `--changes --strict`; link
    `docs/adr/README.md` in the domain/decisions row.
- `docs/project-overview.md`
  - Update traceability/compile-surface current rows to post-change values and
    concise ADR links; replace CTest 57 with 142 Debug non-COM (or command);
    update OpenSpec validation commands; add ADR index link in §4.5/§7. Keep
    §6 historical snapshot untouched.
- `docs/architecture.md`
  - Remove wave-by-wave historical ladders from current module/quality prose
    (app, synchro, exec, hw/can, etc.) while keeping the current architecture
    contracts and linking the owning ADRs; update stale closure values to
    current 99/53/76/74/86/75/84 and `iceoryx2_logger.hpp` 63; fix static-depth
    to 25 `check_*.py`; add the ADR index to §12 sources; keep the generated
    facts region and Mermaid diagram unchanged.
- `docs/agents/quality-gates.md`
  - Keep every current gate contract, command, threshold, authority file,
    accepted residual floor and failure rule. Collapse wave-by-wave historical
    ladders in Scenario binding, Header closure, Build budget, Sampled header
    cost, Coverage, Mutation and Accepted residual floors into current values
    plus ADR links (ADR 0032/0059/0060/0062/0065/0077/0078/0079/0080).
  - Update scenario binding numbers to post-change 1 060 / 4 374 = 24.23 %
    (residual 3 314, 1 060 map rows, 64 gates unchanged); update
    Architecture documentation parity for the ADR index/spec hygiene/ADR count
    rule and strict OpenSpec validation; update the CI section and word-export
    note as needed.
- `docs/agents/domain.md`: point readers to `docs/adr/README.md` before
  individual ADRs; `docs/agents/architecture-rules.md`: record the new
  documentation-truth/index/hygiene rule in rule 1.9 and append a dated
  Refinement-log entry (historical entries unchanged); `CHANGELOG.md`: add an
  Unreleased entry.
- After changing `docs/project-overview-rus.md`, regenerate its paired
  `docs/project-overview-rus.doc` manually with
  `python3 scripts/regenerate-rus-docs.py` (release-checklist step; missing
  LibreOffice fails before modifying targets and is reported as a blocker, not
  faked).

### D2. ADR index and completeness gate

Create `docs/adr/README.md` with:

- a short intro and status/convention note (ADR files are historical records;
  all current records are `Accepted`; later ADRs may amend earlier ones);
- `## Current decisions by area` — a curated map of topics to current ADR
  links (time base, observability, modules/layering, public/install surface,
  compile surface/header cost, JSON/serialization, transport/COM, quality
  gates/coverage/test cycle, tools/viewers, packaging/safety);
- `## ADR index` — a table with one row per ADR in ascending number order:
  `| [NNNN](NNNN-slug.md) | Title | Accepted | Area |` (the title can be copied
  from the ADR heading; area is informative). All 80 ADRs after ADR 0081 are
  listed.

Extend `cmake/check_architecture_docs.py`:

- Count `adrs` only for `docs/adr/NNNN-*.md` (regex `^\d{4}-.+\.md$`), so
  `README.md` is excluded; update the self-test fixture to include a README
  and prove the count stays 1.
- Add `check_adr_index(root)`: require `docs/adr/README.md`; locate
  `## ADR index` (outside code fences); parse table rows and extract the first
  markdown link per row; require every actual `NNNN-*.md` file appears exactly
  once, with no duplicate, missing, stale or unknown ADR link; require every
  relative markdown link in the README (including the area map) to resolve to
  an existing file. Errors are deterministic and name
  `docs/adr/README.md`, the ADR filename and the problem. `--write` remains
  facts-region-only; the new checks run in normal check mode (and therefore
  the shared runner, hooks, CTest and `validate.sh`).
- Add self-test cases for passing index, missing ADR, duplicate row, stale
  link, unknown ADR and broken area-map link.

### D3. Specification normalization and strict validation

Inventory (49 files, 93 requirements; exact bodies discovered by the
OpenSpec-equivalent extractor):

- `app/{application:4,compile-surface:3,policies:2,settings:1}`,
  `chrono/provider:1`, `com/{event-system:2,publish-subscribe:1}`,
  `contracts/shared-contracts:1`, `core/{json-free-vocabulary:1,result:1,serialization:2}`,
  `examples:2`, `exec/{app-suite:4,application-state:1,execution-time-supervision:1,logging:5,process-lifecycle-events:1,process-supervision:2,process-types:1,state-client:2,state-client-access-control:1}`,
  `logging/{composite-logger:1,console-logger:1,file-logger:5,iceoryx2-logger:2,log-daemon:4,log-record:1,logger-concept:1,logger-options:2,logging-settings:2,multi-producer:7,spam-protection:2}`,
  `metrics/{metric-provider:3,metric-sinks:2,policy-enums:1}`, `packaging:1`,
  `phm/{recovery:1,supervision:1}`, `quality/{coverage:1,definition-of-done:1}`,
  `recorder/{raw-storage:1,video-storage:1}`, `sm/state-machine:1`,
  `tracing/{iceoryx2-trace-sink:3,record-format:1,trace-daemon:1,trace-sinks:2,tracer-provider:4,tracing-settings:1}`.
- Placeholder Purpose files (12): the nine `exec` capabilities and three `sm`
  capabilities listed in Context; two also carry a long requirement
  (`exec/process-lifecycle-events`, `exec/state-client-access-control`), so
  the union is 59 files.

Rules for every edited requirement:

- Keep the exact `### Requirement: <title>` line and every
  `#### Scenario: <title>` line and WHEN/THEN/AND body; do not add, remove,
  rename or split requirements or scenarios.
- Keep every normative `SHALL`, `SHALL NOT`, `MUST` obligation and every
  normative identifier/limit; tighten wording and remove duplicated rationale
  or examples. If an example/edge-case clarification is needed to keep meaning,
  append it to an existing scenario's `THEN`/`AND` only when it does not change
  the WHEN/THEN outcome; otherwise keep the shortest normative statement.
- Use the same body extraction as OpenSpec 1.14.3 (non-fenced lines before the
  first header, skipping blank lines; skip `**Metadata**:` lines when other
  body text exists; join with `\n`) and target ≤500 characters with margin
  where possible. `openspec validate --specs --strict` is the acceptance
  authority; the Python gate mirrors it.
- Write authored 1–2 sentence `## Purpose` sections (≥50 characters, no
  `TBD`/`TODO`/generated archive sentence) for the 12 placeholder capabilities.
  Purpose edits are applied directly to the main specs because OpenSpec only
  reads a delta Purpose when creating a new capability.
- Delta mechanics: add `MODIFIED Requirements` delta files under
  `openspec/changes/docs-truth-and-adr-index/specs/<capability>/spec.md` for
  the 49 capabilities, each block containing the full final requirement block
  and all its existing scenarios. Apply the identical edits to the main specs
  (early-sync): OpenSpec 1.14.3 accepts identical MODIFIED blocks as already
  synced at archive and the static hygiene gate stays green before archive.
  Validate both `openspec validate docs-truth-and-adr-index --strict` and
  `openspec validate --specs --strict` before archive.

### D4. Gate implementation, tests, CI and scenario binding

- `cmake/check_architecture_docs.py` adds `check_spec_hygiene(root)`:
  - scans `openspec/specs/**/spec.md` in sorted order;
  - fence-aware `## Purpose` extraction: missing, empty, leading `TBD`/`TODO`
    marker (mirroring OpenSpec's marker/punctuation rules) or generated
    archive placeholder sentence fails naming `path:line` and purpose;
  - fence-aware requirement body extraction mirroring OpenSpec 1.14.3;
    body length >500 fails naming `path:line` and requirement title;
  - errors are aggregated with existing architecture-docs errors; normal check
    mode exits 1 on any error and prints the success summary only when all
    checks pass. `--write` keeps its facts-region-only behavior.
- Update `tests/quality/architecture_docs_gate_test.py` (already registered as
  CTest `nexigen_architecture_docs_gate_selftest`; no `tests/CMakeLists.txt`
  change needed):
  - fixture specs get authored `## Purpose` sections; add fixture
    `docs/adr/README.md` with the `0001-test.md` index row; keep fixture facts
    unchanged (ADRs count 1, README excluded);
  - add three scenario tests with annotations exactly matching the delta
    headings: long requirement (501 chars) fails and passes after shortening;
    placeholder/missing Purpose fails and passes after authored Purpose;
    ADR index missing/duplicate/stale link fails and passes when complete.
- Update `cmake/check_architecture_docs.py --self-test` with synthetic parser
  cases (long body, placeholder Purpose, missing/duplicate/stale ADR links,
  passing index/spec).
- `.github/workflows/ci.yml`: change `openspec validate --specs` to
  `openspec validate --specs --strict`; keep `--changes --strict`.
- `quality/scenario-map.tsv`: after the three annotations and archive merge,
  regenerate with `python3 cmake/gen_scenario_map.py --root .` and verify
  `--check`: **1 060 bound / 4 374 scenarios = 24.23 %** (floor 23.92
  unchanged, residual 3 314, module floors/64 ratchet gates unchanged).
- `quality/traceability.tsv`: update the `quality/architecture-facts` note to
  mention ADR index completeness, spec hygiene and the new tests; no
  capability/test binding rows removed.

### D5. ADR 0081, closeout ordering and verification

- Add `docs/adr/0081-docs-truth-adr-index-and-concise-requirements.md`
  (Status Accepted, Date 2026-12-22, Change `docs-truth-and-adr-index`):
  records the authority hierarchy, ADR index requirement, strict spec hygiene
  (≤500 chars, authored Purpose, `openspec validate --specs --strict`), the
  new gate/scenario contract, rejected alternatives (leave drift hidden,
  rewrite history in place, split long requirements/scenarios, rely only on CI
  without local gate, lower thresholds, auto-generate the curated map), and
  verification gates. No existing ADR is edited.
- Closeout ordering: `expected-facts.tsv` is `before` 79 ADRs / 363 archived
  changes / 1 531 requirements / 4 371 scenarios, `after` 80 / 364 / 1 532 /
  4 374. Because active-change `before` must equal computed facts, add ADR 0081
  (plus its README index row and active-doc links to it) in the archive
  close-out step after the pre-archive static gates; if ADR 0081 is created
  earlier, immediately update `expected-facts.tsv` `before` `adrs` to 80
  (keeping `after` 80) and rerun the active-change check.
- Archive closeout: `graphify update .`; archive the change (merging the
  `quality/architecture-facts` delta and the 49 MODIFIED blocks); run
  `python3 cmake/gen_scenario_map.py --root .` and `--check`; refresh generated
  facts regions with `python3 cmake/check_architecture_docs.py --root . --write`
  twice (second clean); regenerate `docs/project-overview-rus.doc`; verify facts
  (modules 19, headers 608 = 556+52, `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 532, scenarios 4 374, ADRs 80, archived
  changes 364).
- Every predecessor archive carrying `expected-facts.tsv` now sees changed
  actual facts (requirements/scenarios/ADRs/archived_changes); append
  same-commit `amendment.md` lines with the actual values and exact
  `amendment.md` references where missing, then verify with
  `--check-change-facts` on the new archive and predecessors.
- No C++/CMake changes expected: run targeted Python quality tests and the
  static gates (`scripts/run-quality-gates.sh`), `openspec validate
  docs-truth-and-adr-index --strict`, `openspec validate --specs --strict`
  (198/0), `openspec validate --archived --strict`, `check_docs_links`,
  `check_vocabulary`, `check_traceability`, `check_ratchet`, `gen_scenario_map
  --check`; do not run heavy coverage/matrix unless a C++/CMake file changes
  unexpectedly, in which case run the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` and coverage tiers (never parallel).

## Risks / Trade-offs

- **93 MODIFIED blocks / 482 scenarios**: copying blocks manually risks
  dropping a scenario. Generate each delta block from the current spec block,
  replace only the requirement body, keep all scenario blocks byte-identical,
  and let `openspec validate docs-truth-and-adr-index --strict` enforce
  scenario balance; verify heading/count totals before and after archive.
- **Semantic drift while shortening**: removing a normative clause would change
  behavior. Review each diff against the SHALL/SHALL NOT/MUST obligation list
  and keep examples/rationale separate from obligations; the gate only checks
  length, not meaning, so review is mandatory.
- **ADR 0081 timing vs active-change facts**: adding an ADR changes the
  computed `adrs` fact immediately; the closeout ordering above (or rebasing
  `before` to 80) prevents a false active-change failure.
- **Index maintenance**: the curated area map can go stale; the gate enforces
  completeness of the `## ADR index` table and resolution of every relative
  link, while area ownership stays a reviewed curation choice.
- **History removal**: trimming duplicated wave ladders must not remove current
  contracts, accepted floors or commands; keep current values and link the ADRs
  rather than deleting decision rationale from ADR records.

## No production concurrency/atomic component

No C++ or production runtime code changes: no `alignas(64)` layout, thread
sharding, atomics, memory order, telemetry events or OBS scenarios are added.
The only executable changes are stdlib Python documentation/spec gates and
their tests.
