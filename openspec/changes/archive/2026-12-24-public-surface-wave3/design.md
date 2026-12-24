# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD c4ac024d` (after
`platform-status-snapshots`, ADR 0097): 19 modules, 637 headers (581 public +
56 detail), 272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634
requirements, 4 769 scenarios, 96 ADRs, 384 archived changes;
`quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 % (70 gates, 206 risk
floors). `quality/build-budget.tsv` records `public_headers` 581 with ADR
0092 (which argued for 553), `header_ratio` 1.377, `json_reach_share` 1.7.

Public-surface history: 549 → 553 (ADR 0092) → 563 → **581**; `check_build_budget.py`
currently checks only that a ceiling-raising row's ADR mentions the metric
name, so an old ADR can justify arbitrary later increases.

## Goals / Non-Goals

**Goals:**

- Reduce the installed surface by **6 public headers** (4 alias headers
  deleted, 2 internal exec headers moved to `detail/`): public 581 → **575**,
  detail 56 → **58**, total 637 → **633**.
- Lower `public_headers` ceiling to 575 and `header_ratio` to 1.363; keep
  `json_reach_share` / `json_direct_carriers` / `header_closure_over_50`
  shrink-only and re-measure app/detail closure budgets.
- Prevent recurrence: `check_build_budget.py` requires a ceiling-raise ADR to
  name the metric **and the new value**; add rule 7.8 forbidding module alias
  headers over `contracts` and confining implementation helpers to `detail/`.

**Non-Goals:**

- No production behavior or hot-path change, no new module/rank/target, no
  test removal, no floor/scenario-map count change, no scenario or
  requirement count change.
- No removal of `exec/suite/recorder_config.hpp` (part of public
  `SuiteManifest` contract), `SessionTail*` types (observer/tool API) or
  `logging/concepts/suspendable_logger_concept.hpp` (public `CompositeLogger`
  concept).
- No change to traceability floors or scenario map counts in this change.

## Decisions

### D1. Remove the four alias headers over `contracts`

Delete from `include/nexigen/` and public `FILE_SET HEADERS`:

- `app/application_phase.hpp` → canonical `contracts/application_phase.hpp`
- `app/application_lifecycle_event.hpp` → canonical `contracts/application_lifecycle_event.hpp`
- `sm/sm_group_status.hpp` → canonical `contracts/sm_group_status.hpp`
- `sm/sm_status_snapshot.hpp` → canonical `contracts/sm_status_snapshot.hpp`

Update every direct include (headers, `src/app`, `src/exec`, `src/sm`,
`tests/app`, `tests/exec`, `tests/sm`) and remove the alias entries from
`src/app/CMakeLists.txt` and `src/sm/CMakeLists.txt` header lists. The canonical
contracts headers stay public (shared payload vocabulary per rule 2.2) and
`contracts` compiled JSON units are unchanged. No shims; the repository is
pre-release and rule 7.8 makes the single path normative.

### D2. Demote two internal-only exec headers to `detail/`

- Move `include/nexigen/exec/resource/cgroup_accounting.hpp` to
  `include/nexigen/exec/detail/cgroup_accounting.hpp`; place its helpers in
  `nexigen::exec::detail`, update `src/exec/resource/cgroup_accounting.cpp`,
  tests and `src/exec/CMakeLists.txt` (remove from public `FILE_SET`, add to
  PRIVATE sources). Only exec, its tests and `tests/exec/cgroup_accounting_test.cpp`
  use it; it is implementation support, not API.
- Move `include/nexigen/exec/suite/suite_telemetry_profile.hpp` to
  `include/nexigen/exec/detail/suite_telemetry_profile.hpp`; update
  `src/exec/suite/*.cpp`, `src/exec/CMakeLists.txt`, `tools/nexigen-exec/main.cpp`
  (tool may include the detail of the module it wraps), tests and C++ sources.
  Keep `exec/suite/recorder_config.hpp` public because it appears in
  `SuiteManifest`; keep `SessionTail*` public as the future observer/tool API.
- Verify `check_detail_privacy.py` (public headers must not include own detail),
  `check_layering.py`, `check_link_graph.py` and `check_definitions_support.py`
  stay green; no detail header is added to the installed set.

### D3. Ceilings, build-budget gate and rule 7.8

- Update `quality/build-budget.tsv`: `public_headers` 581 → **575**,
  `header_ratio` 1.377 → **1.363** (575 / 422), ADR
  `0098-public-surface-wave3.md`; re-measure `json_reach_share` (10 carriers /
  575 public headers = 1.7 %) and app/detail closure budgets and lower any
  decreased ceiling in the same change (`cmake/header-closure-budget.tsv` and
  `app/compile-surface` spec numbers if lower).
- Update `openspec/specs/quality/public-surface/spec.md` scenario
  `The reviewed ratio target is met` 581 → 575 and
  `openspec/specs/app/compile-surface/spec.md` scenario wording ceiling
  (581) → (575); requirement/scenario counts stay unchanged.
- Modify `cmake/check_build_budget.py::compare_baseline` (using its `root`
  argument) so a value increase for an enforced metric requires the row ADR
  to exist, mention the metric, and contain the **new value** as a
  number-bounded token (`_number(new_value)`); otherwise fail naming metric,
  old/new value and ADR. Existing metric-mention check stays. Extend
  `--self-test`: an ADR that mentions only the metric is rejected for a raise;
  an ADR naming metric and new value is accepted; update the existing
  `0049-budget.md` fixture accordingly.
- Add **rule 7.8** to `docs/agents/architecture-rules.md` section 7 and a
  pointer in `AGENTS.md` Architecture:

  > Shared payload vocabulary has one public path in `contracts`; module alias
  > headers over `contracts` are forbidden. Implementation-only helpers live in
  > `detail/`. A raise of `public_headers` or `header_ratio` requires an ADR that
  > names the metric and the new value.

  Status `[now]` (`check_build_budget.py`, `check_public_surface.py`,
  `check_layering.py`). Add the dated refinement-log entry for
  `public-surface-wave3` / ADR 0098.

### D4. Records, tests and archive closeout

- Update `cmake/check_build_budget.py` self-test, any quality tests referencing
  alias include paths, and `tests/quality/spec_consistency_test.py` fixtures if
  needed (it reads build-budget dynamically; verify 575 propagation to both
  specs). Regenerate `quality/scenario-map.tsv` for shifted source lines only
  (1 897 / 4 769 = 39.78 %, 70 gates + 206 risk floors; no floor changes).
- Add ADR 0098 (Accepted, 2026-12-24) recording surface history 549 → 581 →
  575, demotions, gate tightening, rule 7.8, rejected alternatives (keep
  aliases for convenience, move all snapshot types to detail, raise ceiling
  without value-named ADR, delete tests) and verification. Add its row to
  `docs/adr/README.md`; update `docs/agents/quality-gates.md` (currently states
  549) current ceiling/state and build-budget rule; update `docs/architecture.md`
  current counts, `CHANGELOG.md`, generated facts (`check_architecture_docs.py
  --root . --write` twice), Russian overview `.doc`, and append-only
  `amendment.md` entries. While active, `expected-facts.tsv` `before` must
  match computed facts; if ADR 0098 is added before archive, rebase `before`
  `adrs` 96 -> 97 (after stays 97).
- Expected facts after archive: 19 modules, 637 → **633** headers (575 public
  + 58 detail), 272 `source_cpp`, 20 CLI tools, 206 capabilities, 1 634
  requirements, 4 769 scenarios, ADRs 96 → **97**, archived changes 384 →
  **385**.
